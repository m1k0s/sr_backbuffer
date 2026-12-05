#include "tests.h"
#include "sr_3d.h"

/*
 * test_3d_animation: a hand-built animated mesh, a square column of four segments with key
 * frames of its positions and normals, posed three ways side by side:
 *
 * - On the left, swaying (a looping clip of evenly spaced frames), at a time that swings back
 *   and forth through negative times with the angle, drawn with sr_3d_draw_mesh(). It only
 *   turns, so its blended normals are lit as they are, in model space.
 * - In the middle, squashing (a clip that doesn't loop, with a time for each frame), held at
 *   either end for part of the swing, drawn stretched along x, so its blended normals are
 *   transformed too.
 * - On the right, blended from a sway frame into a squash frame, as a game blends from one clip
 *   into another, through a triangle list (sr_3d_prepare_meshes()) and an instance's pose.
 *
 * Laid out from the backbuffer's size; panning moves the eye. The mesh is built on first use,
 * and its z-buffer and triangle list are made then through the backbuffer's allocator, the
 * z-buffer again when the backbuffer's size changes.
 */

#define ANIMATION_RINGS 5           // The column's rings of four corners, from its foot to its top.
#define ANIMATION_SEGMENT SR_FIXED_1    // Each segment's height,
#define ANIMATION_HALF_WIDTH (SR_FIXED_1 / 2)   // and the column's half-width and half-depth.
#define ANIMATION_RANGE_LOG2 2      // Positions within 4 units of the centre, halfway up.
#define ANIMATION_FRAMES 7
// Each side's two corners at each ring, then the top's four corners.
#define ANIMATION_VERTICES (4 * ANIMATION_RINGS * 2 + 4)
#define ANIMATION_TOP (4 * ANIMATION_RINGS * 2)             // The top's first vertex.
#define ANIMATION_EYE_Z SR_INT32_TO_FIXED(12)

enum { ANIMATION_CLIP_SWAY, ANIMATION_CLIP_SQUASH, ANIMATION_CLIP_COUNT };

static int16_t animation_positions[ANIMATION_FRAMES * ANIMATION_VERTICES * 3];
static int8_t animation_normals[ANIMATION_FRAMES * ANIMATION_VERTICES * 3];

// Stores vertex v's position and normal in one key frame's.
static void animation_set_vertex(int16_t* positions, int8_t* normals, uint32_t v, const sr_fixed_t* position, sr_fixed_t center_y, const sr_fixed_t* normal)
{
    int16_t* p = &positions[v * 3];
    p[0] = SR_3D_FIXED_TO_POSITION(position[0], ANIMATION_RANGE_LOG2);
    p[1] = SR_3D_FIXED_TO_POSITION(position[1] - center_y, ANIMATION_RANGE_LOG2);
    p[2] = SR_3D_FIXED_TO_POSITION(position[2], ANIMATION_RANGE_LOG2);
    int8_t* n = &normals[v * 3];
    n[0] = SR_3D_FIXED_TO_NORMAL(normal[0]);
    n[1] = SR_3D_FIXED_TO_NORMAL(normal[1]);
    n[2] = SR_3D_FIXED_TO_NORMAL(normal[2]);
}

// The sine and cosine of an angle in degrees, of either sign.
static void animation_trig(sr_fixed_t degrees, sr_fixed_t* s, sr_fixed_t* c)
{
    sr_maths_trig(degrees < 0 ? degrees + SR_INT32_TO_FIXED(360) : degrees, s, c);
}

// One key frame: the column bent over by bend degrees at its top, an even arc, then its height
// scaled by squash and its width and depth spread to match.
static void animation_build_frame(uint32_t frame, sr_fixed_t bend, sr_fixed_t squash)
{
    int16_t* positions = &animation_positions[frame * ANIMATION_VERTICES * 3];
    int8_t* normals = &animation_normals[frame * ANIMATION_VERTICES * 3];
    const sr_fixed_t segment = SR_FIXED_MUL(ANIMATION_SEGMENT, squash);
    const sr_fixed_t half_width = SR_FIXED_DIV(ANIMATION_HALF_WIDTH, squash);
    // The centre, halfway up the straight column.
    const sr_fixed_t center_y = ANIMATION_SEGMENT * (ANIMATION_RINGS - 1) / 2;
    sr_fixed_t x = 0;
    sr_fixed_t y = 0;
    sr_fixed_t s = 0;
    sr_fixed_t c = SR_FIXED_1;
    sr_fixed_t corners[4][3];
    for (int32_t ring = 0; ring < ANIMATION_RINGS; ++ring)
    {
        if (ring > 0)
        {
            // Up the segment, along the direction halfway between the rings' angles.
            sr_fixed_t ms, mc;
            animation_trig(bend * (2 * ring - 1) / (2 * (ANIMATION_RINGS - 1)), &ms, &mc);
            x += SR_FIXED_MUL(segment, ms);
            y += SR_FIXED_MUL(segment, mc);
            animation_trig(bend * ring / (ANIMATION_RINGS - 1), &s, &c);
        }
        // The corners, looking down: front left, front right, back right, back left. The ring
        // lies across the column's axis, (s, c) in x and y.
        const sr_fixed_t across_x = SR_FIXED_MUL(half_width, c);
        const sr_fixed_t across_y = SR_FIXED_MUL(half_width, -s);
        const sr_fixed_t ring_corners[4][3] = {
            { x - across_x, y - across_y, half_width },
            { x + across_x, y + across_y, half_width },
            { x + across_x, y + across_y, -half_width },
            { x - across_x, y - across_y, -half_width },
        };
        // The sides' normals: front, right, back, left. Side k runs from corner k to the next.
        const sr_fixed_t sides[4][3] = { { 0, 0, SR_FIXED_1 }, { c, -s, 0 }, { 0, 0, -SR_FIXED_1 }, { -c, s, 0 } };
        for (uint32_t k = 0; k < 4; ++k)
        {
            const uint32_t v = (k * ANIMATION_RINGS + (uint32_t)ring) * 2;
            animation_set_vertex(positions, normals, v, ring_corners[k], center_y, sides[k]);
            animation_set_vertex(positions, normals, v + 1, ring_corners[(k + 1) % 4], center_y, sides[k]);
            for (uint32_t i = 0; i < 3; ++i) { corners[k][i] = ring_corners[k][i]; }
        }
    }
    // The top's, the last ring's corners with a normal along the axis, in strip order.
    const sr_fixed_t top_normal[3] = { s, c, 0 };
    static const uint8_t top_corners[4] = { 0, 1, 3, 2 };
    for (uint32_t k = 0; k < 4; ++k)
    {
        animation_set_vertex(positions, normals, ANIMATION_TOP + k, corners[top_corners[k]], center_y, top_normal);
    }
}

static const sr_3d_mesh_t* animation_mesh(void)
{
    static const sr_3d_material_t material = {
        .ambient = { SR_FLOAT_TO_FIXED(0.2), SR_FLOAT_TO_FIXED(0.15), SR_FLOAT_TO_FIXED(0.1) },
        .diffuse = { SR_FLOAT_TO_FIXED(0.9), SR_FLOAT_TO_FIXED(0.7), SR_FLOAT_TO_FIXED(0.4) },
        .specular = { SR_FLOAT_TO_FIXED(0.3), SR_FLOAT_TO_FIXED(0.3), SR_FLOAT_TO_FIXED(0.3) },
        .shininess = SR_FLOAT_TO_FIXED(20),
        .alpha = SR_FIXED_1,
        .shading = SR_3D_SHADE_SMOOTH,
        .culling = SR_3D_CULL_BACK,
    };
    // Each side a strip up the column, from its left corner to its right at each ring as seen
    // from outside; then the top, seen from above.
    static uint16_t strips[ANIMATION_VERTICES];
    static uint16_t strip_lengths[5];
    static const sr_fixed_t squash_times[] = { 0, SR_FLOAT_TO_FIXED(0.3f), SR_FIXED_1 };
    static const sr_3d_animation_clip_t clips[ANIMATION_CLIP_COUNT] = {
        // Straight, over to the right, straight, over to the left, round again.
        { .frame_times = NULL, .frames_per_second = SR_INT32_TO_FIXED(2), .first_frame = 0, .frames_count = 4, .loops = true },
        // Straight, squashed by 0.3 s, straight again at 1 s.
        { .frame_times = squash_times, .frames_per_second = 0, .first_frame = 4, .frames_count = 3, .loops = false },
    };
    static sr_3d_submesh_t submesh;
    static sr_3d_mesh_t mesh;
    if (mesh.positions != NULL) { return &mesh; }

    animation_build_frame(0, 0, SR_FIXED_1);
    animation_build_frame(1, SR_INT32_TO_FIXED(40), SR_FIXED_1);
    animation_build_frame(2, 0, SR_FIXED_1);
    animation_build_frame(3, SR_INT32_TO_FIXED(-40), SR_FIXED_1);
    animation_build_frame(4, 0, SR_FIXED_1);
    animation_build_frame(5, 0, SR_FLOAT_TO_FIXED(0.6f));
    animation_build_frame(6, 0, SR_FIXED_1);

    // The vertices are laid out in strip order.
    for (uint32_t j = 0; j < ANIMATION_VERTICES; ++j) { strips[j] = (uint16_t)j; }
    for (uint32_t k = 0; k < 4; ++k) { strip_lengths[k] = ANIMATION_RINGS * 2; }
    strip_lengths[4] = 4;

    submesh.strips = strips;
    submesh.strips_count = ANIMATION_VERTICES;
    submesh.strip_lengths = strip_lengths;
    submesh.strip_lengths_count = 5;
    submesh.material = &material;
    mesh.positions = animation_positions;
    mesh.vertices_count = ANIMATION_VERTICES;
    mesh.positions_range_log2 = ANIMATION_RANGE_LOG2;
    mesh.positions_center[1] = ANIMATION_SEGMENT * (ANIMATION_RINGS - 1) / 2;
    mesh.normals = animation_normals;
    mesh.frames_count = ANIMATION_FRAMES;
    mesh.clips = clips;
    mesh.clips_count = ANIMATION_CLIP_COUNT;
    for (uint32_t c = 0; c < 4; ++c) { mesh.color[c] = 255; }
    mesh.submeshes = &submesh;
    mesh.submeshes_count = 1;
    sr_3d_mesh_compute_extents(&mesh);
    return &mesh;
}

void test_3d_animation(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy)
{
    assert(backbuffer != NULL);

    static sr_3d_z_buffer_t* z_buffer;
    static sr_3d_triangle_list_t* list;

    const sr_3d_mesh_t* mesh = animation_mesh();
    if (list == NULL)
    {
        list = sr_3d_triangle_list_create(backbuffer->allocator, 1);
        assert(list != NULL);
    }
    if (z_buffer == NULL || z_buffer->width != backbuffer->width || z_buffer->height != backbuffer->height)
    {
        if (z_buffer != NULL) { sr_3d_z_buffer_destroy(z_buffer); }
        z_buffer = sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, backbuffer->allocator);
        assert(z_buffer != NULL);
    }

    // As test_3d_edge_cases: the columns' plane, 12 units away, is 12 units high.
    sr_3d_camera_t camera;
    camera.half_width = SR_INT32_TO_FIXED(backbuffer->width) / 2;
    camera.half_height = SR_INT32_TO_FIXED(backbuffer->height) / 2;
    const sr_fixed_t focal = SR_INT32_TO_FIXED(backbuffer->height);
    sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(60), SR_FIXED_1, SR_FLOAT_TO_FIXED(0.5f), SR_INT32_TO_FIXED(100));
    camera.projection.x_scale = SR_FIXED_DIV(focal, camera.half_width);
    camera.projection.y_scale = SR_FIXED_DIV(focal, camera.half_height);
    const sr_fixed_t pixels_per_unit = focal / SR_FIXED_TO_INT32(ANIMATION_EYE_Z);
    sr_3d_transform_identity(&camera.transform);
    sr_3d_transform_translate(&camera.transform, SR_FIXED_DIV(-ox, pixels_per_unit), SR_FIXED_DIV(oy, pixels_per_unit), ANIMATION_EYE_Z);

    // A white light from above, to the right and in front.
    sr_3d_light_t light;
    light.color.r = SR_FIXED_1;
    light.color.g = SR_FIXED_1;
    light.color.b = SR_FIXED_1;
    sr_fixed_t s, c;
    sr_3d_transform_identity(&light.transform);
    sr_maths_trig(SR_INT32_TO_FIXED(30), &s, &c);
    sr_3d_transform_rotate_y(&light.transform, s, c);
    sr_maths_trig(SR_INT32_TO_FIXED(35), &s, &c);
    sr_3d_transform_rotate_x(&light.transform, -s, c);

    sr_3d_z_buffer_clear(z_buffer);
    sr_fixed_t tilt_s, tilt_c;
    sr_maths_trig(SR_INT32_TO_FIXED(15), &tilt_s, &tilt_c);
    sr_3d_transform_t model;
    sr_3d_pose_t pose;

    // Swaying, from -3 s to 3 s and back: a turn and a half of the clip either way.
    sr_3d_animation_pose(&mesh->clips[ANIMATION_CLIP_SWAY], 3 * sina, &pose);
    sr_3d_transform_identity(&model);
    sr_3d_transform_translate(&model, SR_INT32_TO_FIXED(-4), SR_INT32_TO_FIXED(-3), 0);
    sr_3d_transform_rotate_x(&model, tilt_s, tilt_c);
    sr_3d_transform_rotate_y(&model, sina, cosa);
    sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &light, mesh, &pose, &model);

    // Squashing, from -0.2 s to 1.2 s: held at either end for a little of the swing.
    sr_3d_animation_pose(&mesh->clips[ANIMATION_CLIP_SQUASH], SR_FLOAT_TO_FIXED(0.5f) + SR_FIXED_MUL(cosa, SR_FLOAT_TO_FIXED(0.7f)), &pose);
    sr_3d_transform_identity(&model);
    sr_3d_transform_translate(&model, 0, SR_INT32_TO_FIXED(-3), 0);
    sr_3d_transform_rotate_x(&model, tilt_s, tilt_c);
    sr_3d_transform_scale(&model, SR_FLOAT_TO_FIXED(1.6f), SR_FIXED_1, SR_FIXED_1);
    sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &light, mesh, &pose, &model);

    // From over to the right into squashed, through a list.
    sr_3d_mesh_instance_t instance;
    instance.mesh = mesh;
    instance.material = NULL;
    instance.pose.frame = 1;
    instance.pose.next_frame = 5;
    instance.pose.blend = (sina + SR_FIXED_1) / 2;
    sr_3d_transform_identity(&instance.model);
    sr_3d_transform_translate(&instance.model, SR_INT32_TO_FIXED(4), SR_INT32_TO_FIXED(-3), 0);
    sr_3d_transform_rotate_x(&instance.model, tilt_s, tilt_c);
    sr_3d_transform_rotate_y(&instance.model, -sina, cosa);
    sr_3d_prepare_meshes(list, backbuffer, z_buffer, &camera, &light, &instance, 1);
    sr_3d_draw_triangle_list(list, backbuffer);
}
