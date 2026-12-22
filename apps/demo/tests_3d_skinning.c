#include "tests.h"
#include "sr_3d.h"
#include "cube.h"

/*
 * test_3d_skinning: a hand-built skinned mesh, a square column of four segments on three
 * bones, posed three ways side by side:
 *
 * - On the left, swaying (a looping clip of evenly spaced frames), at a time that swings back
 *   and forth through negative times with the angle, drawn with sr_3d_draw_mesh(), with a cube
 *   on its top bone (sr_3d_skin_bone_transform()). It only turns, so its normals are lit in
 *   model space.
 * - In the middle, twisting with its top bone growing (a clip that doesn't loop, with a time for
 *   each frame), drawn stretched along x, so its normals are transformed and renormalised too.
 * - On the right, blended from a sway frame into a twist frame, as a game blends from one clip
 *   into another, through a triangle list (sr_3d_prepare_meshes()) and an instance's pose, with
 *   a cube on its top bone growing with it.
 *
 * The foot's ring, the middle one and the top's are on one bone each, the foot's, the middle's
 * and the top's; the rings between are on the two bones either side, half each. The middle bone
 * turns about the second ring and the top one about the fourth. Laid out from the backbuffer's
 * size; panning moves the eye. The mesh is built on first use, and its z-buffer and triangle
 * list are made then through the backbuffer's allocator, the z-buffer again when the
 * backbuffer's size changes.
 */

#define SKINNING_RINGS 5            // The column's rings of four corners, from its foot to its top.
#define SKINNING_SEGMENT SR_FIXED_1 // Each segment's height,
#define SKINNING_HALF_WIDTH (SR_FIXED_1 / 2)    // and the column's half-width and half-depth.
#define SKINNING_RANGE_LOG2 2       // Positions within 4 units of the centre, halfway up.
#define SKINNING_BONES 3
#define SKINNING_FRAMES 7
// Each side's two corners at each ring, then the top's four corners.
#define SKINNING_VERTICES (4 * SKINNING_RINGS * 2 + 4)
#define SKINNING_EYE_Z SR_INT32_TO_FIXED(12)

enum { SKINNING_CLIP_SWAY, SKINNING_CLIP_TWIST, SKINNING_CLIP_COUNT };

static int16_t skinning_positions[SKINNING_VERTICES * 3];
static int8_t skinning_normals[SKINNING_VERTICES * 3];
static sr_3d_skin_vertex_t skinning_skin_vertices[SKINNING_VERTICES];
static int16_t skinning_frames[SKINNING_FRAMES * SKINNING_BONES * SR_3D_SKIN_BONE_SIZE];

// The centre, halfway up the column.
static const sr_fixed_t skinning_center_y = SKINNING_SEGMENT * (SKINNING_RINGS - 1) / 2;

#define SKINNING_TOP (((SKINNING_RINGS + 1) / 2) * 8)   // The top's first vertex, after the even rings.

// Where a ring's vertices are stored, its four sides' two corners each: the rings on one bone
// (the even ones) first, as a skin wants, then the top's four, then the rings on two bones.
static uint32_t skinning_ring_vertex(uint32_t ring, uint32_t side, uint32_t corner)
{
    const uint32_t first = ring % 2 == 0 ? ring / 2 * 8 : SKINNING_TOP + 4 + ring / 2 * 8;
    return first + side * 2 + corner;
}

// Stores vertex v at rest, on its bones.
static void skinning_set_vertex(uint32_t v, const sr_fixed_t* position, const sr_fixed_t* normal, uint32_t bone, uint32_t second_bone, uint32_t weight)
{
    int16_t* p = &skinning_positions[v * 3];
    p[0] = SR_3D_FIXED_TO_POSITION(position[0], SKINNING_RANGE_LOG2);
    p[1] = SR_3D_FIXED_TO_POSITION(position[1] - skinning_center_y, SKINNING_RANGE_LOG2);
    p[2] = SR_3D_FIXED_TO_POSITION(position[2], SKINNING_RANGE_LOG2);
    int8_t* n = &skinning_normals[v * 3];
    n[0] = SR_3D_FIXED_TO_NORMAL(normal[0]);
    n[1] = SR_3D_FIXED_TO_NORMAL(normal[1]);
    n[2] = SR_3D_FIXED_TO_NORMAL(normal[2]);
    skinning_skin_vertices[v].bones[0] = (uint8_t)bone;
    skinning_skin_vertices[v].bones[1] = (uint8_t)second_bone;
    skinning_skin_vertices[v].weight = (uint8_t)weight;
}

// Stores a bone's transform in a key frame: a rotation, a translation and a scale.
static void skinning_set_bone(uint32_t frame, uint32_t bone, const sr_3d_quaternion_t* q, const sr_fixed_t* t, sr_fixed_t scale)
{
    int16_t* key = &skinning_frames[(frame * SKINNING_BONES + bone) * SR_3D_SKIN_BONE_SIZE];
    const int32_t shift = SR_3D_QUATERNION_SHIFT - SR_3D_SKIN_ROTATION_SHIFT;
    const int32_t half = 1 << (shift - 1);
    key[0] = (int16_t)((q->x + half) >> shift);
    key[1] = (int16_t)((q->y + half) >> shift);
    key[2] = (int16_t)((q->z + half) >> shift);
    key[3] = (int16_t)((q->w + half) >> shift);
    key[4] = SR_3D_FIXED_TO_POSITION(t[0], SKINNING_RANGE_LOG2);
    key[5] = SR_3D_FIXED_TO_POSITION(t[1], SKINNING_RANGE_LOG2);
    key[6] = SR_3D_FIXED_TO_POSITION(t[2], SKINNING_RANGE_LOG2);
    key[7] = (int16_t)(((int64_t)scale * (1 << SR_3D_SKIN_SCALE_SHIFT) + SR_FIXED_1 / 2) / SR_FIXED_1);
}

// One key frame: the middle bone turned about the second ring and the top bone about the fourth
// by its own turn as well, each by bend degrees about z and twist degrees about the column's
// axis, and the top bone grown by grow about the fourth ring. Each bone's transform is from the
// column at rest, in model space, as a skin holds them: a turn about a ring at height h is a
// translation of h up, the turn, and h down again.
static void skinning_build_frame(uint32_t frame, sr_fixed_t bend, sr_fixed_t twist, sr_fixed_t grow)
{
    static const sr_3d_quaternion_t identity = { 0, 0, 0, SR_3D_QUATERNION_ONE };
    static const sr_fixed_t zero[3] = { 0, 0, 0 };
    skinning_set_bone(frame, 0, &identity, zero, SR_FIXED_1);

    sr_3d_quaternion_t bend_q, twist_q, turn;
    sr_3d_quaternion_rotation(&bend_q, bend, 0, 0, SR_FIXED_1);
    sr_3d_quaternion_rotation(&twist_q, twist, 0, SR_FIXED_1, 0);
    sr_3d_quaternion_multiply(&turn, &bend_q, &twist_q);
    sr_3d_transform_t transform;
    sr_3d_quaternion_t rotation = identity;
    sr_3d_transform_identity(&transform);
    for (uint32_t bone = 1; bone < SKINNING_BONES; ++bone)
    {
        const sr_fixed_t pivot = SKINNING_SEGMENT * (sr_fixed_t)(2 * bone - 1);
        sr_3d_transform_translate(&transform, 0, pivot, 0);
        sr_3d_transform_rotate(&transform, &turn);
        const sr_fixed_t scale = bone == SKINNING_BONES - 1 ? grow : SR_FIXED_1;
        sr_3d_transform_scale(&transform, scale, scale, scale);
        sr_3d_transform_translate(&transform, 0, -pivot, 0);
        sr_3d_quaternion_multiply(&rotation, &rotation, &turn);
        skinning_set_bone(frame, bone, &rotation, transform.t, scale);
    }
}

static const sr_3d_mesh_t* skinning_mesh(void)
{
    static const sr_3d_material_t material = {
        .emissive = { SR_FLOAT_TO_FIXED(0.15), SR_FLOAT_TO_FIXED(0.15), SR_FLOAT_TO_FIXED(0.2) },
        .diffuse = { SR_FLOAT_TO_FIXED(0.5), SR_FLOAT_TO_FIXED(0.75), SR_FLOAT_TO_FIXED(0.9) },
        .specular = { SR_FLOAT_TO_FIXED(0.3), SR_FLOAT_TO_FIXED(0.3), SR_FLOAT_TO_FIXED(0.3) },
        .shininess = SR_FLOAT_TO_FIXED(20),
        .shading = SR_3D_SHADE_SMOOTH,
        .culling = SR_3D_CULL_BACK,
    };
    // Each side a strip up the column, from its left corner to its right at each ring as seen
    // from outside; then the top, seen from above.
    static uint16_t strips[SKINNING_VERTICES];
    static uint16_t strip_lengths[5];
    static const sr_fixed_t twist_times[] = { 0, SR_FLOAT_TO_FIXED(0.4f), SR_FIXED_1 };
    static const sr_3d_animation_clip_t clips[SKINNING_CLIP_COUNT] = {
        // Straight, over to the right, straight, over to the left, round again.
        { .frame_times = NULL, .frames_per_second = SR_INT32_TO_FIXED(2), .first_frame = 0, .frames_count = 4, .loops = true },
        // Straight, twisted with its top grown by 0.4 s, straight again at 1 s.
        { .frame_times = twist_times, .frames_per_second = 0, .first_frame = 4, .frames_count = 3, .loops = false },
    };
    static sr_3d_skin_t skin;
    static sr_3d_submesh_t submesh;
    static sr_3d_mesh_t mesh;
    if (mesh.positions != NULL) { return &mesh; }

    // At rest: the corners, looking down, front left, front right, back right, back left, and
    // the sides' normals, front, right, back, left. Side k runs from corner k to the next.
    const sr_fixed_t w = SKINNING_HALF_WIDTH;
    const sr_fixed_t corners[4][2] = { { -w, w }, { w, w }, { w, -w }, { -w, -w } };
    static const sr_fixed_t sides[4][3] = { { 0, 0, SR_FIXED_1 }, { SR_FIXED_1, 0, 0 }, { 0, 0, -SR_FIXED_1 }, { -SR_FIXED_1, 0, 0 } };
    uint32_t j = 0;
    for (uint32_t k = 0; k < 4; ++k)
    {
        for (uint32_t ring = 0; ring < SKINNING_RINGS; ++ring)
        {
            const sr_fixed_t y = SKINNING_SEGMENT * (sr_fixed_t)ring;
            // An even ring on the bone ring / 2; an odd one half on the bones either side.
            const uint32_t bone = ring / 2;
            const uint32_t second_bone = ring % 2 != 0 ? bone + 1 : bone;
            const uint32_t weight = ring % 2 != 0 ? 128 : 0;
            for (uint32_t corner = 0; corner < 2; ++corner)
            {
                const sr_fixed_t* xz = corners[(k + corner) % 4];
                const sr_fixed_t position[3] = { xz[0], y, xz[1] };
                const uint32_t v = skinning_ring_vertex(ring, k, corner);
                skinning_set_vertex(v, position, sides[k], bone, second_bone, weight);
                strips[j++] = (uint16_t)v;
            }
        }
    }
    // The top, on the top bone, in strip order.
    static const uint8_t top_corners[4] = { 0, 1, 3, 2 };
    static const sr_fixed_t up[3] = { 0, SR_FIXED_1, 0 };
    for (uint32_t k = 0; k < 4; ++k)
    {
        const sr_fixed_t* xz = corners[top_corners[k]];
        const sr_fixed_t position[3] = { xz[0], SKINNING_SEGMENT * (SKINNING_RINGS - 1), xz[1] };
        skinning_set_vertex(SKINNING_TOP + k, position, up, SKINNING_BONES - 1, SKINNING_BONES - 1, 0);
        strips[j++] = (uint16_t)(SKINNING_TOP + k);
    }
    for (uint32_t k = 0; k < 4; ++k) { strip_lengths[k] = SKINNING_RINGS * 2; }
    strip_lengths[4] = 4;

    skinning_build_frame(0, 0, 0, SR_FIXED_1);
    skinning_build_frame(1, SR_INT32_TO_FIXED(-20), 0, SR_FIXED_1);
    skinning_build_frame(2, 0, 0, SR_FIXED_1);
    skinning_build_frame(3, SR_INT32_TO_FIXED(20), 0, SR_FIXED_1);
    skinning_build_frame(4, 0, 0, SR_FIXED_1);
    skinning_build_frame(5, 0, SR_INT32_TO_FIXED(35), SR_FLOAT_TO_FIXED(1.5f));
    skinning_build_frame(6, 0, 0, SR_FIXED_1);

    skin.vertices = skinning_skin_vertices;
    skin.rigid_count = SKINNING_TOP + 4;
    skin.frames = skinning_frames;
    skin.frames_count = SKINNING_FRAMES;
    skin.bones_count = SKINNING_BONES;

    submesh.strips = strips;
    submesh.strips_count = SKINNING_VERTICES;
    submesh.strip_lengths = strip_lengths;
    submesh.strip_lengths_count = 5;
    submesh.material = &material;
    mesh.positions = skinning_positions;
    mesh.vertices_count = SKINNING_VERTICES;
    mesh.positions_range_log2 = SKINNING_RANGE_LOG2;
    mesh.positions_center[1] = skinning_center_y;
    mesh.normals = skinning_normals;
    mesh.skin = &skin;
    mesh.clips = clips;
    mesh.clips_count = SKINNING_CLIP_COUNT;
    for (uint32_t c = 0; c < 4; ++c) { mesh.color[c] = 255; }
    mesh.submeshes = &submesh;
    mesh.submeshes_count = 1;
    sr_3d_mesh_compute_extents(&mesh);
    return &mesh;
}

// Draws a cube on a posed column's top bone (sr_3d_skin_bone_transform()), sitting on its top,
// turning and growing with it.
static void skinning_draw_cube(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_lighting_t* lighting, const sr_3d_mesh_t* mesh, const sr_3d_pose_t* pose, const sr_3d_transform_t* model)
{
    sr_3d_transform_t top;
    sr_3d_skin_bone_transform(mesh, pose, SKINNING_BONES - 1, &top);
    sr_3d_transform_t cube_model;
    sr_3d_transform_multiply(&cube_model, model, &top);
    sr_3d_transform_translate(&cube_model, 0, SKINNING_SEGMENT * (SKINNING_RINGS - 1) + SR_FLOAT_TO_FIXED(0.3f), 0);
    sr_3d_transform_scale(&cube_model, SR_FLOAT_TO_FIXED(0.3f), SR_FLOAT_TO_FIXED(0.3f), SR_FLOAT_TO_FIXED(0.3f));
    sr_3d_draw_mesh(backbuffer, z_buffer, camera, lighting, &cube_mesh, NULL, &cube_model);
}

void test_3d_skinning(sr_backbuffer_t* backbuffer, sr_fixed_t sina, sr_fixed_t cosa, sr_fixed_t ox, sr_fixed_t oy)
{
    assert(backbuffer != NULL);

    static sr_3d_z_buffer_t* z_buffer;
    static sr_3d_triangle_list_t* list;

    const sr_3d_mesh_t* mesh = skinning_mesh();
    if (list == NULL)
    {
        list = sr_3d_triangle_list_create(backbuffer->display->allocator, 1);
        assert(list != NULL);
    }
    if (z_buffer == NULL || z_buffer->width != backbuffer->width || z_buffer->height != backbuffer->height)
    {
        if (z_buffer != NULL) { sr_3d_z_buffer_destroy(z_buffer); }
        z_buffer = sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, backbuffer->display->allocator);
        assert(z_buffer != NULL);
    }

    // The columns' plane, 12 units away, is 12 units high.
    sr_3d_camera_t camera;
    camera.half_width = SR_INT32_TO_FIXED(backbuffer->width) / 2;
    camera.half_height = SR_INT32_TO_FIXED(backbuffer->height) / 2;
    const sr_fixed_t focal = SR_INT32_TO_FIXED(backbuffer->height);
    sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(60), SR_FIXED_1, SR_FLOAT_TO_FIXED(0.5f), SR_INT32_TO_FIXED(100));
    camera.projection.x_scale = SR_FIXED_DIV(focal, camera.half_width);
    camera.projection.y_scale = SR_FIXED_DIV(focal, camera.half_height);
    const sr_fixed_t pixels_per_unit = focal / SR_FIXED_TO_INT32(SKINNING_EYE_Z);
    sr_3d_transform_identity(&camera.transform);
    sr_3d_transform_translate(&camera.transform, SR_FIXED_DIV(-ox, pixels_per_unit), SR_FIXED_DIV(oy, pixels_per_unit), SKINNING_EYE_Z);

    // A white light from above, to the right and in front.
    sr_3d_lighting_t lighting = { 0 };
    lighting.lights[0].color.r = SR_FIXED_1;
    lighting.lights[0].color.g = SR_FIXED_1;
    lighting.lights[0].color.b = SR_FIXED_1;
    sr_fixed_t s, c;
    sr_3d_transform_identity(&lighting.lights[0].transform);
    sr_maths_trig(SR_INT32_TO_FIXED(30), &s, &c);
    sr_3d_transform_rotate_y(&lighting.lights[0].transform, s, c);
    sr_maths_trig(SR_INT32_TO_FIXED(35), &s, &c);
    sr_3d_transform_rotate_x(&lighting.lights[0].transform, -s, c);

    sr_3d_z_buffer_clear(z_buffer);
    sr_fixed_t tilt_s, tilt_c;
    sr_maths_trig(SR_INT32_TO_FIXED(15), &tilt_s, &tilt_c);
    sr_3d_transform_t model;
    sr_3d_pose_t pose;

    // Swaying, from -3 s to 3 s and back: a turn and a half of the clip either way, with a cube
    // on its top bone, sitting on its top.
    sr_3d_animation_pose(&mesh->clips[SKINNING_CLIP_SWAY], 3 * sina, &pose);
    sr_3d_transform_identity(&model);
    sr_3d_transform_translate(&model, SR_INT32_TO_FIXED(-4), SR_INT32_TO_FIXED(-3), 0);
    sr_3d_transform_rotate_x(&model, tilt_s, tilt_c);
    sr_3d_transform_rotate_y(&model, sina, cosa);
    sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, mesh, &pose, &model);
    skinning_draw_cube(backbuffer, z_buffer, &camera, &lighting, mesh, &pose, &model);

    // Twisting, from -0.2 s to 1.2 s: held at either end for a little of the swing.
    sr_3d_animation_pose(&mesh->clips[SKINNING_CLIP_TWIST], SR_FLOAT_TO_FIXED(0.5f) + SR_FIXED_MUL(cosa, SR_FLOAT_TO_FIXED(0.7f)), &pose);
    sr_3d_transform_identity(&model);
    sr_3d_transform_translate(&model, 0, SR_INT32_TO_FIXED(-3), 0);
    sr_3d_transform_rotate_x(&model, tilt_s, tilt_c);
    sr_3d_transform_scale(&model, SR_FLOAT_TO_FIXED(1.6f), SR_FIXED_1, SR_FIXED_1);
    sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &lighting, mesh, &pose, &model);

    // From over to the right into twisted and grown, through a list, with a cube on top too.
    sr_3d_mesh_instance_t instance;
    instance.mesh = mesh;
    instance.material = NULL;
    instance.fog = NULL;
    instance.fade = 0;
    instance.submeshes = 0;
    instance.lighting = NULL;
    instance.pose.frame = 1;
    instance.pose.next_frame = 5;
    instance.pose.blend = (sina + SR_FIXED_1) / 2;
    sr_3d_transform_identity(&instance.model);
    sr_3d_transform_translate(&instance.model, SR_INT32_TO_FIXED(4), SR_INT32_TO_FIXED(-3), 0);
    sr_3d_transform_rotate_x(&instance.model, tilt_s, tilt_c);
    sr_3d_transform_rotate_y(&instance.model, -sina, cosa);
    sr_3d_prepare_meshes(list, backbuffer, z_buffer, &camera, &lighting, &instance, 1);
    sr_3d_draw_triangle_list(list, backbuffer);
    skinning_draw_cube(backbuffer, z_buffer, &camera, &lighting, mesh, &instance.pose, &instance.model);
}
