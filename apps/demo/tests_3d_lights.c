#include "tests.h"
#include "sr_3d.h"
#include "cube.h"
#include "utah_teapot.h"
#include "meshes/test_character.h"
#include <string.h>

/*
 * test_3d_lights: meshes under several lights (sr_3d_lighting_t). A blue ambient light and a dim
 * blue directional one light everything. An orange omni light goes round the middle with the angle,
 * fading with distance, and a green spot light shines down on the left, its cone's edge soft. A
 * small cube drawn unlit shows where the omni light is.
 *
 * - The floor: a grid of vertices, as lights are worked out at them, untextured with specular.
 * - Left to right on it: a smooth Utah teapot with specular, squashed so that its normals are
 *   renormalised; a cube textured with a checkerboard, with specular, its highlights the first
 *   light's colour; and a flat Utah teapot, lit a triangle at a time.
 * - In front, a character, whose skin turns its normals, drawn on both sides.
 *
 * The meshes have the omni and spot lights that reach them alone, as a scene would choose them, so
 * their lights differ from draw to draw. It is laid out to fit the backbuffer, centred and panned by
 * ox, oy, and draws every pixel of the scissor. What the draw calls point to is allocated through
 * the backbuffer's allocator on first use.
 */

// The floor's vertices along a side, and half its side in world units.
#define LIGHTS_FLOOR_SIDE   17
#define LIGHTS_FLOOR_HALF   4
#define LIGHTS_CHECKS       16

#define LIGHTS_F(x) SR_FLOAT_TO_FIXED(x)

typedef struct
{
    int16_t positions[LIGHTS_FLOOR_SIDE * LIGHTS_FLOOR_SIDE * 3];
    int8_t normals[LIGHTS_FLOOR_SIDE * LIGHTS_FLOOR_SIDE * 3];
    uint16_t strips[(LIGHTS_FLOOR_SIDE - 1) * LIGHTS_FLOOR_SIDE * 2];
    uint16_t strip_lengths[LIGHTS_FLOOR_SIDE - 1];
    sr_3d_submesh_t floor_submesh;
    sr_3d_mesh_t floor;
    sr_3d_mesh_t cube;          // In one colour, which its materials give.
    sr_backbuffer_t* checks;
    sr_3d_material_t checked;
    sr_3d_material_t both_sides;
} lights_scene_t;

static lights_scene_t* lights_scene;
static sr_3d_z_buffer_t* lights_z_buffer;

static const sr_3d_material_t lights_floor_material = {
    .diffuse = { LIGHTS_F(0.7f), LIGHTS_F(0.7f), LIGHTS_F(0.7f) },
    .specular = { LIGHTS_F(0.3f), LIGHTS_F(0.3f), LIGHTS_F(0.3f) },
    .shininess = SR_INT32_TO_FIXED(20),
};
static const sr_3d_material_t lights_glazed_material = {
    .diffuse = { LIGHTS_F(0.8f), LIGHTS_F(0.8f), LIGHTS_F(0.8f) },
    .specular = { LIGHTS_F(0.6f), LIGHTS_F(0.6f), LIGHTS_F(0.6f) },
    .shininess = SR_INT32_TO_FIXED(30),
};
static const sr_3d_material_t lights_flat_material = {
    .diffuse = { LIGHTS_F(0.9f), LIGHTS_F(0.8f), LIGHTS_F(0.7f) },
    .shading = SR_3D_SHADE_FLAT,
};
static const sr_3d_material_t lights_lamp_material = {
    .emissive = { SR_FIXED_1, LIGHTS_F(0.7f), LIGHTS_F(0.3f) },
    .shading = SR_3D_SHADE_FLAT,
};

static void lights_scene_create(const sr_allocator_t* allocator)
{
    lights_scene_t* scene = (lights_scene_t*)allocator->allocate(allocator->data, sizeof(lights_scene_t));
    assert(scene != NULL);
    memset(scene, 0, sizeof(*scene));
    // Positions from -1 to just under 1 either way, scaled by the model transform.
    const int32_t last = LIGHTS_FLOOR_SIDE - 1;
    for (int32_t row = 0; row <= last; ++row)
    {
        for (int32_t column = 0; column <= last; ++column)
        {
            const int32_t v = row * LIGHTS_FLOOR_SIDE + column;
            scene->positions[v * 3] = (int16_t)(column * 65534 / last - 32767);
            scene->positions[v * 3 + 2] = (int16_t)(row * 65534 / last - 32767);
            scene->normals[v * 3 + 1] = 127;
        }
    }
    uint32_t count = 0;
    for (int32_t row = 0; row < last; ++row)
    {
        scene->strip_lengths[row] = LIGHTS_FLOOR_SIDE * 2;
        for (int32_t column = 0; column <= last; ++column)
        {
            scene->strips[count++] = (uint16_t)(row * LIGHTS_FLOOR_SIDE + column);
            scene->strips[count++] = (uint16_t)((row + 1) * LIGHTS_FLOOR_SIDE + column);
        }
    }
    scene->floor_submesh.strips = scene->strips;
    scene->floor_submesh.strips_count = (uint16_t)count;
    scene->floor_submesh.strip_lengths = scene->strip_lengths;
    scene->floor_submesh.strip_lengths_count = LIGHTS_FLOOR_SIDE - 1;
    scene->floor_submesh.material = &lights_floor_material;
    scene->floor.positions = scene->positions;
    scene->floor.vertices_count = LIGHTS_FLOOR_SIDE * LIGHTS_FLOOR_SIDE;
    scene->floor.positions_extents[0] = SR_FIXED_1;
    scene->floor.positions_extents[2] = SR_FIXED_1;
    scene->floor.normals = scene->normals;
    scene->cube = cube_mesh;
    scene->cube.vertex_colors = NULL;
    for (uint32_t c = 0; c < 4; ++c) { scene->floor.color[c] = scene->cube.color[c] = 255; }
    scene->floor.submeshes = &scene->floor_submesh;
    scene->floor.submeshes_count = 1;

    scene->checks = sr_pixmap_create(LIGHTS_CHECKS, LIGHTS_CHECKS, NULL, *allocator, *allocator);
    assert(scene->checks != NULL);
    for (int32_t y = 0; y < LIGHTS_CHECKS; ++y)
    {
        sr_pixel_t* row = (sr_pixel_t*)sr_backbuffer_row(scene->checks, y);
        for (int32_t x = 0; x < LIGHTS_CHECKS; ++x) { row[x] = ((x ^ y) & 4) != 0 ? sr_pack_pixel(230, 230, 230) : sr_pack_pixel(120, 120, 130); }
    }
    scene->checked.specular = (sr_3d_color_t){ LIGHTS_F(0.6f), LIGHTS_F(0.6f), LIGHTS_F(0.6f) };
    scene->checked.shininess = SR_INT32_TO_FIXED(10);
    scene->checked.diffuse_map = scene->checks;
    scene->both_sides = *test_character_mesh.submeshes[0].material;
    scene->both_sides.emissive = (sr_3d_color_t){ 0, 0, 0 };
    scene->both_sides.culling = SR_3D_CULL_NONE;
    lights_scene = scene;
}

// A mesh at x, z on the floor, height tall, turned about y by the sine and cosine given.
static void lights_place(sr_3d_transform_t* model, const sr_3d_mesh_t* mesh, sr_fixed_t x, sr_fixed_t z, sr_fixed_t height, sr_fixed_t s, sr_fixed_t c)
{
    const sr_fixed_t scale = SR_FIXED_DIV(height / 2, mesh->positions_extents[1]);
    sr_3d_transform_identity(model);
    sr_3d_transform_translate(model, x, height / 2, z);
    sr_3d_transform_rotate_y(model, s, c);
    sr_3d_transform_scale(model, scale, scale, scale);
    sr_3d_transform_translate(model, -mesh->positions_center[0], -mesh->positions_center[1], -mesh->positions_center[2]);
}

void test_3d_lights(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy)
{
    assert(backbuffer != NULL);
    if (lights_scene == NULL) { lights_scene_create(&backbuffer->display->allocator); }
    // Sized to the backbuffer: again whenever its size changes (a desktop window's can).
    if (lights_z_buffer == NULL || lights_z_buffer->width != backbuffer->width || lights_z_buffer->height != backbuffer->height)
    {
        if (lights_z_buffer != NULL) { sr_3d_z_buffer_destroy(lights_z_buffer); }
        lights_z_buffer = sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, backbuffer->display->allocator);
        assert(lights_z_buffer != NULL);
    }
    const lights_scene_t* scene = lights_scene;

    // 8 units across the floor's middle fit the backbuffer's smaller side.
    sr_3d_camera_t camera;
    camera.half_width = SR_INT32_TO_FIXED(backbuffer->width) / 2 + ox;
    camera.half_height = SR_INT32_TO_FIXED(backbuffer->height) / 2 + oy;
    const int32_t side = backbuffer->width < backbuffer->height ? backbuffer->width : backbuffer->height;
    const sr_fixed_t focal = SR_INT32_TO_FIXED(side) * 5 / 4;
    sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(60), SR_FIXED_1, SR_FIXED_1, SR_INT32_TO_FIXED(40));
    camera.projection.x_scale = SR_FIXED_DIV(focal, camera.half_width);
    camera.projection.y_scale = SR_FIXED_DIV(focal, camera.half_height);
    const sr_fixed_t eye[3] = { 0, LIGHTS_F(5.5f), LIGHTS_F(8.0f) };
    const sr_fixed_t look[3] = { 0, LIGHTS_F(0.4f), 0 };
    const sr_fixed_t up[3] = { 0, SR_FIXED_1, 0 };
    sr_3d_transform_look_at(&camera.transform, eye, look, up);

    // The ambient light and the moon, alone and then with the others.
    sr_3d_lighting_t moonlit = { .ambient = { LIGHTS_F(0.08f), LIGHTS_F(0.1f), LIGHTS_F(0.2f) } };
    const sr_fixed_t moon[3] = { LIGHTS_F(4.0f), LIGHTS_F(6.0f), LIGHTS_F(2.0f) };
    sr_3d_transform_look_at(&moonlit.lights[0].transform, moon, look, up);
    moonlit.lights[0].color = (sr_3d_color_t){ LIGHTS_F(0.2f), LIGHTS_F(0.25f), LIGHTS_F(0.4f) };
    sr_3d_light_t lamp = { .color = { LIGHTS_F(1.8f), LIGHTS_F(1.0f), LIGHTS_F(0.4f) }, .attenuation = { LIGHTS_F(0.5f), 0, LIGHTS_F(0.4f) }, .type = SR_3D_LIGHT_OMNI };
    sr_3d_transform_identity(&lamp.transform);
    sr_3d_transform_translate(&lamp.transform, SR_FIXED_MUL(cosa, LIGHTS_F(1.6f)), LIGHTS_F(1.4f), SR_FIXED_MUL(sina, LIGHTS_F(1.6f)));
    sr_3d_light_t spot = { .color = { LIGHTS_F(0.3f), LIGHTS_F(1.6f), LIGHTS_F(0.5f) }, .spot_angle = SR_INT32_TO_FIXED(28), .spot_exponent = SR_INT32_TO_FIXED(12), .type = SR_3D_LIGHT_SPOT };
    const sr_fixed_t spot_eye[3] = { LIGHTS_F(-2.6f), LIGHTS_F(4.5f), LIGHTS_F(1.0f) };
    const sr_fixed_t spot_look[3] = { LIGHTS_F(-2.2f), 0, 0 };
    sr_3d_transform_look_at(&spot.transform, spot_eye, spot_look, up);
    sr_3d_lighting_t lamplit = moonlit;
    lamplit.lights[1] = lamp;
    // In the last place, with one between them off.
    sr_3d_lighting_t all = lamplit;
    all.lights[SR_3D_MAX_LIGHTS - 1] = spot;

    sr_fill_rect(backbuffer, SR_CLIP_CHECKED_NONE, backbuffer->scissor_x0, backbuffer->scissor_y0,
        (int16_t)(backbuffer->scissor_x1 - backbuffer->scissor_x0 + 1), (int16_t)(backbuffer->scissor_y1 - backbuffer->scissor_y0 + 1), sr_pack_pixel(8, 10, 20));
    sr_3d_z_buffer_clear(lights_z_buffer);

    sr_3d_transform_t model;
    sr_3d_transform_identity(&model);
    sr_3d_transform_scale(&model, SR_INT32_TO_FIXED(LIGHTS_FLOOR_HALF), SR_FIXED_1, SR_INT32_TO_FIXED(LIGHTS_FLOOR_HALF));
    sr_3d_draw_mesh(backbuffer, lights_z_buffer, &camera, &all, &scene->floor, NULL, &model);

    lights_place(&model, &utah_teapot_mesh, LIGHTS_F(-2.3f), 0, LIGHTS_F(1.1f), 0, SR_FIXED_1);
    sr_3d_transform_scale(&model, SR_FIXED_1, SR_FIXED_1, LIGHTS_F(0.7f));
    sr_3d_draw_mesh(backbuffer, lights_z_buffer, &camera, &all, &utah_teapot_mesh, NULL, &model, .material = &lights_glazed_material);

    lights_place(&model, &scene->cube, 0, LIGHTS_F(-0.2f), LIGHTS_F(0.9f), LIGHTS_F(0.6f), LIGHTS_F(0.8f));
    sr_3d_draw_mesh(backbuffer, lights_z_buffer, &camera, &lamplit, &scene->cube, NULL, &model, .material = &scene->checked);

    lights_place(&model, &utah_teapot_mesh, LIGHTS_F(2.3f), 0, LIGHTS_F(1.1f), 0, SR_FIXED_1);
    sr_3d_draw_mesh(backbuffer, lights_z_buffer, &camera, &lamplit, &utah_teapot_mesh, NULL, &model, .material = &lights_flat_material);

    lights_place(&model, &test_character_mesh, LIGHTS_F(0.4f), LIGHTS_F(2.4f), LIGHTS_F(1.5f), 0, SR_FIXED_1);
    sr_3d_draw_mesh(backbuffer, lights_z_buffer, &camera, &lamplit, &test_character_mesh, NULL, &model, .material = &scene->both_sides);
    // Out of the lamp's reach.
    lights_place(&model, &scene->cube, LIGHTS_F(3.4f), LIGHTS_F(-3.4f), LIGHTS_F(0.7f), 0, SR_FIXED_1);
    sr_3d_draw_mesh(backbuffer, lights_z_buffer, &camera, &moonlit, &scene->cube, NULL, &model, .material = &lights_glazed_material);

    sr_3d_transform_identity(&model);
    sr_3d_transform_translate(&model, lamp.transform.t[0], lamp.transform.t[1], lamp.transform.t[2]);
    sr_3d_transform_scale(&model, LIGHTS_F(0.06f), LIGHTS_F(0.06f), LIGHTS_F(0.06f));
    sr_3d_draw_mesh(backbuffer, lights_z_buffer, &camera, &moonlit, &scene->cube, NULL, &model, .material = &lights_lamp_material);
}
