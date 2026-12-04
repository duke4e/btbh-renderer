/* RFC 0024 phase 0: the occlusion probe (DIAGNOSTIC ONLY, branch diag/occlusion-probe), on a synthetic scene in a
 * hidden window (a debug device).
 *
 * The scene, seen from z 10 toward -z: a ground, a wall (x -3..3, y 0..4, z +-0.25), a second wall to the right that a
 * phase removes, and 0.5 cubes, each a draw of its own and a candidate with its box: two deep behind the wall (A0, A1),
 * one beside it and one above it (V0, V1, always seen), one at the wall's edge (E0, half hidden as the camera pans),
 * one behind the second wall (C), and one beside the wall that only a moving cube (a transient batch: a mover) hides
 * (M). The static ones are instances of one persistent buffer (as v2's kit chunks); the mover's are transient.
 * - The pan (40 frames, the eye from x -1 to 1, no waits: the read-back's natural lag): the first call has no read-back,
 *   then each is 1 to 4 frames old (frames_late), most frames test; whatever is culled is hidden from that frame's own
 *   camera (a CPU ray test of 150 points on each box against the wall, the second wall and the mover: never a box the
 *   moving camera sees); A0 and A1 are culled on most tested frames; V0 and V1 never; M never (the mover's hole).
 * - At rest: a frame with the culled draws dropped (the visibility the probe wrote) is byte for byte the frame with
 *   everything drawn.
 * - Movers: without holes (NO_AUTO_HOLES) M is culled behind the mover, and the frame the mover leaves it is culled
 *   while seen (the late reveal the RFC's holes remove); with holes, never.
 * - Changed: the second wall removed with its box as `changed`: C is drawn from that frame; without it, C is culled
 *   that frame while seen.
 * - Cuts: FRAME_RESET (and the post's temporal_reset) cull nothing until a newer read-back; an eye moved past
 *   cut_distance culls nothing; DRY_RUN counts and writes no byte; QUERY_ONLY keeps nothing; the refusals.
 * - BTBH_DEBUG_OCCLUSION=1: a lying box (V0's given as one behind the wall) is culled, its byte left 1, and the next
 *   frame draws V0 magenta.
 * - Submissions: frames finished by the canvas (its plain submit, and with frame telemetry on) give read-backs 1 to 4
 *   frames old. Under the cost log (BTBH_GPU_COST_LOG=1: CTest's _cost_log run) each canvas frame is waited for, so a
 *   read-back is exactly 1 frame old, and the split frames print occlusion_ms.
 * - Off: the probe released; the frames draw as before.
 *
 * BTBH_OCCLUSION_SMOKE_VERBOSE=1 prints each pan and canvas frame's report.
 *
 * It needs a GPU and the production shaders; with no device it is skipped (77). */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_internal.h"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_stdinc.h>

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <io.h>
#define smoke_dup _dup
#define smoke_dup2 _dup2
#define smoke_fileno _fileno
#define smoke_close _close
#else
#include <unistd.h>
#define smoke_dup dup
#define smoke_dup2 dup2
#define smoke_fileno fileno
#define smoke_close close
#endif

#if !defined(BTBH_GPU_HAS_OCCLUSION_PROBE_TEST)
#error "the occlusion probe's diagnostic API (diag/occlusion-probe)"
#endif

#define SMOKE_SKIP 77
#define WIDTH 512u
#define HEIGHT 320u
#define FLOATS 24u

#if defined(__APPLE__)
#define SMOKE_SHADER_EXTENSION ".metallib"
#define SMOKE_SHADER_FORMAT BTBH_GPU_SHADER_FORMAT_METALLIB
#define SMOKE_BACKEND BTBH_GPU_BACKEND_METAL
#else
#define SMOKE_SHADER_EXTENSION ".spv"
#define SMOKE_SHADER_FORMAT BTBH_GPU_SHADER_FORMAT_SPIRV
#define SMOKE_BACKEND BTBH_GPU_BACKEND_VULKAN
#endif

static const char *const shader_names[14] = {
    "production_model.vert", "production_animated_model.vert", "production_shadow_fast.vert",
    "production_shadow_fast.frag", "production_shadow.vert", "production_animated_shadow.vert",
    "production_shadow.frag", "production_model.frag", "production_model_unshadowed.frag", "production_post.vert",
    "production_post.frag", "production_canvas.vert", "production_canvas.frag", "production_canvas_textured.frag",
};
static char shader_paths[14][1100];
static int checks;

#define SHADERS \
    shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3], shader_paths[4], shader_paths[5], \
    shader_paths[6], shader_paths[7], shader_paths[8], shader_paths[9], shader_paths[10], SMOKE_SHADER_FORMAT

#define CHECK(condition, ...) \
    do { \
        if (!(condition)) { \
            fprintf(stderr, "occlusion probe smoke: " __VA_ARGS__); \
            fprintf(stderr, "\n"); \
            assert(condition); \
        } \
        checks += 1; \
    } while (0)

/* ------------------------------------------------------------------------------------------------- the scene */

/* The batches, in this order; the static ones' instances in the persistent buffer at the same index. */
enum {
    B_GROUND = 0, B_WALL, B_WALL2, B_A0, B_A1, B_V0, B_V1, B_E0, B_C, B_M, B_MOVER, B_COUNT
};
#define STATIC_COUNT B_MOVER

typedef struct Box {
    float minimum[3];
    float maximum[3];
} Box;

/* Each static thing's box (centre, size). */
static const float things[STATIC_COUNT][6] = {
    { 0.0f, -0.05f, -10.0f, 60.0f, 0.1f, 60.0f },  /* ground */
    { 0.0f, 2.0f, 0.0f, 6.0f, 4.0f, 0.5f },         /* wall: x -3..3, y 0..4 */
    { 5.8f, 1.5f, -1.0f, 4.0f, 3.0f, 0.5f },        /* the second wall: x 3.8..7.8, y 0..3 */
    { 0.0f, 1.5f, -4.0f, 0.5f, 0.5f, 0.5f },        /* A0 */
    { -1.5f, 1.0f, -6.0f, 0.5f, 0.5f, 0.5f },       /* A1 */
    { -6.0f, 3.5f, -3.0f, 0.5f, 0.5f, 0.5f },       /* V0 (above the mover's line) */
    { 0.0f, 7.0f, -6.0f, 0.5f, 0.5f, 0.5f },        /* V1 */
    { 3.6f, 1.5f, -4.0f, 0.5f, 0.5f, 0.5f },        /* E0 */
    { 7.7f, 1.0f, -5.0f, 0.5f, 0.5f, 0.5f },        /* C */
    { -7.0f, 1.2f, -2.0f, 0.5f, 0.5f, 0.5f },       /* M */
};
/* The mover covering M from the camera's line, and where it goes. */
static const float mover_covering[6] = { -4.67f, 1.63f, 2.0f, 2.4f, 2.4f, 2.4f };
static const float mover_away[6] = { 0.0f, 14.0f, 2.0f, 2.4f, 2.4f, 2.4f };

static Box box_of(const float thing[6]) {
    Box box;
    for (uint32_t axis = 0u; axis < 3u; ++axis) {
        box.minimum[axis] = thing[axis] - 0.5f * thing[3u + axis];
        box.maximum[axis] = thing[axis] + 0.5f * thing[3u + axis];
    }
    return box;
}

static void instance_of(const float thing[6], float out[FLOATS]) {
    memset(out, 0, FLOATS * sizeof(float));
    out[0] = thing[3];
    out[5] = thing[4];
    out[10] = thing[5];
    out[12] = thing[0];
    out[13] = thing[1];
    out[14] = thing[2];
    out[15] = 1.0f;
    out[16] = out[17] = out[18] = out[19] = 1.0f;
}

/* ------------------------------------------------------------------------------------------------- maths */

typedef struct Camera {
    float view_projection[16];
    float right[3];
    float up[3];
    float position[3];
} Camera;

static void multiply(const float a[16], const float b[16], float out[16]) {
    for (uint32_t column = 0u; column < 4u; ++column) {
        for (uint32_t row = 0u; row < 4u; ++row) {
            float sum = 0.0f;
            for (uint32_t k = 0u; k < 4u; ++k) {
                sum += a[k * 4u + row] * b[column * 4u + k];
            }
            out[column * 4u + row] = sum;
        }
    }
}

static void normalize3(float v[3]) {
    const float length = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    v[0] /= length;
    v[1] /= length;
    v[2] /= length;
}

static float dot3(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static Camera look_at(const float eye[3]) {
    const float centre[3] = { 0.0f, 1.5f, -4.0f };
    Camera camera;
    memset(&camera, 0, sizeof(camera));
    float forward[3] = { centre[0] - eye[0], centre[1] - eye[1], centre[2] - eye[2] };
    normalize3(forward);
    float side[3] = { forward[1] * 0.0f - forward[2] * 1.0f, forward[2] * 0.0f - forward[0] * 0.0f,
        forward[0] * 1.0f - forward[1] * 0.0f };
    normalize3(side);
    float up[3] = { side[1] * forward[2] - side[2] * forward[1], side[2] * forward[0] - side[0] * forward[2],
        side[0] * forward[1] - side[1] * forward[0] };
    const float view[16] = {
        side[0], up[0], -forward[0], 0.0f,
        side[1], up[1], -forward[1], 0.0f,
        side[2], up[2], -forward[2], 0.0f,
        -dot3(eye, side), -dot3(eye, up), dot3(eye, forward), 1.0f,
    };
    const float near_plane = 0.1f;
    const float far_plane = 80.0f;
    const float aspect = (float)WIDTH / (float)HEIGHT;
    const float h = 1.0f / tanf(0.45f);
    const float r = far_plane / (near_plane - far_plane);
    const float perspective[16] = {
        h / aspect, 0.0f, 0.0f, 0.0f,
        0.0f, h, 0.0f, 0.0f,
        0.0f, 0.0f, r, -1.0f,
        0.0f, 0.0f, r * near_plane, 0.0f,
    };
    multiply(perspective, view, camera.view_projection);
    memcpy(camera.right, side, sizeof(side));
    memcpy(camera.up, up, sizeof(up));
    memcpy(camera.position, eye, sizeof(camera.position));
    return camera;
}

/* Whether the segment from `from` to `to` passes through the box (slabs; a touch at its very end doesn't count). */
static bool segment_hits(const float from[3], const float to[3], const Box *box) {
    float t0 = 0.0f;
    float t1 = 0.999f;
    for (uint32_t axis = 0u; axis < 3u; ++axis) {
        const float d = to[axis] - from[axis];
        if (fabsf(d) < 1e-9f) {
            if (from[axis] < box->minimum[axis] || from[axis] > box->maximum[axis]) {
                return false;
            }
            continue;
        }
        float a = (box->minimum[axis] - from[axis]) / d;
        float b = (box->maximum[axis] - from[axis]) / d;
        if (a > b) {
            const float swap = a;
            a = b;
            b = swap;
        }
        t0 = fmaxf(t0, a);
        t1 = fminf(t1, b);
        if (t0 > t1) {
            return false;
        }
    }
    return true;
}

/* Whether any of 150 points on the box (5 x 5 a face) is in the camera's view and seen past every occluder. */
static bool cpu_seen(const Camera *camera, const Box *box, const Box *occluders, uint32_t occluder_count) {
    for (uint32_t face = 0u; face < 6u; ++face) {
        const uint32_t axis = face / 2u;
        for (uint32_t i = 0u; i < 5u; ++i) {
            for (uint32_t j = 0u; j < 5u; ++j) {
                float point[3];
                const uint32_t a = (axis + 1u) % 3u;
                const uint32_t b = (axis + 2u) % 3u;
                point[axis] = (face & 1u) != 0u ? box->maximum[axis] : box->minimum[axis];
                point[a] = box->minimum[a] + (box->maximum[a] - box->minimum[a]) * (float)i / 4.0f;
                point[b] = box->minimum[b] + (box->maximum[b] - box->minimum[b]) * (float)j / 4.0f;
                const float *m = camera->view_projection;
                float clip[4];
                for (uint32_t row = 0u; row < 4u; ++row) {
                    clip[row] = m[row] * point[0] + m[4u + row] * point[1] + m[8u + row] * point[2] + m[12u + row];
                }
                if (clip[3] <= 0.1f || fabsf(clip[0]) > clip[3] || fabsf(clip[1]) > clip[3]) {
                    continue;
                }
                bool hidden = false;
                for (uint32_t index = 0u; index < occluder_count && !hidden; ++index) {
                    hidden = segment_hits(camera->position, point, &occluders[index]);
                }
                if (!hidden) {
                    return true;
                }
            }
        }
    }
    return false;
}

/* ------------------------------------------------------------------------------------------------- the window */

typedef struct Smoke {
    BTBHGPUWindow *window;
    BTBHGPUTexture *frame;
    BTBHGPUCustomMesh *cube;
    BTBHGPUInstanceBuffer *buffer;
    BTBHGPUSceneGeometryBatch batches[B_COUNT];
    float mover[FLOATS];
    bool wall2;                  /* the second wall drawn */
    const float *mover_at;       /* its box (centre, size) */
    float eye[3];
    uint8_t visibility[B_COUNT];
    uint8_t culled[B_COUNT];
    BTBHGPUOcclusionProbeBox boxes[B_COUNT];
    BTBHGPUOcclusionProbeReport report;
} Smoke;

static BTBHGPUCustomMesh *cube_mesh(BTBHGPUWindow *window) {
    /* 6 faces of 4 vertices, the unit cube round the origin (drawn without culling: either winding). */
    float vertices[24 * FLOATS];
    uint32_t indices[36];
    memset(vertices, 0, sizeof(vertices));
    for (uint32_t face = 0u; face < 6u; ++face) {
        const uint32_t axis = face / 2u;
        const float sign = (face & 1u) != 0u ? 1.0f : -1.0f;
        const uint32_t a = (axis + 1u) % 3u;
        const uint32_t b = (axis + 2u) % 3u;
        for (uint32_t corner = 0u; corner < 4u; ++corner) {
            float *vertex = &vertices[(face * 4u + corner) * FLOATS];
            vertex[axis] = 0.5f * sign;
            vertex[a] = (corner & 1u) != 0u ? 0.5f : -0.5f;
            vertex[b] = (corner & 2u) != 0u ? 0.5f : -0.5f;
            vertex[3u + axis] = sign;
            vertex[6] = (corner & 1u) != 0u ? 1.0f : 0.0f;
            vertex[7] = (corner & 2u) != 0u ? 1.0f : 0.0f;
            vertex[8u + a] = 1.0f;
            vertex[11] = 1.0f;
            vertex[12] = vertex[13] = vertex[14] = vertex[15] = 1.0f;
            vertex[20] = 1.0f;
        }
        const uint32_t base = face * 4u;
        const uint32_t quad[6] = { base, base + 1u, base + 3u, base, base + 3u, base + 2u };
        memcpy(&indices[face * 6u], quad, sizeof(quad));
    }
    BTBHGPUCustomMeshReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUCustomMesh *mesh = btbh_gpu_window_custom_mesh_create(window, vertices, (uint32_t)sizeof(vertices), 24u,
        indices, 36u, &report);
    CHECK(mesh != NULL, "cube: %s", report.message);
    return mesh;
}

static BTBHGPUSceneGeometryBatch batch_for(const Smoke *smoke, uint32_t index) {
    BTBHGPUSceneGeometryBatch batch;
    memset(&batch, 0, sizeof(batch));
    batch.kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
    batch.custom_mesh = smoke->cube;
    batch.material_slot = -1;
    batch.instance_count = 1u;
    batch.albedo_alpha = 255u;
    batch.uv_scale_x = 1.0f;
    batch.uv_scale_y = 1.0f;
    batch.normal_scale = 1.0f;
    batch.roughness = 0.6f;
    batch.occlusion = 1.0f;
    batch.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS;
    batch.cull_mode = BTBH_GPU_SCENE_CULL_NONE;
    batch.stencil_pass = BTBH_GPU_SCENE_STENCIL_REPLACE;
    batch.unlit_enabled = 1u;
    /* A colour each, so a missing draw shows. */
    batch.albedo_red = (uint8_t)(40u + 19u * index);
    batch.albedo_green = (uint8_t)(200u - 15u * index);
    batch.albedo_blue = (uint8_t)(90u + 13u * (index % 5u));
    if (index < STATIC_COUNT) {
        batch.instance_buffer = smoke->buffer;
        batch.first_instance = index;
    }
    return batch;
}

static void open_smoke(Smoke *smoke, BTBHGPUDevice *device) {
    memset(smoke, 0, sizeof(*smoke));
    const BTBHGPUWindowDescriptor descriptor = {
        .title = "BTBH occlusion probe smoke",
        .width = (int)WIDTH,
        .height = (int)HEIGHT,
        .hidden = 1,
        .high_pixel_density = 0,
    };
    BTBHGPUWindowReport window_report;
    memset(&window_report, 0, sizeof(window_report));
    smoke->window = btbh_gpu_window_create(&descriptor, &window_report);
    assert(smoke->window != NULL);
    assert(btbh_gpu_window_claim(device, smoke->window, &window_report) == BTBH_GPU_OK);
    BTBHGPUTextureReport texture_report;
    memset(&texture_report, 0, sizeof(texture_report));
    smoke->frame = btbh_gpu_window_render_target_create(smoke->window, WIDTH, HEIGHT, BTBH_GPU_TEXTURE_FILTER_LINEAR,
        &texture_report);
    assert(smoke->frame != NULL);
    smoke->cube = cube_mesh(smoke->window);
    BTBHGPUInstanceBufferReport buffer_report;
    memset(&buffer_report, 0, sizeof(buffer_report));
    smoke->buffer = btbh_gpu_window_instance_buffer_create(smoke->window, STATIC_COUNT,
        FLOATS * (uint32_t)sizeof(float), &buffer_report);
    assert(smoke->buffer != NULL);
    float instances[STATIC_COUNT][FLOATS];
    for (uint32_t index = 0u; index < STATIC_COUNT; ++index) {
        instance_of(things[index], instances[index]);
    }
    assert(btbh_gpu_instance_buffer_upload(smoke->buffer, 0u, instances, (uint32_t)sizeof(instances),
        &buffer_report) == BTBH_GPU_OK);
    for (uint32_t index = 0u; index < B_COUNT; ++index) {
        smoke->batches[index] = batch_for(smoke, index);
    }
    smoke->wall2 = true;
    smoke->mover_at = mover_covering;
    smoke->eye[0] = 0.0f;
    smoke->eye[1] = 2.5f;
    smoke->eye[2] = 10.0f;
}

static void close_smoke(Smoke *smoke) {
    btbh_gpu_instance_buffer_destroy(smoke->buffer);
    btbh_gpu_custom_mesh_destroy(smoke->cube);
    btbh_gpu_texture_destroy(smoke->frame);
    btbh_gpu_window_destroy(smoke->window);
    memset(smoke, 0, sizeof(*smoke));
}

static void configure(Smoke *smoke, uint32_t flags) {
    BTBHGPUOcclusionProbeSettings settings;
    memset(&settings, 0, sizeof(settings));
    settings.flags = flags;
    CHECK(btbh_gpu_window_occlusion_probe_configure_test(smoke->window, &settings) == BTBH_GPU_OK, "configure");
}

/* The frame's visibility (the second wall's byte as it stands) and boxes: the cubes are candidates. */
static void frame_inputs(Smoke *smoke) {
    for (uint32_t index = 0u; index < B_COUNT; ++index) {
        smoke->visibility[index] = 1u;
        BTBHGPUOcclusionProbeBox *box = &smoke->boxes[index];
        if (index >= B_A0 && index <= B_M) {
            const Box b = box_of(things[index]);
            memcpy(box->minimum, b.minimum, sizeof(b.minimum));
            memcpy(box->maximum, b.maximum, sizeof(b.maximum));
        } else {
            box->minimum[0] = box->minimum[1] = box->minimum[2] = 1.0f;
            box->maximum[0] = box->maximum[1] = box->maximum[2] = 0.0f;
        }
    }
    smoke->visibility[B_WALL2] = smoke->wall2 ? 1u : 0u;
}

/* The probe call for the next frame. */
static BTBHGPUResult probe(Smoke *smoke, uint32_t flags, const BTBHGPUOcclusionProbeBox *changed,
    uint32_t changed_count) {
    BTBHGPUOcclusionProbeFrame frame;
    memset(&frame, 0, sizeof(frame));
    frame.boxes = smoke->boxes;
    frame.box_count = B_COUNT;
    frame.flags = flags;
    memcpy(frame.eye, smoke->eye, sizeof(frame.eye));
    frame.visibility = smoke->visibility;
    frame.culled = smoke->culled;
    frame.changed = changed;
    frame.changed_count = changed_count;
    return btbh_gpu_window_occlusion_probe_test(smoke->window, &frame, &smoke->report);
}

typedef enum Finish {
    FINISH_COPY = 0,     /* btbh_gpu_window_copy_pending_scene_texture (the scene copy's submit) */
    FINISH_CANVAS = 1    /* btbh_gpu_window_canvas_present (the canvas's submit) */
} Finish;

/* Presents the frame with the visibility as it stands, and finishes it. */
static void present(Smoke *smoke, Finish finish, uint8_t temporal_reset) {
    const Camera camera = look_at(smoke->eye);
    BTBHGPUSceneLighting lighting;
    memset(&lighting, 0, sizeof(lighting));
    lighting.ambient_red = lighting.ambient_green = lighting.ambient_blue = 1.0f;
    lighting.ambient_energy = 0.5f;
    lighting.spot_range = 8.0f;
    lighting.spot_falloff = 1.0f;
    lighting.spot_inner_cutoff = 1.0f;
    BTBHGPUScenePost post;
    memset(&post, 0, sizeof(post));
    post.tonemap_white = 1.0f;
    post.exposure = 1.0f;
    post.contrast = 1.0f;
    post.saturation = 1.0f;
    post.blur_curve = 1.0f;
    post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_REINHARD;
    post.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
    post.temporal_reset = temporal_reset;
    instance_of(smoke->mover_at, smoke->mover);
    smoke->batches[B_MOVER].first_instance = 0u;
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_present_instances_with_visibility(smoke->window, SHADERS,
        WIDTH, HEIGHT, camera.view_projection, camera.right, camera.up, camera.position, &lighting, &post,
        smoke->mover, 1u, 1u, smoke->batches, smoke->visibility, NULL, B_COUNT, 30u, 40u, 60u, 255u, &report);
    CHECK(result == BTBH_GPU_OK, "present: %s", report.message);
    if (finish == FINISH_COPY) {
        BTBHGPUTextureReport copied;
        memset(&copied, 0, sizeof(copied));
        CHECK(btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->frame, &copied) == BTBH_GPU_OK,
            "copy: %s", copied.message);
    } else {
        const char *paths[3] = { shader_paths[11], shader_paths[12], shader_paths[13] };
        BTBHGPUCanvasPass pass;
        memset(&pass, 0, sizeof(pass));
        BTBHGPUCanvasReport canvas;
        memset(&canvas, 0, sizeof(canvas));
        CHECK(btbh_gpu_window_canvas_present(smoke->window, paths[0], paths[1], paths[2], SMOKE_SHADER_FORMAT, NULL,
            0u, NULL, 0u, &pass, 1u, &canvas) == BTBH_GPU_OK, "canvas: %s", canvas.message);
    }
}

static void settle(Smoke *smoke) {
    (void)SDL_WaitForGPUIdle(smoke->window->device->gpu);
}

/* Whether batch `index` is seen from the eye as the scene stands. */
static bool seen(const Smoke *smoke, uint32_t index) {
    const Camera camera = look_at(smoke->eye);
    Box occluders[3];
    uint32_t count = 0u;
    occluders[count++] = box_of(things[B_WALL]);
    if (smoke->wall2) {
        occluders[count++] = box_of(things[B_WALL2]);
    }
    occluders[count++] = box_of(smoke->mover_at);
    const Box box = box_of(things[index]);
    return cpu_seen(&camera, &box, occluders, count);
}

/* Every culled candidate is hidden from this frame's camera; returns how many were culled while seen (for the phases
   that show the risk), asserting none when `strict`. */
static uint32_t false_culls(const Smoke *smoke, bool strict, const char *what) {
    uint32_t count = 0u;
    for (uint32_t index = B_A0; index <= B_M; ++index) {
        if (smoke->culled[index] != 0u && seen(smoke, index)) {
            count += 1u;
            if (strict) {
                fprintf(stderr, "occlusion probe smoke: %s: batch %u culled while seen (frame %llu, %u late, "
                    "eye x %.2f)", what, index, (unsigned long long)smoke->report.frame, smoke->report.frames_late,
                    (double)smoke->eye[0]);
                fputc('\n', stderr);
                assert(!"a false cull");
            }
        }
    }
    return count;
}

/* The frame's bytes (RGBA). */
static uint8_t *read_frame(Smoke *smoke) {
    BTBHGPUTexture *texture = smoke->frame;
    SDL_GPUDevice *device = smoke->window->device->gpu;
    const uint32_t size = texture->width * texture->height * 4u;
    SDL_GPUTransferBufferCreateInfo info;
    SDL_zero(info);
    info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    info.size = size;
    SDL_GPUTransferBuffer *transfer = SDL_CreateGPUTransferBuffer(device, &info);
    assert(transfer != NULL);
    SDL_GPUCommandBuffer *command = SDL_AcquireGPUCommandBuffer(device);
    assert(command != NULL);
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(command);
    SDL_GPUTextureRegion region;
    SDL_zero(region);
    region.texture = texture->texture;
    region.w = texture->width;
    region.h = texture->height;
    region.d = 1u;
    SDL_GPUTextureTransferInfo destination;
    SDL_zero(destination);
    destination.transfer_buffer = transfer;
    SDL_DownloadFromGPUTexture(copy, &region, &destination);
    SDL_EndGPUCopyPass(copy);
    SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command);
    assert(fence != NULL);
    assert(SDL_WaitForGPUFences(device, true, &fence, 1u));
    SDL_ReleaseGPUFence(device, fence);
    uint8_t *pixels = malloc(size);
    assert(pixels != NULL);
    const void *mapped = SDL_MapGPUTransferBuffer(device, transfer, false);
    assert(mapped != NULL);
    memcpy(pixels, mapped, size);
    SDL_UnmapGPUTransferBuffer(device, transfer);
    SDL_ReleaseGPUTransferBuffer(device, transfer);
    if (texture->format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM ||
        texture->format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB) {
        for (uint32_t index = 0u; index < size; index += 4u) {
            const uint8_t blue = pixels[index];
            pixels[index] = pixels[index + 2u];
            pixels[index + 2u] = blue;
        }
    }
    return pixels;
}

static bool cost_log_on(void) {
    const char *value = SDL_getenv("BTBH_GPU_COST_LOG");
    return value != NULL && value[0] == '1';
}

/* ------------------------------------------------------------------------------------------------- the checks */

/* The pan: no waits, the read-back's own lag. */
static void check_pan(Smoke *smoke) {
    configure(smoke, BTBH_GPU_OCCLUSION_PROBE_ENABLED);
    uint32_t tested_frames = 0u;
    uint32_t a_culled = 0u;
    uint32_t prompt = 0u;
    for (uint32_t frame = 0u; frame < 40u; ++frame) {
        smoke->eye[0] = -1.0f + 2.0f * (float)frame / 39.0f;
        frame_inputs(smoke);
        CHECK(probe(smoke, 0u, NULL, 0u) == BTBH_GPU_OK, "pan probe");
        const BTBHGPUOcclusionProbeReport *report = &smoke->report;
        CHECK(report->frame == (uint64_t)frame + 1u, "frame %llu, not %u", (unsigned long long)report->frame,
            frame + 1u);
        CHECK(report->candidate_count == 7u, "candidates %u", report->candidate_count);
        if (frame == 0u) {
            CHECK(report->cut_reason == BTBH_GPU_OCCLUSION_PROBE_CUT_NO_READBACK && report->frames_late == UINT32_MAX,
                "the first call has no read-back (cut %u)", report->cut_reason);
        }
        if (report->readback_frame != 0u) {
            CHECK(report->frames_late >= 1u, "frames_late %u", report->frames_late);
            prompt += report->frames_late <= 4u ? 1u : 0u;
            CHECK(report->readback_width == (WIDTH + 7u) / 8u && report->readback_height == (HEIGHT + 7u) / 8u,
                "read-back %u x %u", report->readback_width, report->readback_height);
        }
        if (SDL_getenv("BTBH_OCCLUSION_SMOKE_VERBOSE") != NULL) {
            printf("pan %2u: cut %u late %u shift %.3f margin %.1f tested %u culled A0 %u A1 %u E0 %u C %u holes %u\n",
                frame, report->cut_reason, report->frames_late, (double)report->eye_shift, (double)report->margin_texels,
                report->tested_count, smoke->culled[B_A0], smoke->culled[B_A1], smoke->culled[B_E0], smoke->culled[B_C],
                report->hole_count);
        }
        if (report->cut_reason == BTBH_GPU_OCCLUSION_PROBE_CUT_NONE) {
            tested_frames += 1u;
            a_culled += smoke->culled[B_A0] + smoke->culled[B_A1];
            CHECK(smoke->culled[B_V0] == 0u && smoke->culled[B_V1] == 0u, "a seen cube culled");
            CHECK(smoke->culled[B_M] == 0u, "M culled behind the mover (its hole)");
            CHECK(report->hole_count >= 1u, "the mover's hole (%u holes)", report->hole_count);
        }
        (void)false_culls(smoke, true, "pan");
        for (uint32_t index = 0u; index < B_COUNT; ++index) {
            CHECK(smoke->visibility[index] == (smoke->culled[index] != 0u ? 0u : 1u), "visibility byte %u", index);
        }
        present(smoke, FINISH_COPY, 0u);
    }
    printf("pan: %u of 40 frames tested, A0 + A1 culled %u times\n", tested_frames, a_culled);
    CHECK(tested_frames >= 30u, "only %u frames tested", tested_frames);
    CHECK(prompt >= 30u, "only %u read-backs 4 frames old or less", prompt);
    CHECK(a_culled >= tested_frames * 2u * 8u / 10u, "A0 and A1 culled %u times in %u frames", a_culled,
        tested_frames);
}

/* At rest: the frame with the culled draws dropped against the frame with everything drawn. */
static void check_rest_identity(Smoke *smoke) {
    configure(smoke, BTBH_GPU_OCCLUSION_PROBE_ENABLED);
    smoke->eye[0] = 0.3f;
    for (uint32_t frame = 0u; frame < 3u; ++frame) {
        frame_inputs(smoke);
        CHECK(probe(smoke, 0u, NULL, 0u) == BTBH_GPU_OK, "rest probe");
        present(smoke, FINISH_COPY, 0u);
        settle(smoke);
    }
    frame_inputs(smoke);
    CHECK(probe(smoke, 0u, NULL, 0u) == BTBH_GPU_OK, "rest probe");
    CHECK(smoke->report.cut_reason == BTBH_GPU_OCCLUSION_PROBE_CUT_NONE && smoke->report.frames_late == 1u,
        "at rest after a wait: cut %u, %u late", smoke->report.cut_reason, smoke->report.frames_late);
    CHECK(smoke->culled[B_A0] == 1u && smoke->culled[B_A1] == 1u && smoke->culled[B_C] == 1u,
        "at rest A0, A1 and C culled (%u %u %u)", smoke->culled[B_A0], smoke->culled[B_A1], smoke->culled[B_C]);
    present(smoke, FINISH_COPY, 0u);
    uint8_t *culled = read_frame(smoke);
    frame_inputs(smoke);
    present(smoke, FINISH_COPY, 0u);
    uint8_t *full = read_frame(smoke);
    uint32_t differing = 0u;
    for (uint32_t index = 0u; index < WIDTH * HEIGHT * 4u; ++index) {
        differing += culled[index] != full[index] ? 1u : 0u;
    }
    CHECK(differing == 0u, "the frame with the culled draws dropped differs in %u bytes", differing);
    free(culled);
    free(full);
}

/* Movers: without holes, M is culled behind the mover and, the frame it leaves, while seen; with holes never. */
static void check_movers(Smoke *smoke) {
    for (uint32_t holes = 0u; holes < 2u; ++holes) {
        configure(smoke, BTBH_GPU_OCCLUSION_PROBE_ENABLED | (holes != 0u ? 0u : BTBH_GPU_OCCLUSION_PROBE_NO_AUTO_HOLES));
        smoke->eye[0] = 0.0f;
        smoke->mover_at = mover_covering;
        uint32_t behind = 0u;
        for (uint32_t frame = 0u; frame < 4u; ++frame) {
            frame_inputs(smoke);
            CHECK(probe(smoke, 0u, NULL, 0u) == BTBH_GPU_OK, "movers probe");
            behind += smoke->culled[B_M];
            (void)false_culls(smoke, true, "behind the mover");
            present(smoke, FINISH_COPY, 0u);
            settle(smoke);
        }
        /* The mover leaves: this frame's test still reads a read-back with it in place. */
        smoke->mover_at = mover_away;
        frame_inputs(smoke);
        CHECK(probe(smoke, 0u, NULL, 0u) == BTBH_GPU_OK, "movers probe");
        CHECK(seen(smoke, B_M), "M is seen once the mover left");
        const uint32_t late = false_culls(smoke, holes != 0u, "the mover left");
        if (holes == 0u) {
            CHECK(behind >= 2u, "without holes M culled behind the mover only %u times", behind);
            CHECK(late == 1u && smoke->culled[B_M] == 1u, "without holes M culled the frame the mover left (%u)", late);
        } else {
            CHECK(behind == 0u, "with holes M culled %u times behind the mover", behind);
        }
        present(smoke, FINISH_COPY, 0u);
        settle(smoke);
        frame_inputs(smoke);
        CHECK(probe(smoke, 0u, NULL, 0u) == BTBH_GPU_OK, "movers probe");
        CHECK(smoke->culled[B_M] == 0u, "M drawn once a read-back without the mover arrived");
        present(smoke, FINISH_COPY, 0u);
        settle(smoke);
        smoke->mover_at = mover_covering;
    }
}

/* Changed: the second wall removed, with and without its box as changed. */
static void check_changed(Smoke *smoke) {
    configure(smoke, BTBH_GPU_OCCLUSION_PROBE_ENABLED);
    smoke->eye[0] = 0.0f;
    for (uint32_t given = 0u; given < 2u; ++given) {
        smoke->wall2 = true;
        for (uint32_t frame = 0u; frame < 3u; ++frame) {
            frame_inputs(smoke);
            CHECK(probe(smoke, 0u, NULL, 0u) == BTBH_GPU_OK, "changed probe");
            present(smoke, FINISH_COPY, 0u);
            settle(smoke);
        }
        CHECK(smoke->culled[B_C] == 1u, "C culled behind the second wall");
        smoke->wall2 = false;
        frame_inputs(smoke);
        BTBHGPUOcclusionProbeBox gone;
        const Box wall2 = box_of(things[B_WALL2]);
        memcpy(gone.minimum, wall2.minimum, sizeof(gone.minimum));
        memcpy(gone.maximum, wall2.maximum, sizeof(gone.maximum));
        CHECK(probe(smoke, 0u, given != 0u ? &gone : NULL, given) == BTBH_GPU_OK, "changed probe");
        CHECK(seen(smoke, B_C), "C is seen once the second wall is gone");
        if (given != 0u) {
            CHECK(smoke->culled[B_C] == 0u && smoke->report.hole_count >= 1u, "C drawn the frame the wall went");
        } else {
            CHECK(smoke->culled[B_C] == 1u, "without changed, C culled the frame the wall went (the risk)");
        }
        present(smoke, FINISH_COPY, 0u);
        settle(smoke);
        frame_inputs(smoke);
        CHECK(probe(smoke, 0u, NULL, 0u) == BTBH_GPU_OK, "changed probe");
        CHECK(smoke->culled[B_C] == 0u, "C drawn once a read-back without the wall arrived");
        (void)false_culls(smoke, true, "after the wall");
        present(smoke, FINISH_COPY, 0u);
        settle(smoke);
    }
    smoke->wall2 = true;
}

/* Resets, cuts, DRY_RUN, QUERY_ONLY and the refusals. */
static void check_cuts(Smoke *smoke) {
    configure(smoke, BTBH_GPU_OCCLUSION_PROBE_ENABLED);
    smoke->eye[0] = 0.0f;
    for (uint32_t frame = 0u; frame < 2u; ++frame) {
        frame_inputs(smoke);
        CHECK(probe(smoke, 0u, NULL, 0u) == BTBH_GPU_OK, "cuts probe");
        present(smoke, FINISH_COPY, 0u);
        settle(smoke);
    }
    /* A reset frame: nothing culled until its own read-back. */
    frame_inputs(smoke);
    CHECK(probe(smoke, BTBH_GPU_OCCLUSION_PROBE_FRAME_RESET, NULL, 0u) == BTBH_GPU_OK, "reset probe");
    CHECK(smoke->report.cut_reason == BTBH_GPU_OCCLUSION_PROBE_CUT_RESET && smoke->report.culled_count == 0u,
        "a reset frame culls nothing (cut %u)", smoke->report.cut_reason);
    present(smoke, FINISH_COPY, 0u);
    settle(smoke);
    frame_inputs(smoke);
    CHECK(probe(smoke, 0u, NULL, 0u) == BTBH_GPU_OK, "after reset");
    CHECK(smoke->report.cut_reason == BTBH_GPU_OCCLUSION_PROBE_CUT_NONE && smoke->culled[B_A0] == 1u,
        "the reset frame's read-back culls (cut %u)", smoke->report.cut_reason);
    /* The post's temporal_reset does the same for the frames after it. */
    present(smoke, FINISH_COPY, 1u);
    frame_inputs(smoke);
    CHECK(probe(smoke, 0u, NULL, 0u) == BTBH_GPU_OK, "after temporal_reset");
    CHECK(smoke->report.cut_reason == BTBH_GPU_OCCLUSION_PROBE_CUT_RESET ||
        smoke->report.readback_frame >= smoke->report.frame - 1u, "temporal_reset: cut %u, read-back %llu of %llu",
        smoke->report.cut_reason, (unsigned long long)smoke->report.readback_frame,
        (unsigned long long)smoke->report.frame);
    present(smoke, FINISH_COPY, 0u);
    settle(smoke);
    /* The eye moved past cut_distance (4). */
    smoke->eye[0] = 4.5f;
    frame_inputs(smoke);
    CHECK(probe(smoke, 0u, NULL, 0u) == BTBH_GPU_OK, "eye moved");
    CHECK(smoke->report.cut_reason == BTBH_GPU_OCCLUSION_PROBE_CUT_EYE_MOVED && smoke->report.culled_count == 0u,
        "eye moved: cut %u", smoke->report.cut_reason);
    present(smoke, FINISH_COPY, 0u);
    settle(smoke);
    smoke->eye[0] = 0.0f;
    present(smoke, FINISH_COPY, 0u);
    settle(smoke);
    /* QUERY_ONLY: the same answer, nothing kept, no byte written. */
    frame_inputs(smoke);
    CHECK(probe(smoke, BTBH_GPU_OCCLUSION_PROBE_FRAME_QUERY_ONLY, NULL, 0u) == BTBH_GPU_OK, "query");
    const uint64_t queried_frame = smoke->report.frame;
    CHECK(smoke->culled[B_A0] == 1u && smoke->visibility[B_A0] == 1u, "QUERY_ONLY culls and writes no byte");
    CHECK(probe(smoke, 0u, NULL, 0u) == BTBH_GPU_OK, "after the query");
    CHECK(smoke->report.frame == queried_frame && smoke->visibility[B_A0] == 0u, "the frame's own call");
    present(smoke, FINISH_COPY, 0u);
    settle(smoke);
    /* DRY_RUN: counted, no byte written. */
    configure(smoke, BTBH_GPU_OCCLUSION_PROBE_ENABLED | BTBH_GPU_OCCLUSION_PROBE_DRY_RUN);
    frame_inputs(smoke);
    CHECK(probe(smoke, 0u, NULL, 0u) == BTBH_GPU_OK, "dry run");
    CHECK(smoke->report.culled_count >= 2u && smoke->culled[B_A0] == 1u && smoke->visibility[B_A0] == 1u,
        "DRY_RUN counts (%u) and writes no byte", smoke->report.culled_count);
    present(smoke, FINISH_COPY, 0u);
    settle(smoke);
    /* Refusals. */
    BTBHGPUOcclusionProbeSettings settings;
    memset(&settings, 0, sizeof(settings));
    settings.flags = BTBH_GPU_OCCLUSION_PROBE_ENABLED;
    settings.texel_pixels = 6u;
    CHECK(btbh_gpu_window_occlusion_probe_configure_test(smoke->window, &settings) == BTBH_GPU_INVALID_ARGUMENT,
        "texel_pixels 6 refused");
    settings.texel_pixels = 0u;
    settings.flags = 1u << 7;
    CHECK(btbh_gpu_window_occlusion_probe_configure_test(smoke->window, &settings) == BTBH_GPU_INVALID_ARGUMENT,
        "an unknown flag refused");
    BTBHGPUOcclusionProbeFrame frame;
    memset(&frame, 0, sizeof(frame));
    frame.box_count = 3u;
    CHECK(btbh_gpu_window_occlusion_probe_test(smoke->window, &frame, &smoke->report) == BTBH_GPU_INVALID_ARGUMENT,
        "boxes NULL with a count refused");
    frame.box_count = 0u;
    frame.flags = 1u << 5;
    CHECK(btbh_gpu_window_occlusion_probe_test(smoke->window, &frame, &smoke->report) == BTBH_GPU_INVALID_ARGUMENT,
        "an unknown frame flag refused");
}

/* BTBH_DEBUG_OCCLUSION=1: a lying box culls V0, whose byte stays 1, and the next frame draws it magenta. */
static uint32_t magenta_pixels(const uint8_t *pixels) {
    uint32_t count = 0u;
    for (uint32_t index = 0u; index < WIDTH * HEIGHT; ++index) {
        const uint8_t *p = &pixels[index * 4u];
        count += p[0] > 90u && p[2] > 90u && p[1] * 2u + 40u < p[0] && p[1] * 2u + 40u < p[2] ? 1u : 0u;
    }
    return count;
}

static void check_debug_view(Smoke *smoke) {
    configure(smoke, BTBH_GPU_OCCLUSION_PROBE_ENABLED);
    smoke->eye[0] = 0.0f;
    for (uint32_t frame = 0u; frame < 2u; ++frame) {
        frame_inputs(smoke);
        CHECK(probe(smoke, 0u, NULL, 0u) == BTBH_GPU_OK, "debug probe");
        present(smoke, FINISH_COPY, 0u);
        settle(smoke);
    }
    CHECK(SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_DEBUG_OCCLUSION", "1", true), "setenv");
    frame_inputs(smoke);
    /* V0's box given as A0's: the test culls it while it is seen. */
    smoke->boxes[B_V0] = smoke->boxes[B_A0];
    CHECK(probe(smoke, 0u, NULL, 0u) == BTBH_GPU_OK, "debug probe");
    CHECK(smoke->culled[B_V0] == 1u && smoke->culled[B_A0] == 1u, "the lying box culled");
    CHECK(smoke->visibility[B_V0] == 1u && smoke->visibility[B_A0] == 1u, "the debug view writes no byte");
    present(smoke, FINISH_COPY, 0u);
    uint8_t *pixels = read_frame(smoke);
    const uint32_t magenta = magenta_pixels(pixels);
    free(pixels);
    CHECK(magenta >= 4u, "V0 drawn magenta (%u pixels)", magenta);
    (void)SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_DEBUG_OCCLUSION");
    frame_inputs(smoke);
    CHECK(probe(smoke, 0u, NULL, 0u) == BTBH_GPU_OK, "debug probe");
    present(smoke, FINISH_COPY, 0u);
    pixels = read_frame(smoke);
    CHECK(magenta_pixels(pixels) == 0u, "no magenta without the debug view");
    free(pixels);
}

/* Frames the canvas finishes: plainly, then with frame telemetry; under the cost log each is waited for. */
static void check_canvas(Smoke *smoke) {
    configure(smoke, BTBH_GPU_OCCLUSION_PROBE_ENABLED);
    smoke->eye[0] = 0.0f;
    const bool cost_log = cost_log_on();
    char path[1200];
    int saved = -1;
    if (cost_log) {
        const char *directory = SDL_GetBasePath();
        (void)snprintf(path, sizeof(path), "%sbtbh_occlusion_probe_smoke_cost_log.txt",
            directory != NULL ? directory : "");
        (void)fflush(stdout);
        saved = smoke_dup(smoke_fileno(stdout));
        assert(saved >= 0);
        FILE *file = freopen(path, "w", stdout);
        assert(file != NULL);
    }
    uint32_t used = 0u;
    uint32_t prompt = 0u;
    for (uint32_t telemetry = 0u; telemetry < 2u; ++telemetry) {
        btbh_gpu_window_set_frame_telemetry_enabled(smoke->window, (uint8_t)telemetry);
        for (uint32_t frame = 0u; frame < 12u; ++frame) {
            smoke->eye[0] = 0.02f * (float)frame;
            frame_inputs(smoke);
            CHECK(probe(smoke, 0u, NULL, 0u) == BTBH_GPU_OK, "canvas probe");
            if (SDL_getenv("BTBH_OCCLUSION_SMOKE_VERBOSE") != NULL) {
                printf("canvas %u/%2u: frame %llu read-back %llu late %u cut %u in flight %u skipped %u\n", telemetry,
                    frame, (unsigned long long)smoke->report.frame, (unsigned long long)smoke->report.readback_frame,
                    smoke->report.frames_late, smoke->report.cut_reason, smoke->report.in_flight,
                    smoke->report.skipped_frames);
            }
            if (frame >= 2u && smoke->report.readback_frame != 0u) {
                used += 1u;
                if (cost_log) {
                    CHECK(smoke->report.frames_late == 1u, "under the cost log a read-back is 1 frame old, not %u",
                        smoke->report.frames_late);
                } else {
                    CHECK(smoke->report.frames_late >= 1u, "canvas: %u late", smoke->report.frames_late);
                    prompt += smoke->report.frames_late <= 4u ? 1u : 0u;
                }
            }
            (void)false_culls(smoke, true, "canvas");
            present(smoke, FINISH_CANVAS, 0u);
        }
        CHECK(used >= 8u * (telemetry + 1u), "canvas frames used %u read-backs (telemetry %u)", used, telemetry);
    }
    btbh_gpu_window_set_frame_telemetry_enabled(smoke->window, 0u);
    CHECK(cost_log || prompt * 10u >= used * 7u, "canvas: %u of %u read-backs 4 frames old or less", prompt, used);
    if (cost_log) {
        (void)fflush(stdout);
        assert(smoke_dup2(saved, smoke_fileno(stdout)) != -1);
        (void)smoke_close(saved);
        FILE *log = fopen(path, "r");
        assert(log != NULL);
        char line[4096];
        uint32_t with = 0u;
        while (fgets(line, (int)sizeof(line), log) != NULL) {
            const char *field = strstr(line, " occlusion_ms=");
            if (strncmp(line, "BTBH_GPU_COST gpu_ms", 20) == 0 && field != NULL) {
                with += 1u;
                CHECK(strtod(field + 14, NULL) >= 0.0, "occlusion_ms");
            }
        }
        fclose(log);
        (void)remove(path);
        printf("cost log: %u split frames with occlusion_ms\n", with);
        CHECK(with >= 2u, "only %u cost-log lines with occlusion_ms", with);
    }
}

/* Off: released, and the frames draw as before. */
static void check_off(Smoke *smoke) {
    configure(smoke, 0u);
    CHECK(smoke->window->occlusion_probe == NULL, "the probe released");
    BTBHGPUOcclusionProbeFrame frame;
    memset(&frame, 0, sizeof(frame));
    CHECK(btbh_gpu_window_occlusion_probe_test(smoke->window, &frame, &smoke->report) == BTBH_GPU_INVALID_ARGUMENT,
        "a test with the probe off refused");
    frame_inputs(smoke);
    present(smoke, FINISH_COPY, 0u);
}

int main(void) {
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    for (uint32_t index = 0u; index < 14u; ++index) {
        (void)snprintf(shader_paths[index], sizeof(shader_paths[index]), "%s/%s%s", BTBH_GPU_SMOKE_SHADER_DIR,
            shader_names[index], SMOKE_SHADER_EXTENSION);
        FILE *file = fopen(shader_paths[index], "rb");
        if (file == NULL) {
            fprintf(stderr, "skipped: no shader %s\n", shader_paths[index]);
            return SMOKE_SKIP;
        }
        fclose(file);
    }
    (void)SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    const BTBHGPUDeviceDescriptor device_descriptor = {
        .backend = SMOKE_BACKEND,
        .required_features = BTBH_GPU_REQUIRED_FEATURES,
        .debug_mode = 1u,
    };
    BTBHGPUDeviceReport device_report;
    memset(&device_report, 0, sizeof(device_report));
    BTBHGPUDevice *device = btbh_gpu_device_create(&device_descriptor, &device_report);
    if (device == NULL) {
        fprintf(stderr, "skipped: no device (%s)\n", device_report.message);
        return SMOKE_SKIP;
    }
    static Smoke smoke;
    open_smoke(&smoke, device);
    check_pan(&smoke);
    check_rest_identity(&smoke);
    check_movers(&smoke);
    check_changed(&smoke);
    check_cuts(&smoke);
    check_debug_view(&smoke);
    check_canvas(&smoke);
    check_off(&smoke);
    close_smoke(&smoke);
    btbh_gpu_device_destroy(device);
    printf("btbh_gpu_occlusion_probe_smoke: %d checks passed\n", checks);
    return 0;
}
