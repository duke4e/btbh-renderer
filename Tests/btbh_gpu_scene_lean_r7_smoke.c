/* DIAGNOSTIC (branch diag/lean-round7, RFC 0022's Round 7, not for release): production_model_lean_spot_r7.frag, Round
 * 6's step 5 with the palette replaced by the surface detail the renderer bakes at load (production_model.frag.hlsl's
 * BTBH_LEAN_R7_BAKED, production_detail_bake.frag), which BTBH_GPU_DIAG_MODEL_FS=lean_spot_r7 (trilinear) or
 * lean_spot_r7_aniso (4x anisotropic) swaps in for every _lean_spot pipeline. Four windows, each with the switch set
 * by SDL_SetEnvironmentVariable before it opens: unset (_lean_spot, and the full shaders after it), lean_spot_r6_5
 * (step 5, the baseline), lean_spot_r7 and lean_spot_r7_aniso. Every frame is a lean (f) frame with one target (the
 * sun's shadow off, the spot's own map on with its share, nothing in it), a 128 x 128 render into a target, read back.
 *
 * - The switch: each window draws its lit batches with its file alone (the lazy creation log), stdout has one "->"
 *   line naming it (none unset) and, for the two Round 7 values, one bake line (3 layers of 512 x 512 RGBA8, 10 mips,
 *   4,194,300 bytes); the unset and step 5 windows make nothing of the bake's (no texture, sampler, shader or pipeline
 *   in their logs, no bake line). A value that names no variant, a missing variant file and a missing bake shader say
 *   so and draw _lean_spot, a CRLF value draws its variant, a lean frame drawn with _lean says once that no Round 7
 *   variant replaces it; a prewarm bakes, and the frames after it don't again.
 * - Unchanged: wet, dry, rain and lamp scenes whose albedo has no baked pattern (the ground without grain, the
 *   facade's weather) and a plain cube: Round 7's frames are step 5's, to the byte (the wetness, rain and lamp terms
 *   are step 5's code).
 * - The bake matches, up close (orthographic, at one texel a pixel and at two pixels a texel, near the world's origin,
 *   where each layer's first tile is the full shader's lattice, and 200 units off, where the hashes repeat): each
 *   pattern (ground, grass, the facade, paving and glass at Be The Bullet Hell v2's parameters; the facade's weather)
 *   against the full shader without its bump; the largest and mean differences printed, near the origin bounded
 *   (CLOSE_LEVELS, CLOSE_MEAN_1X and _2X) and closer than step 5's palette.
 * - The means: Round 6's step-5 surfaces (each pattern seen across a large surface, x 0.2) and v2's paving and glass,
 *   each at 16 places: the mean colour in linear light of the full shader, step 5, Round 7 (within PALETTE_LEVELS) and
 *   Round 7 aniso.
 * - Shimmer: a large paved plaza and a large glass wall far off (v2's parameters), eight frames a sub-pixel jitter
 *   apart: the change from frame to frame, texel by texel and in 4 x 4 blocks, of the full shader, step 5, Round 7
 *   (less than the full shader's both ways) and Round 7 aniso, and of a plain plaza (its edges alone).
 * - The bump the bake leaves out: v2's paving with its bump (0.003) against without, in the full shader, dry and wet.
 * - Resources: Round 7's reflection is _lean_spot's with eight samplers.
 *
 * BTBH_LEAN_R7_SMOKE_DUMP=<dir> writes the pictures as PNGs. It needs a GPU and the production shaders; with no device
 * or no Round 7 file it is skipped (77). Metal's fast math may differ by a level across files (as the lean smoke
 * allows). */
#undef NDEBUG
#if defined(__linux__)
#define _POSIX_C_SOURCE 200809L
#endif

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_smoke_meshes.h"
#include "btbh_gpu_internal.h"

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_hints.h>

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#include <share.h>
#include <sys/stat.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

#define SMOKE_SKIP 77
#define PICTURE_SIZE 128u
#define PICTURE_BYTES ((size_t)PICTURE_SIZE * PICTURE_SIZE * 4u)
#define MAX_BATCHES 4u
/* Each mean surface is drawn at this many places, 200 units apart (Round 6 took 4; the baked stains repeat every 16 of
   their lattice cells, so the places past the first tile draw other stains than the full shader's, and their mean
   wants more places to settle). */
#define PALETTE_TILES 16u
/* The jittered frames of a shimmer scene. */
#define JITTERS 8u
/* The bake's array: 3 layers of 512 x 512 RGBA8 and their mips, in bytes. */
#define BAKED_BYTES 4194300u

#if defined(__APPLE__)
#define SMOKE_SHADER_EXTENSION ".metallib"
#define SMOKE_SHADER_FORMAT BTBH_GPU_SHADER_FORMAT_METALLIB
#define SMOKE_BACKEND BTBH_GPU_BACKEND_METAL
#else
#define SMOKE_SHADER_EXTENSION ".spv"
#define SMOKE_SHADER_FORMAT BTBH_GPU_SHADER_FORMAT_SPIRV
#define SMOKE_BACKEND BTBH_GPU_BACKEND_VULKAN
#endif

static const char *const shader_names[11] = {
    "production_model.vert",
    "production_animated_model.vert",
    "production_shadow_fast.vert",
    "production_shadow_fast.frag",
    "production_shadow.vert",
    "production_animated_shadow.vert",
    "production_shadow.frag",
    "production_model.frag",
    "production_model_unshadowed.frag",
    "production_post.vert",
    "production_post.frag",
};
static char shader_paths[11][1024];

static void set_shader_dir(const char *directory) {
    for (int index = 0; index < 11; ++index) {
        (void)snprintf(shader_paths[index], sizeof(shader_paths[index]), "%s/%s%s", directory, shader_names[index],
            SMOKE_SHADER_EXTENSION);
    }
}

/* The windows: _lean_spot (the switch unset), step 5, Round 7 trilinear and anisotropic. */
enum { V_LEAN = 0, V_STEP5 = 1, V_R7 = 2, V_R7_ANISO = 3, VARIANTS = 4 };
static const char *const variant_values[VARIANTS] = {NULL, "lean_spot_r6_5", "lean_spot_r7", "lean_spot_r7_aniso"};
static const char *const variant_files[VARIANTS] = {
    "production_model_lean_spot.frag",
    "production_model_lean_spot_r6_5.frag",
    "production_model_lean_spot_r7.frag",
    "production_model_lean_spot_r7.frag",
};
static const char *const variant_names[VARIANTS] = {"_lean_spot", "step 5", "r7", "r7 aniso"};

/* ------------------------------------------------------------------------------------ cameras and scenes */

static void multiply(const float a[16], const float b[16], float out[16]) {
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) {
                sum += a[k * 4 + row] * b[column * 4 + k];
            }
            out[column * 4 + row] = sum;
        }
    }
}

static void normalize3(float v[3]) {
    const float length = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    v[0] /= length;
    v[1] /= length;
    v[2] /= length;
}

static void cross3(const float a[3], const float b[3], float out[3]) {
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

static float dot3(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

typedef struct SmokeCamera {
    float view_projection[16];
    float right[3];
    float up[3];
    float position[3];
} SmokeCamera;

/* A camera at `eye` looking at `centre` with `world_up` up: a perspective one of `fov_y` radians (its image moved by
   `jitter` pixels, x and y), or `projection` when given. */
static SmokeCamera look_at_jittered(
    const float eye[3],
    const float centre[3],
    const float world_up[3],
    float fov_y,
    const float projection[16],
    const float jitter[2]
) {
    SmokeCamera camera;
    memset(&camera, 0, sizeof(camera));
    float forward[3] = {centre[0] - eye[0], centre[1] - eye[1], centre[2] - eye[2]};
    normalize3(forward);
    float side[3];
    cross3(forward, world_up, side);
    normalize3(side);
    float up[3];
    cross3(side, forward, up);
    const float view[16] = {
        side[0], up[0], -forward[0], 0.0f,
        side[1], up[1], -forward[1], 0.0f,
        side[2], up[2], -forward[2], 0.0f,
        -dot3(eye, side), -dot3(eye, up), dot3(eye, forward), 1.0f,
    };
    const float near_plane = 0.1f;
    const float far_plane = 80.0f;
    const float h = 1.0f / tanf(0.5f * fov_y);
    const float r = far_plane / (near_plane - far_plane);
    /* (A jitter moves clip x and y by its share of w: the view's z column, as w is -z.) */
    const float dx = jitter != NULL ? 2.0f * jitter[0] / (float)PICTURE_SIZE : 0.0f;
    const float dy = jitter != NULL ? 2.0f * jitter[1] / (float)PICTURE_SIZE : 0.0f;
    const float perspective[16] = {
        h, 0.0f, 0.0f, 0.0f,
        0.0f, h, 0.0f, 0.0f,
        -dx, -dy, r, -1.0f,
        0.0f, 0.0f, r * near_plane, 0.0f,
    };
    multiply(projection != NULL ? projection : perspective, view, camera.view_projection);
    memcpy(camera.right, side, sizeof(side));
    memcpy(camera.up, up, sizeof(up));
    memcpy(camera.position, eye, sizeof(camera.position));
    return camera;
}

static SmokeCamera look_at_up(const float eye[3], const float centre[3], const float world_up[3], float fov_y,
    const float projection[16]) {
    return look_at_jittered(eye, centre, world_up, fov_y, projection, NULL);
}

static SmokeCamera look_at(const float eye[3], const float centre[3], float fov_y) {
    const float world_up[3] = {0.0f, 1.0f, 0.0f};
    return look_at_up(eye, centre, world_up, fov_y, NULL);
}

/* An orthographic box `half` wide each way round its eye's axis, 1 to 30 units deep. */
static void orthographic(float half, float out[16]) {
    const float rcp = 1.0f / half;
    const float range = 1.0f / (1.0f - 30.0f);
    const float matrix[16] = {
        rcp, 0.0f, 0.0f, 0.0f,
        0.0f, rcp, 0.0f, 0.0f,
        0.0f, 0.0f, range, 0.0f,
        0.0f, 0.0f, range * 1.0f, 1.0f,
    };
    memcpy(out, matrix, sizeof(matrix));
}

static const float to_sun_dusk[3] = {4.0f, 10.0f, 3.0f};

/* (f)'s lighting (Round 6's): a flat ambient, the sun from to_sun_dusk at `sun_energy` without its shadow, and the
   kaiju's own orthographic spot map along the sun with its share (0.8), nothing drawn into it. */
static BTBHGPUSceneLighting f_lighting(float sun_energy, float ambient_energy) {
    BTBHGPUSceneLighting lighting;
    memset(&lighting, 0, sizeof(lighting));
    float to_sun[3] = {to_sun_dusk[0], to_sun_dusk[1], to_sun_dusk[2]};
    normalize3(to_sun);
    lighting.ambient_red = 0.8f;
    lighting.ambient_green = 0.85f;
    lighting.ambient_blue = 1.0f;
    lighting.ambient_energy = ambient_energy;
    lighting.directional_energy = sun_energy;
    lighting.directional_red = 1.0f;
    lighting.directional_green = 0.9f;
    lighting.directional_blue = 0.8f;
    lighting.directional_x = -to_sun[0];
    lighting.directional_y = -to_sun[1];
    lighting.directional_z = -to_sun[2];
    const float centre[3] = {0.0f, 0.5f, 0.0f};
    const float eye[3] = {centre[0] + to_sun[0] * 8.0f, centre[1] + to_sun[1] * 8.0f, centre[2] + to_sun[2] * 8.0f};
    float projection[16];
    orthographic(2.0f, projection);
    const float world_up[3] = {0.0f, 1.0f, 0.0f};
    const SmokeCamera light = look_at_up(eye, centre, world_up, 1.0f, projection);
    memcpy(lighting.spot_shadow_view_projection, light.view_projection, sizeof(lighting.spot_shadow_view_projection));
    lighting.spot_position_x = eye[0];
    lighting.spot_position_y = eye[1];
    lighting.spot_position_z = eye[2];
    lighting.spot_direction_x = -to_sun[0];
    lighting.spot_direction_y = -to_sun[1];
    lighting.spot_direction_z = -to_sun[2];
    lighting.spot_range = 8.0f;
    lighting.spot_falloff = 1.0f;
    lighting.spot_inner_cutoff = 1.0f;
    lighting.spot_outer_cutoff = 0.0f;
    lighting.spot_energy = 0.0f;
    lighting.spot_shadow_enabled = 1u;
    lighting.spot_shadow_is_omni = 0u;
    lighting.spot_shadow_softness = 1.0f;
    lighting.spot_occluder_shadow_strength = 0.8f;
    lighting.spot_occluder_shadow_reach = 10000.0f;
    lighting.spot_occluder_flags =
        (uint8_t)(BTBH_GPU_SCENE_SPOT_OCCLUDER_SUN_ONLY | BTBH_GPU_SCENE_SPOT_OCCLUDER_ORTHOGRAPHIC);
    return lighting;
}

static BTBHGPUScenePost base_post(void) {
    BTBHGPUScenePost post;
    memset(&post, 0, sizeof(post));
    post.tonemap_white = 1.0f;
    post.exposure = 1.0f;
    post.contrast = 1.0f;
    post.saturation = 1.0f;
    post.blur_curve = 1.0f;
    post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_ACES;
    post.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
    return post;
}

typedef struct R7Scene {
    SmokeCamera camera;
    float instances[MAX_BATCHES][24];
    BTBHGPUSceneGeometryBatch batches[MAX_BATCHES];
    uint8_t scene_visibility[MAX_BATCHES];
    uint8_t shadow_visibility[MAX_BATCHES];
    uint32_t count;
    BTBHGPUSceneLighting lighting;
    BTBHGPUScenePost post;
} R7Scene;

static void scene_begin(R7Scene *scene, const SmokeCamera *camera, const BTBHGPUSceneLighting *lighting) {
    memset(scene, 0, sizeof(*scene));
    scene->camera = *camera;
    scene->lighting = *lighting;
    scene->post = base_post();
}

/* A cube (the window's) at (x, y, z), scaled (sx, sy, sz), of `colour`: lit, white, roughness 0.6, out of the
   kaiju's map. */
static uint32_t scene_add(R7Scene *scene, BTBHGPUCustomMesh *cube, float x, float y, float z, float sx, float sy,
    float sz, const float colour[4]) {
    assert(scene->count < MAX_BATCHES);
    const uint32_t index = scene->count;
    float *out = scene->instances[index];
    memset(out, 0, 24 * sizeof(float));
    out[0] = sx;
    out[5] = sy;
    out[10] = sz;
    out[12] = x;
    out[13] = y;
    out[14] = z;
    out[15] = 1.0f;
    memcpy(&out[16], colour, 4 * sizeof(float));
    BTBHGPUSceneGeometryBatch batch;
    memset(&batch, 0, sizeof(batch));
    batch.kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
    batch.custom_mesh = cube;
    batch.material_slot = -1;
    batch.albedo_red = 255u;
    batch.albedo_green = 255u;
    batch.albedo_blue = 255u;
    batch.albedo_alpha = 255u;
    batch.uv_scale_x = 1.0f;
    batch.uv_scale_y = 1.0f;
    batch.roughness = 0.6f;
    batch.occlusion = 1.0f;
    batch.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS;
    batch.cull_mode = BTBH_GPU_SCENE_CULL_NONE;
    batch.stencil_pass = BTBH_GPU_SCENE_STENCIL_REPLACE;
    batch.spot_shadow_visible = 0u;
    batch.first_instance = index;
    batch.instance_count = 1u;
    scene->batches[index] = batch;
    scene->scene_visibility[index] = 1u;
    scene->shadow_visibility[index] = 1u;
    scene->count += 1u;
    return index;
}

/* ------------------------------------------------------------------------------------ windows and pictures */

typedef struct SmokeWindow {
    BTBHGPUWindow *window;
    BTBHGPUCustomMesh *cube;
    BTBHGPUTexture *picture;
} SmokeWindow;

/* A unit cube (-0.5..0.5), 24 floats a vertex: position, normal, uv, tangent, colour, joints, weights; wound so that
   the renderer lights its outsides. */
static BTBHGPUCustomMesh *create_cube(BTBHGPUWindow *window) {
    static const float faces[6][3] = {
        {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1},
    };
    float vertices[24][24];
    uint32_t indices[36];
    memset(vertices, 0, sizeof(vertices));
    for (uint32_t face = 0u; face < 6u; ++face) {
        const float *n = faces[face];
        const float u[3] = {n[1], n[2], n[0]};
        float v[3];
        cross3(n, u, v);
        for (uint32_t corner = 0u; corner < 4u; ++corner) {
            const float su = (corner == 1u || corner == 2u) ? 0.5f : -0.5f;
            const float sv = corner >= 2u ? 0.5f : -0.5f;
            float *vertex = vertices[face * 4u + corner];
            for (int axis = 0; axis < 3; ++axis) {
                vertex[axis] = 0.5f * n[axis] + su * u[axis] + sv * v[axis];
                vertex[3 + axis] = n[axis];
                vertex[8 + axis] = u[axis];
            }
            vertex[6] = su + 0.5f;
            vertex[7] = sv + 0.5f;
            vertex[11] = 1.0f;
            for (int channel = 12; channel < 16; ++channel) {
                vertex[channel] = 1.0f;
            }
            vertex[20] = 1.0f;
        }
        const uint32_t base = face * 4u;
        const uint32_t reversed[6] = {base, base + 2u, base + 1u, base, base + 3u, base + 2u};
        memcpy(&indices[face * 6u], reversed, sizeof(reversed));
    }
    BTBHGPUCustomMeshReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUCustomMesh *mesh =
        smoke_custom_mesh_create(window, vertices, (uint32_t)sizeof(vertices), 24u, indices, 36u, &report);
    if (mesh == NULL) {
        fprintf(stderr, "cube: %s\n", report.message);
    }
    assert(mesh != NULL);
    return mesh;
}

static SmokeWindow open_window(BTBHGPUDevice *device, const char *title) {
    SmokeWindow smoke;
    memset(&smoke, 0, sizeof(smoke));
    const BTBHGPUWindowDescriptor descriptor = {
        .title = title,
        .width = 160,
        .height = 90,
        .hidden = 1,
        .high_pixel_density = 0,
    };
    BTBHGPUWindowReport report;
    memset(&report, 0, sizeof(report));
    smoke.window = btbh_gpu_window_create(&descriptor, &report);
    assert(smoke.window != NULL);
    assert(btbh_gpu_window_claim(device, smoke.window, &report) == BTBH_GPU_OK);
    smoke.cube = create_cube(smoke.window);
    BTBHGPUTextureReport texture_report;
    smoke.picture = btbh_gpu_window_render_target_create(
        smoke.window, PICTURE_SIZE, PICTURE_SIZE, BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(smoke.picture != NULL);
    btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 1u);
    return smoke;
}

static void close_window(SmokeWindow *smoke) {
    btbh_gpu_texture_destroy(smoke->picture);
    btbh_gpu_custom_mesh_destroy(smoke->cube);
    btbh_gpu_window_destroy(smoke->window);
    memset(smoke, 0, sizeof(*smoke));
}

/* The texture's bytes (4 a texel), read back through SDL_GPU. */
static uint8_t *read_texture(BTBHGPUWindow *window, BTBHGPUTexture *texture) {
    SDL_GPUDevice *device = window->device->gpu;
    const uint32_t texel = SDL_GPUTextureFormatTexelBlockSize(texture->format);
    assert(texel == 4u);
    const uint32_t size = texture->width * texture->height * texel;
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
    return pixels;
}

/* The scene rendered into `target` (`size` a side), lean (the post's bit) or with the full shaders, read back. */
static uint8_t *picture_into(SmokeWindow *smoke, BTBHGPUTexture *target, uint32_t size, const R7Scene *scene,
    bool lean) {
    BTBHGPUScenePost post = scene->post;
    if (lean) {
        post.flags |= (uint8_t)BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS;
    }
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_render_to_target(
        smoke->window,
        target,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT,
        size,
        size,
        scene->camera.view_projection,
        scene->camera.right,
        scene->camera.up,
        scene->camera.position,
        &scene->lighting,
        &post,
        &scene->instances[0][0],
        scene->count,
        scene->count,
        scene->batches,
        scene->scene_visibility,
        scene->shadow_visibility,
        scene->count,
        20u, 24u, 30u, 255u,
        &report
    );
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "picture (%s): %s\n", lean ? "lean" : "full", report.message);
    }
    assert(result == BTBH_GPU_OK);
    return read_texture(smoke->window, target);
}

static uint8_t *picture(SmokeWindow *smoke, const R7Scene *scene, bool lean) {
    return picture_into(smoke, smoke->picture, PICTURE_SIZE, scene, lean);
}

/* The post's encoding (production_post.frag.hlsl linear_to_srgb) and its inverse. */
static double encode_level(double linear) {
    return 255.0 * (1.055 * pow(linear > 0.0 ? linear : 0.0, 1.0 / 2.4) - 0.055);
}

static double decode_level(double level) {
    return pow((level / 255.0 + 0.055) / 1.055, 2.4);
}


static void dump(const char *name, const uint8_t *pixels) {
    const char *directory = SDL_getenv("BTBH_LEAN_R7_SMOKE_DUMP");
    if (directory == NULL || directory[0] == '\0' || pixels == NULL) {
        return;
    }
    char path[1024];
    (void)snprintf(path, sizeof(path), "%s/%s.png", directory, name);
    (void)btbh_gpu_write_png_rgba8(path, PICTURE_SIZE, PICTURE_SIZE, pixels);
}

typedef struct Difference {
    int largest;
    uint32_t texels;
    double mean;
} Difference;

/* Two pictures apart: the largest channel difference in levels, the texels apart, the mean over every channel of the
   texels `mask` keeps (all with NULL). */
static Difference difference_masked(const uint8_t *a, const uint8_t *b, const uint8_t *mask) {
    Difference result;
    memset(&result, 0, sizeof(result));
    uint64_t sum = 0u;
    uint32_t counted = 0u;
    for (uint32_t index = 0u; index < PICTURE_SIZE * PICTURE_SIZE; ++index) {
        if (mask != NULL && mask[index] == 0u) {
            continue;
        }
        bool differs = false;
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            const int d = abs((int)a[index * 4u + channel] - (int)b[index * 4u + channel]);
            sum += (uint64_t)d;
            result.largest = d > result.largest ? d : result.largest;
            differs = differs || d != 0;
        }
        result.texels += differs ? 1u : 0u;
        counted += 1u;
    }
    result.mean = counted > 0u ? (double)sum / (double)(counted * 3u) : 0.0;
    return result;
}

static Difference difference(const uint8_t *a, const uint8_t *b) {
    return difference_masked(a, b, NULL);
}

/* Two files that draw the same light: the same bytes on Vulkan; within a level on Metal (its fast math). */
static void expect_same_across_files(const char *what, const uint8_t *a, const uint8_t *b) {
    const Difference d = difference(a, b);
    printf("%s: %s (largest %d, %u texels differ)\n", what,
        memcmp(a, b, PICTURE_BYTES) == 0 ? "the same bytes" : "not the same bytes", d.largest, d.texels);
    (void)fflush(stdout);
#if defined(__APPLE__)
    assert(d.largest <= 1);
#else
    assert(memcmp(a, b, PICTURE_BYTES) == 0);
#endif
}

/* Texels apart from the clear colour (the corner texel, after the post) by more than 6 levels (summed). */
static uint32_t drawn_texels(const uint8_t *pixels) {
    const int background = pixels[0] + pixels[1] + pixels[2];
    uint32_t count = 0u;
    for (uint32_t index = 0u; index < PICTURE_SIZE * PICTURE_SIZE; ++index) {
        const int sum = pixels[index * 4u] + pixels[index * 4u + 1u] + pixels[index * 4u + 2u];
        count += abs(sum - background) > 6 ? 1u : 0u;
    }
    return count;
}

/* ------------------------------------------------------------------------------------ stdout, captured */

typedef struct Capture {
    int saved;
    char path[1024];
} Capture;

static Capture capture_begin(void) {
    Capture capture;
    memset(&capture, 0, sizeof(capture));
    (void)snprintf(capture.path, sizeof(capture.path), "%s/../btbh_lean_r7_smoke_stdout.txt",
        BTBH_GPU_SMOKE_SHADER_DIR);
    (void)fflush(stdout);
#if defined(_WIN32)
    capture.saved = _dup(_fileno(stdout));
    int file = -1;
    (void)_sopen_s(&file, capture.path, _O_WRONLY | _O_CREAT | _O_TRUNC | _O_BINARY, _SH_DENYNO, _S_IREAD | _S_IWRITE);
    assert(file >= 0 && capture.saved >= 0);
    assert(_dup2(file, _fileno(stdout)) == 0);
    (void)_close(file);
#else
    capture.saved = dup(fileno(stdout));
    const int file = open(capture.path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    assert(file >= 0 && capture.saved >= 0);
    assert(dup2(file, fileno(stdout)) >= 0);
    (void)close(file);
#endif
    return capture;
}

/* The text printed since capture_begin (free it with SDL_free), stdout back as it was. */
static char *capture_end(Capture *capture) {
    (void)fflush(stdout);
#if defined(_WIN32)
    assert(_dup2(capture->saved, _fileno(stdout)) == 0);
    (void)_close(capture->saved);
#else
    assert(dup2(capture->saved, fileno(stdout)) >= 0);
    (void)close(capture->saved);
#endif
    size_t size = 0u;
    char *text = (char *)SDL_LoadFile(capture->path, &size);
    if (text == NULL) {
        text = (char *)SDL_malloc(1u);
        assert(text != NULL);
        text[0] = '\0';
    }
    (void)SDL_RemovePath(capture->path);
    /* (Echoed, so the test's own log keeps it.) */
    fputs(text, stdout);
    (void)fflush(stdout);
    return text;
}

static uint32_t count_lines_with(const char *text, const char *needle) {
    uint32_t count = 0u;
    const char *at = text;
    while ((at = strstr(at, needle)) != NULL) {
        count += 1u;
        at += strlen(needle);
    }
    return count;
}

/* ------------------------------------------------------------------------------------ the lazy creation log */

#define LAZY_CAPACITY 1024u
typedef struct LazyLog {
    BTBHGPULazyCreationEntry entries[LAZY_CAPACITY];
    uint32_t count;
} LazyLog;

/* What the window's log recorded since its last report, of every kind (taken: the log forgets them). */
static void lazy_take(BTBHGPUWindow *window, LazyLog *out) {
    static BTBHGPULazyCreationEntry entries[BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY];
    out->count = 0u;
    uint32_t count = 0u;
    do {
        assert(btbh_gpu_window_lazy_creation_report(window, entries, BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY, &count) ==
            BTBH_GPU_OK);
        for (uint32_t index = 0u; index < count; ++index) {
            if (out->count < LAZY_CAPACITY) {
                out->entries[out->count] = entries[index];
                out->count += 1u;
            }
        }
    } while (count == BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY);
}

static uint32_t lazy_named(const LazyLog *lazy, uint8_t kind, const char *needle) {
    uint32_t found = 0u;
    for (uint32_t index = 0u; index < lazy->count; ++index) {
        found += lazy->entries[index].kind == kind && strstr(lazy->entries[index].name, needle) != NULL ? 1u : 0u;
    }
    return found;
}

/* What the bake made in the log: its texture, sampler and pipeline (by its function), and its shader (by name). */
static uint32_t lazy_bake_objects(const LazyLog *lazy) {
    uint32_t found = 0u;
    for (uint32_t index = 0u; index < lazy->count; ++index) {
        const char *name = lazy->entries[index].name;
        /* (The log names the function without its btbh_gpu_ prefix.) */
        found += strstr(name, "(scene_diag_r7_bake)") != NULL || strstr(name, "production_detail_bake") != NULL
            ? 1u : 0u;
    }
    return found;
}

/* The window's lit pipelines since its last report were all made with `expected`: none with another lit file. Returns
   the bake's objects in the same log. */
static uint32_t expect_drawn_with(BTBHGPUWindow *window, const char *what, const char *expected) {
    static LazyLog lazy;
    lazy_take(window, &lazy);
    static const char *const lit_files[] = {
        "production_model_lean_spot.frag", "production_model_lean_spot_r6_", "production_model_lean_spot_r7.frag",
        "production_model_lean.frag", "production_model_lean_unshadowed.frag", "production_model.frag",
        "production_model_2d_shadows", "production_model_unshadowed", "production_model_rc", "production_model_cover",
    };
    const uint8_t pipeline = (uint8_t)BTBH_GPU_LAZY_CREATION_GRAPHICS_PIPELINE;
    uint32_t others = 0u;
    for (uint32_t index = 0u; index < sizeof(lit_files) / sizeof(lit_files[0]); ++index) {
        others += strncmp(expected, lit_files[index], strlen(lit_files[index])) != 0
            ? lazy_named(&lazy, pipeline, lit_files[index]) : 0u;
    }
    const uint32_t found = lazy_named(&lazy, pipeline, expected);
    const uint32_t bake = lazy_bake_objects(&lazy);
    const char *listed = SDL_getenv("BTBH_LEAN_R7_SMOKE_LAZY");
    if (listed != NULL && listed[0] == '1') {
        /* (BTBH_LEAN_R7_SMOKE_LAZY=1: the log's entries.) */
        for (uint32_t index = 0u; index < lazy.count; ++index) {
            printf("  lazy %u kind %u: %s\n", index, (unsigned)lazy.entries[index].kind, lazy.entries[index].name);
        }
    }
    printf("%s: the lazy creation log names %u pipelines %s's, %u another lit file's; %u of its %u entries are the "
        "bake's\n", what, found, expected, others, bake, lazy.count);
    (void)fflush(stdout);
    assert(found > 0u && others == 0u);
    return bake;
}

/* ------------------------------------------------------------------------------------ the scenes */

static const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
static const float slate[4] = {0.6f, 0.65f, 0.7f, 1.0f};
static const float stone[4] = {0.75f, 0.7f, 0.62f, 1.0f};

/* Close-ups: each pattern at Be The Bullet Hell v2's parameters (scene.rs SurfaceLook::detailed; Low keeps paving
   and glass), its bump at 0. */
enum { CLOSE_GROUND = 0, CLOSE_GRASS, CLOSE_FACADE, CLOSE_PAVING, CLOSE_GLASS, CLOSE_WEATHER, CLOSE_KINDS };
static const char *const close_names[CLOSE_KINDS] = {
    "ground", "grass", "facade", "paving", "glass", "weather",
};
static const float close_detail[CLOSE_KINDS][4] = {
    {0.10f, 0.0f, 3.0f, 1.0f}, {0.16f, 0.0f, 3.0f, 2.0f}, {0.07f, 0.0f, 6.0f, 3.0f},
    {0.05f, 0.0f, 2.0f, 4.0f}, {0.18f, 0.06f, 3.0f, 5.0f}, {0.0f, 0.0f, 0.0f, 7.0f},
};
/* [kind][magnification 1 or 2][place: near the origin, 200 units off] */
#define CLOSE_SCENES (CLOSE_KINDS * 4u)
/* Near the origin, Round 7 against the full shader: the largest difference of a channel (levels; the glass's frames
   magnified, bilinear between texels baked at a texel's footprint), and the mean at a texel a pixel and at two pixels
   a texel. */
#define CLOSE_LEVELS 12
#define CLOSE_MEAN_1X 0.5
#define CLOSE_MEAN_2X 1.5
/* A surface's mean colour (a channel, in levels) against the full shader's: Round 6's bound for step 5. */
#define PALETTE_LEVELS 3.0

/* The mean surfaces: Round 6's eight step-5 kinds (x 0.2) and v2's paving and glass. */
enum {
    PALETTE_GROUND = 0, PALETTE_GRASS, PALETTE_PAVING, PALETTE_PAVING_SMALL, PALETTE_GLASS, PALETTE_GLASS_ROOF,
    PALETTE_FACADE, PALETTE_WEATHER, PALETTE_PAVING_V2, PALETTE_GLASS_V2, PALETTE_KINDS
};
static const char *const palette_names[PALETTE_KINDS] = {
    "ground x 0.2", "grass x 0.3", "paving x 0.2, 0.5 cells a unit", "paving x 0.2, 2 cells a unit",
    "glass wall x 0.2", "level glass", "facade x 0.2", "facade weather", "paving v2 (x 0.05, 2 cells a unit)",
    "glass wall v2 (x 0.18, 3 panes a unit)",
};

/* The shimmer scenes: v2's paving (a plaza far off), v2's glass (a wall far off), the plaza without a pattern. */
enum { SHIMMER_PAVING = 0, SHIMMER_GLASS, SHIMMER_PLAIN, SHIMMER_KINDS };
static const char *const shimmer_names[SHIMMER_KINDS] = {"paving (v2)", "glass wall (v2)", "plain (no pattern)"};
/* The camera's sub-pixel jitter, frame by frame (a temporal upscaler's kind: up to a pixel apart). */
static const float jitters[JITTERS][2] = {
    {0.0f, 0.0f}, {0.5f, 0.25f}, {0.25f, 0.75f}, {0.75f, 0.5f},
    {0.125f, 0.375f}, {0.625f, 0.875f}, {0.375f, 0.125f}, {0.875f, 0.625f},
};

enum {
    /* Unchanged from step 5 (no baked pattern in their albedo): */
    SCENE_GROUND_DRY = 0,    /* pattern 1 without grain, dry, the sun on (Round 6's) */
    SCENE_GROUND_WET,
    SCENE_GROUND_WET_DARK,   /* wet, the sun off */
    SCENE_GROUND_RAIN,       /* wet in the rain */
    SCENE_WALL_DRY,          /* a pattern-7 block */
    SCENE_WALL_WET,
    SCENE_LAMPS_DRY,         /* night, three street lamps over the ground */
    SCENE_LAMPS_WET,
    SCENE_PLAIN_CUBE,        /* no pattern */
    SCENE_PAVING_DRY,        /* Round 6's paving (x 0.2, its bump 0.05), dry and wet: the wetness on a baked pattern */
    SCENE_PAVING_WET,
    SCENE_UNCHANGED_END,
    SCENE_CLOSE = SCENE_UNCHANGED_END,
    SCENE_PALETTE = SCENE_CLOSE + CLOSE_SCENES,
    SCENE_SHIMMER = SCENE_PALETTE + PALETTE_KINDS * PALETTE_TILES,
    SCENE_COUNT = SCENE_SHIMMER + SHIMMER_KINDS * JITTERS
};

static uint32_t close_id(uint32_t kind, uint32_t magnification, uint32_t place) {
    return SCENE_CLOSE + kind * 4u + magnification * 2u + place;
}

/* A slab of ground, 8 x 8, its top at y = 0, with `pattern` (1 without grain; 4 Round 6's paving with its bump), seen
   from the sun's mirror angle (Round 6's). */
static void ground_scene(const SmokeWindow *smoke, uint32_t pattern, bool sun, float wetness, float rain,
    R7Scene *scene) {
    float to_sun[3] = {to_sun_dusk[0], to_sun_dusk[1], to_sun_dusk[2]};
    normalize3(to_sun);
    const float eye[3] = {-to_sun[0] * 7.0f, to_sun[1] * 7.0f, -to_sun[2] * 7.0f};
    const float centre[3] = {0.0f, 0.0f, 0.0f};
    const SmokeCamera camera = look_at(eye, centre, 0.8f);
    BTBHGPUSceneLighting lighting = f_lighting(sun ? 0.8f : 0.0f, sun ? 0.25f : 0.6f);
    lighting.surface_wetness = wetness;
    lighting.rain = rain;
    scene_begin(scene, &camera, &lighting);
    const uint32_t slab = scene_add(scene, smoke->cube, 0.0f, -0.05f, 0.0f, 8.0f, 0.1f, 8.0f, pattern == 4u ? stone :
        slate);
    BTBHGPUSceneGeometryBatch *batch = &scene->batches[slab];
    batch->surface_time = 1.25f;
    if (pattern == 1u) {
        batch->detail_parameters[2] = 2.0f;
        batch->detail_parameters[3] = (float)BTBH_GPU_SCENE_DETAIL_GROUND;
    } else {
        batch->detail_parameters[0] = 0.2f;
        batch->detail_parameters[1] = 0.05f;
        batch->detail_parameters[2] = 2.0f;
        batch->detail_parameters[3] = (float)BTBH_GPU_SCENE_DETAIL_PAVING;
    }
}

static void lamps_scene(const SmokeWindow *smoke, float wetness, R7Scene *scene) {
    ground_scene(smoke, 1u, false, wetness, 0.0f, scene);
    BTBHGPUSceneLighting *lighting = &scene->lighting;
    lighting->ambient_energy = 0.15f;
    static const float lamps[3][3] = {{-2.0f, 1.2f, -1.0f}, {2.0f, 1.2f, 0.5f}, {0.0f, 1.2f, 2.5f}};
    lighting->lamp_count = 3u;
    lighting->lamp_core_radius = 0.4f;
    for (uint32_t index = 0u; index < 3u; ++index) {
        lighting->lamp_position_reach[index][0] = lamps[index][0];
        lighting->lamp_position_reach[index][1] = lamps[index][1];
        lighting->lamp_position_reach[index][2] = lamps[index][2];
        lighting->lamp_position_reach[index][3] = 4.0f;
        lighting->lamp_color_energy[index][0] = 1.0f;
        lighting->lamp_color_energy[index][1] = 0.78f;
        lighting->lamp_color_energy[index][2] = 0.5f;
        lighting->lamp_color_energy[index][3] = 2.5f;
    }
}

/* A close-up: orthographic, straight down on a level slab or face on to a wall facing +z, 128 pixels across two of the
   pattern's units at magnification 0 (one texel of the bake a pixel: 64 texels a unit), one unit at 1 (two pixels a
   texel); near the origin (inside the first tile of every layer: the full shader's lattice there is the bake's) or 200
   units off along x (the slabs' and panes' hashes, and the stains', repeat there). The pattern's bump 0. */
static void close_scene(const SmokeWindow *smoke, uint32_t kind, uint32_t magnification, uint32_t place,
    R7Scene *scene) {
    const float *detail = close_detail[kind];
    const float cells = kind == CLOSE_WEATHER ? 8.0f : detail[2];
    const float half = (magnification == 0u ? 1.0f : 0.5f) / cells;
    const float off = place == 0u ? 0.0f : 200.0f;
    float projection[16];
    orthographic(half, projection);
    const bool wall = kind == CLOSE_FACADE || kind == CLOSE_GLASS || kind == CLOSE_WEATHER;
    /* (The middle 2.3 units of the pattern across and 3.1 along or up: well inside the first tile, 8 units.) */
    const float cx = off + 2.3f / cells;
    const float cy = kind == CLOSE_WEATHER ? 0.15f : 3.1f / cells;
    BTBHGPUSceneLighting lighting = f_lighting(1.0f, wall ? 1.0f : 0.35f);
    if (wall) {
        const float eye[3] = {cx, cy, 5.0f};
        const float centre[3] = {cx, cy, 0.0f};
        const float world_up[3] = {0.0f, 1.0f, 0.0f};
        const SmokeCamera camera = look_at_up(eye, centre, world_up, 1.0f, projection);
        scene_begin(scene, &camera, &lighting);
        const uint32_t surface = scene_add(scene, smoke->cube, cx, cy + 1.0f, -0.1f, 8.0f, 8.0f, 0.2f,
            kind == CLOSE_GLASS ? slate : stone);
        memcpy(scene->batches[surface].detail_parameters, detail, sizeof(close_detail[0]));
    } else {
        const float cz = 3.1f / cells;
        const float eye[3] = {cx, 5.0f, cz};
        const float centre[3] = {cx, 0.0f, cz};
        const float world_up[3] = {0.0f, 0.0f, -1.0f};
        const SmokeCamera camera = look_at_up(eye, centre, world_up, 1.0f, projection);
        scene_begin(scene, &camera, &lighting);
        const uint32_t surface = scene_add(scene, smoke->cube, cx, -0.05f, cz, 8.0f, 0.1f, 8.0f, stone);
        memcpy(scene->batches[surface].detail_parameters, detail, sizeof(close_detail[0]));
    }
    scene->post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_PBR_NEUTRAL;
}

/* Round 6's step-5 surfaces (a 40 x 40 slab seen across from 7 units up, a 40 x 16 wall at an angle, a block; the sun
   on, the flat ambient; the bump 0), each at its place, the scene moved (x, z) by (200, 130) units a place. */
static void palette_scene(const SmokeWindow *smoke, uint32_t id, R7Scene *scene) {
    const uint32_t kind = (id - SCENE_PALETTE) / PALETTE_TILES;
    const uint32_t place = (id - SCENE_PALETTE) % PALETTE_TILES;
    const float dx = 200.0f * (float)place;
    const float dz = 130.0f * (float)place;
    const bool glass_wall = kind == PALETTE_GLASS || kind == PALETTE_GLASS_V2;
    BTBHGPUSceneLighting lighting = f_lighting(1.0f, glass_wall ? 1.0f : 0.35f);
    uint32_t surface = 0u;
    if (glass_wall) {
        const float eye[3] = {dx + 4.0f, 3.0f, dz + 5.0f};
        const float look[3] = {dx, 3.0f, dz - 3.0f};
        const SmokeCamera camera = look_at(eye, look, 0.8f);
        scene_begin(scene, &camera, &lighting);
        surface = scene_add(scene, smoke->cube, dx, 4.0f, dz - 3.1f, 40.0f, 16.0f, 0.2f, slate);
    } else if (kind == PALETTE_FACADE || kind == PALETTE_WEATHER) {
        const float eye[3] = {dx + 6.0f, 4.0f, dz + 5.0f};
        const float look[3] = {dx, 1.0f, dz};
        const SmokeCamera camera = look_at(eye, look, 0.8f);
        scene_begin(scene, &camera, &lighting);
        surface = scene_add(scene, smoke->cube, dx, 1.25f, dz, 2.0f, 2.5f, 2.0f, stone);
    } else {
        const float eye[3] = {dx, 7.0f, dz + 6.0f};
        const float look[3] = {dx, 0.0f, dz - 2.0f};
        const SmokeCamera camera = look_at(eye, look, 0.8f);
        scene_begin(scene, &camera, &lighting);
        surface = scene_add(scene, smoke->cube, dx, -0.05f, dz, 40.0f, 0.1f, 40.0f,
            kind == PALETTE_GLASS_ROOF ? slate : stone);
    }
    scene->post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_PBR_NEUTRAL;
    float *detail = scene->batches[surface].detail_parameters;
    switch (kind) {
    case PALETTE_GROUND: detail[0] = 0.2f; detail[2] = 2.0f; detail[3] = 1.0f; break;
    case PALETTE_GRASS: detail[0] = 0.3f; detail[2] = 2.0f; detail[3] = 2.0f; break;
    case PALETTE_PAVING: detail[0] = 0.2f; detail[2] = 0.5f; detail[3] = 4.0f; break;
    case PALETTE_PAVING_SMALL: detail[0] = 0.2f; detail[2] = 2.0f; detail[3] = 4.0f; break;
    case PALETTE_GLASS:
    case PALETTE_GLASS_ROOF: detail[0] = 0.2f; detail[2] = 1.0f; detail[3] = 5.0f; break;
    case PALETTE_FACADE: detail[0] = 0.2f; detail[2] = 2.0f; detail[3] = 3.0f; break;
    case PALETTE_PAVING_V2: detail[0] = 0.05f; detail[2] = 2.0f; detail[3] = 4.0f; break;
    case PALETTE_GLASS_V2: detail[0] = 0.18f; detail[1] = 0.06f; detail[2] = 3.0f; detail[3] = 5.0f; break;
    default: detail[3] = (float)BTBH_GPU_SCENE_DETAIL_FACADE_WEATHER; break;
    }
}

/* A shimmer scene: far off, the camera moved a sub-pixel `jitter` a frame. The plaza: 400 x 400 units of v2's paving
   (or none), seen from 8 units up, looking 27 degrees down (from about 10 units off at the bottom to 80 at the top:
   its slabs from about 8 pixels long down to a tenth of a pixel); the wall:
   160 x 50 units of v2's glass 30 units off, at an angle (its panes about 2 pixels down to a third of one). The sun
   on, the flat ambient, the bump 0. */
static void shimmer_scene(const SmokeWindow *smoke, uint32_t kind, uint32_t jitter, R7Scene *scene) {
    const float world_up[3] = {0.0f, 1.0f, 0.0f};
    if (kind == SHIMMER_GLASS) {
        const float eye[3] = {6.0f, 6.0f, 6.0f};
        const float look[3] = {-14.0f, 9.0f, -30.0f};
        const SmokeCamera camera = look_at_jittered(eye, look, world_up, 0.8f, NULL, jitters[jitter]);
        BTBHGPUSceneLighting lighting = f_lighting(1.0f, 1.0f);
        scene_begin(scene, &camera, &lighting);
        const uint32_t wall = scene_add(scene, smoke->cube, 0.0f, 25.0f, -30.1f, 160.0f, 50.0f, 0.2f, slate);
        const float detail[4] = {0.18f, 0.06f, 3.0f, 5.0f};
        memcpy(scene->batches[wall].detail_parameters, detail, sizeof(detail));
    } else {
        const float eye[3] = {0.0f, 8.0f, 10.0f};
        const float look[3] = {0.0f, 0.0f, -6.0f};
        const SmokeCamera camera = look_at_jittered(eye, look, world_up, 0.8f, NULL, jitters[jitter]);
        BTBHGPUSceneLighting lighting = f_lighting(1.0f, 0.35f);
        scene_begin(scene, &camera, &lighting);
        const uint32_t plaza = scene_add(scene, smoke->cube, 0.0f, -0.05f, -150.0f, 400.0f, 0.1f, 400.0f, stone);
        if (kind == SHIMMER_PAVING) {
            const float detail[4] = {0.05f, 0.0f, 2.0f, 4.0f};
            memcpy(scene->batches[plaza].detail_parameters, detail, sizeof(detail));
        }
    }
    scene->post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_PBR_NEUTRAL;
}

static void build_scene(const SmokeWindow *smoke, uint32_t id, R7Scene *scene) {
    if (id >= SCENE_SHIMMER) {
        shimmer_scene(smoke, (id - SCENE_SHIMMER) / JITTERS, (id - SCENE_SHIMMER) % JITTERS, scene);
        return;
    }
    if (id >= SCENE_PALETTE) {
        palette_scene(smoke, id, scene);
        return;
    }
    if (id >= SCENE_CLOSE) {
        const uint32_t index = id - SCENE_CLOSE;
        close_scene(smoke, index / 4u, (index / 2u) % 2u, index % 2u, scene);
        return;
    }
    switch (id) {
    case SCENE_GROUND_DRY: ground_scene(smoke, 1u, true, 0.0f, 0.0f, scene); return;
    case SCENE_GROUND_WET: ground_scene(smoke, 1u, true, 1.0f, 0.0f, scene); return;
    case SCENE_GROUND_WET_DARK: ground_scene(smoke, 1u, false, 1.0f, 0.0f, scene); return;
    case SCENE_GROUND_RAIN: ground_scene(smoke, 1u, true, 1.0f, 1.0f, scene); return;
    case SCENE_LAMPS_DRY: lamps_scene(smoke, 0.0f, scene); return;
    case SCENE_LAMPS_WET: lamps_scene(smoke, 1.0f, scene); return;
    case SCENE_PAVING_DRY: ground_scene(smoke, 4u, true, 0.0f, 0.0f, scene); return;
    case SCENE_PAVING_WET: ground_scene(smoke, 4u, true, 1.0f, 0.0f, scene); return;
    default: break;
    }
    const float eye[3] = {6.0f, 4.0f, 5.0f};
    const float look[3] = {0.0f, 1.0f, 0.0f};
    const SmokeCamera camera = look_at(eye, look, 0.8f);
    BTBHGPUSceneLighting lighting = f_lighting(0.8f, 0.25f);
    lighting.surface_wetness = id == SCENE_WALL_WET ? 1.0f : 0.0f;
    scene_begin(scene, &camera, &lighting);
    const uint32_t block = scene_add(scene, smoke->cube, 0.0f, 1.25f, 0.0f, 2.0f, 2.5f, 2.0f,
        id == SCENE_PLAIN_CUBE ? white : stone);
    if (id != SCENE_PLAIN_CUBE) {
        scene->batches[block].detail_parameters[3] = (float)BTBH_GPU_SCENE_DETAIL_FACADE_WEATHER;
    }
}

static const char *scene_name(uint32_t id, char buffer[64]) {
    static const char *const unchanged[SCENE_UNCHANGED_END] = {
        "ground-dry", "ground-wet", "ground-wet-dark", "ground-rain", "wall-dry", "wall-wet", "lamps-dry", "lamps-wet",
        "plain-cube", "paving-dry", "paving-wet",
    };
    if (id < SCENE_UNCHANGED_END) {
        (void)snprintf(buffer, 64, "%s", unchanged[id]);
    } else if (id < SCENE_PALETTE) {
        const uint32_t index = id - SCENE_CLOSE;
        (void)snprintf(buffer, 64, "close-%s-%s-%s", close_names[index / 4u], (index / 2u) % 2u == 0u ? "1x" : "2x",
            index % 2u == 0u ? "origin" : "far");
    } else if (id < SCENE_SHIMMER) {
        (void)snprintf(buffer, 64, "mean-%u-%u", (id - SCENE_PALETTE) / PALETTE_TILES, (id - SCENE_PALETTE) %
            PALETTE_TILES);
    } else {
        (void)snprintf(buffer, 64, "shimmer-%u-%u", (id - SCENE_SHIMMER) / JITTERS, (id - SCENE_SHIMMER) % JITTERS);
    }
    return buffer;
}

/* ------------------------------------------------------------------------------------ the windows */

/* [variant][scene]: the lean frames, each variant on a window of its own; and the full shaders' frames, and each
   shimmer scene's background (the clear colour after the post: nothing drawn). */
static uint8_t *lean_frames[VARIANTS][SCENE_COUNT];
static uint8_t *full_frames[SCENE_COUNT];
static uint8_t *background_frames[SHIMMER_KINDS];
/* The bake's line on stdout for the two Round 7 windows. */
static double bake_milliseconds[VARIANTS];

static void set_switch(const char *value) {
    if (value == NULL) {
        (void)SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_DIAG_MODEL_FS");
    } else {
        assert(SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_DIAG_MODEL_FS", value, true));
    }
}

/* The bake's line in `said`: its bytes and milliseconds (false when there is none). */
static bool bake_line(const char *said, unsigned long long *bytes, double *milliseconds) {
    const char *line = strstr(said, ": baked the surface detail: ");
    if (line == NULL) {
        return false;
    }
    const char *at = strstr(line, " mips each, ");
    assert(at != NULL);
    *bytes = strtoull(at + strlen(" mips each, "), NULL, 10);
    at = strstr(line, "), in ");
    assert(at != NULL);
    *milliseconds = strtod(at + strlen("), in "), NULL);
    return true;
}

/* The variant's window: every scene lean (and, for _lean_spot's, with the full shaders after it); its lazy creation
   log names its file alone, stdout has one "->" line naming it (none for _lean_spot) and, for Round 7, one bake line;
   the others make nothing of the bake's. */
static void draw_variant(BTBHGPUDevice *device, uint32_t variant) {
    set_switch(variant_values[variant]);
    char title[64];
    (void)snprintf(title, sizeof(title), "BTBH lean r7 smoke: %s", variant_names[variant]);
    SmokeWindow smoke = open_window(device, title);
    Capture capture = capture_begin();
    for (uint32_t id = 0u; id < SCENE_COUNT; ++id) {
        R7Scene scene;
        build_scene(&smoke, id, &scene);
        lean_frames[variant][id] = picture(&smoke, &scene, true);
    }
    char *said = capture_end(&capture);
    char what[96];
    (void)snprintf(what, sizeof(what), "window %s (%s)", variant_names[variant], variant_values[variant] != NULL ?
        variant_values[variant] : "the switch unset");
    const uint32_t bake_objects = expect_drawn_with(smoke.window, what, variant_files[variant]);
    const bool r7 = variant == V_R7 || variant == V_R7_ANISO;
    const uint32_t swaps = count_lines_with(said, "production_model_lean_spot.frag -> ");
    const uint32_t bakes = count_lines_with(said, ": baked the surface detail: ");
    unsigned long long bytes = 0u;
    double milliseconds = 0.0;
    const bool baked = bake_line(said, &bytes, &milliseconds);
    printf("%s: %u \"->\" lines and %u bake lines on stdout over %u frames; %u of the bake's objects made%s\n", what,
        swaps, bakes, (unsigned)SCENE_COUNT, bake_objects, baked ? "" : " (no bake)");
    (void)fflush(stdout);
    assert(count_lines_with(said, "BTBH_GPU_DIAG_MODEL_FS=") == (variant == V_LEAN ? 0u : (r7 ? 2u : 1u)));
    assert(swaps == (variant == V_LEAN ? 0u : 1u));
    if (r7) {
        char named[160];
        (void)snprintf(named, sizeof(named), "%s%s (Round 7: step 5 with the palette replaced by the surface detail "
            "baked at load, sampled %s;", variant_files[variant], SMOKE_SHADER_EXTENSION,
            variant == V_R7 ? "trilinear" : "with 4x anisotropic filtering");
        assert(strstr(said, named) != NULL);
        assert(bakes == 1u && baked && bytes == BAKED_BYTES);
        assert(strstr(said, "baked the surface detail: 3 layers of 512 x 512 RGBA8, 10 mips each, 4194300 bytes") !=
            NULL);
        /* (The array, its sampler, its pipeline and the two shaders it was made from.) */
        assert(bake_objects >= 3u);
        bake_milliseconds[variant] = milliseconds;
    } else {
        assert(bakes == 0u && !baked && bake_objects == 0u);
    }
    SDL_free(said);
    if (variant == V_LEAN) {
        for (uint32_t id = 0u; id < SCENE_COUNT; ++id) {
            R7Scene scene;
            build_scene(&smoke, id, &scene);
            full_frames[id] = picture(&smoke, &scene, false);
        }
        for (uint32_t kind = 0u; kind < SHIMMER_KINDS; ++kind) {
            R7Scene scene;
            shimmer_scene(&smoke, kind, 0u, &scene);
            memset(scene.scene_visibility, 0, sizeof(scene.scene_visibility));
            background_frames[kind] = picture(&smoke, &scene, false);
        }
        /* (The full shaders bake nothing either.) */
        static LazyLog lazy;
        lazy_take(smoke.window, &lazy);
        printf("the full shaders' frames: %u of the bake's objects among %u entries\n", lazy_bake_objects(&lazy),
            lazy.count);
        assert(lazy_bake_objects(&lazy) == 0u);
    }
    close_window(&smoke);
    set_switch(NULL);
}

/* ------------------------------------------------------------------------------------ the checks */

/* Wet, rain, lamps and no pattern: Round 7 draws step 5's frames (the same code, the albedo without a baked pattern
   the same). Round 7's wetness on the baked paving: darker than dry under the ambient, as step 5's. */
static void check_unchanged(void) {
    char name[64];
    for (uint32_t id = 0u; id < SCENE_PAVING_DRY; ++id) {
        for (uint32_t variant = V_R7; variant <= V_R7_ANISO; ++variant) {
            char what[128];
            (void)snprintf(what, sizeof(what), "unchanged, %s: %s against step 5", scene_name(id, name),
                variant_names[variant]);
            expect_same_across_files(what, lean_frames[variant][id], lean_frames[V_STEP5][id]);
        }
    }
    /* (The wetness acts on the baked paving as on step 5's: the same texels change, by about as much.) */
    const Difference step5 = difference(lean_frames[V_STEP5][SCENE_PAVING_WET], lean_frames[V_STEP5][SCENE_PAVING_DRY]);
    const Difference r7 = difference(lean_frames[V_R7][SCENE_PAVING_WET], lean_frames[V_R7][SCENE_PAVING_DRY]);
    printf("unchanged: Round 6's paving wet against dry: step 5 %u texels apart (mean %.2f, largest %d levels), r7 %u "
        "(mean %.2f, largest %d)\n", step5.texels, step5.mean, step5.largest, r7.texels, r7.mean, r7.largest);
    (void)fflush(stdout);
    assert(r7.texels * 10u >= step5.texels * 9u && fabs(r7.mean - step5.mean) <= 0.15 * step5.mean);
}

/* The surface's texels in a close-up: all of them (the slab or the wall fills the picture). */
static void check_close(void) {
    printf("the bake up close (orthographic; r7 trilinear, r7 aniso and step 5 against the full shader without its "
        "bump; levels of 255):\n");
    for (uint32_t kind = 0u; kind < CLOSE_KINDS; ++kind) {
        for (uint32_t magnification = 0u; magnification < 2u; ++magnification) {
            for (uint32_t place = 0u; place < 2u; ++place) {
                const uint32_t id = close_id(kind, magnification, place);
                const Difference r7 = difference(lean_frames[V_R7][id], full_frames[id]);
                const Difference aniso = difference(lean_frames[V_R7_ANISO][id], full_frames[id]);
                const Difference step5 = difference(lean_frames[V_STEP5][id], full_frames[id]);
                printf("  %-7s %s %-6s: r7 largest %3d mean %6.3f (%5u texels apart); aniso largest %3d mean %6.3f; "
                    "step 5 largest %3d mean %6.3f\n", close_names[kind],
                    magnification == 0u ? "1 texel a pixel " : "2 pixels a texel", place == 0u ? "origin" : "far",
                    r7.largest, r7.mean, r7.texels, aniso.largest, aniso.mean, step5.largest, step5.mean);
                if (kind == CLOSE_WEATHER) {
                    /* (No baked pattern: the street darkening, as step 5's.) */
                    assert(r7.largest <= 1);
                } else if (place == 0u) {
                    /* (Near the origin the bake is the full shader's pattern, filtered: closer than the palette.) */
                    assert(r7.mean < step5.mean && r7.largest <= CLOSE_LEVELS);
                    assert(r7.mean <= (magnification == 0u ? CLOSE_MEAN_1X : CLOSE_MEAN_2X));
                }
            }
        }
    }
    (void)fflush(stdout);
}

/* The mean colour of the texels of a surface's PALETTE_TILES frames in each one's mask (all of them, or where the
   mask is apart from its corner texel by more than 6 levels summed), taken in linear light and given as the level that
   light encodes to (Round 6's). */
static void mean_colour(uint8_t *const *frames, uint8_t *const *masks, bool all, double mean[3], uint32_t *texels) {
    double sum[3] = {0.0, 0.0, 0.0};
    uint32_t count = 0u;
    for (uint32_t tile = 0u; tile < PALETTE_TILES; ++tile) {
        const uint8_t *pixels = frames[tile];
        const uint8_t *mask = masks[tile];
        const int background = mask[0] + mask[1] + mask[2];
        for (uint32_t index = 0u; index < PICTURE_SIZE * PICTURE_SIZE; ++index) {
            const int m = mask[index * 4u] + mask[index * 4u + 1u] + mask[index * 4u + 2u];
            if (!all && abs(m - background) <= 6) {
                continue;
            }
            for (uint32_t channel = 0u; channel < 3u; ++channel) {
                sum[channel] += decode_level((double)pixels[index * 4u + channel]);
            }
            count += 1u;
        }
    }
    for (uint32_t channel = 0u; channel < 3u; ++channel) {
        mean[channel] = count > 0u ? encode_level(sum[channel] / (double)count) : 0.0;
    }
    *texels = count;
}

static double mean_apart(const double a[3], const double b[3]) {
    double largest = 0.0;
    for (uint32_t channel = 0u; channel < 3u; ++channel) {
        const double d = fabs(a[channel] - b[channel]);
        largest = d > largest ? d : largest;
    }
    return largest;
}

static void check_means(void) {
    printf("the means over large surfaces (linear light, as levels; each over %u places):\n", PALETTE_TILES);
    for (uint32_t kind = 0u; kind < PALETTE_KINDS; ++kind) {
        const uint32_t first = SCENE_PALETTE + kind * PALETTE_TILES;
        const bool all = kind != PALETTE_FACADE && kind != PALETTE_WEATHER;
        double full[3];
        double means[VARIANTS][3];
        uint32_t texels = 0u;
        mean_colour(&full_frames[first], &lean_frames[V_LEAN][first], all, full, &texels);
        for (uint32_t variant = 0u; variant < VARIANTS; ++variant) {
            mean_colour(&lean_frames[variant][first], &lean_frames[V_LEAN][first], all, means[variant], &texels);
        }
        printf("  %-38s full (%.1f, %.1f, %.1f); step 5 %.2f apart; r7 (%.1f, %.1f, %.1f) %.2f apart; r7 aniso %.2f "
            "apart; no detail (_lean_spot) %.2f apart (%u texels)\n", palette_names[kind], full[0], full[1], full[2],
            mean_apart(means[V_STEP5], full), means[V_R7][0], means[V_R7][1], means[V_R7][2],
            mean_apart(means[V_R7], full), mean_apart(means[V_R7_ANISO], full), mean_apart(means[V_LEAN], full),
            texels);
        assert(texels >= 2000u * PALETTE_TILES);
        /* (Trilinear takes the level the full shader's footprint takes; aniso a finer one at a slant, its joints
           there unfaded, so its paving is darker far off: printed, not bounded.) */
        assert(mean_apart(means[V_R7], full) <= PALETTE_LEVELS);
    }
    (void)fflush(stdout);
}

/* Over a shimmer scene's frames, the texels drawn in all of them (apart from the clear colour in every frame of
   `masks`): the mean change of a channel from one frame to the next (levels), the share of texels that change by more
   than 8 levels (summed), and the mean change of 4 x 4 blocks' means (the blocks wholly drawn): detail a sub-pixel
   jitter moves changes texels but hardly a block's mean, where aliasing (moire, a pattern beating with the pixels)
   changes blocks too. */
#define SHIMMER_BLOCK 4u
static double block_change(const uint8_t *a, const uint8_t *b, const uint8_t *mask) {
    double sum = 0.0;
    uint32_t blocks = 0u;
    for (uint32_t by = 0u; by < PICTURE_SIZE; by += SHIMMER_BLOCK) {
        for (uint32_t bx = 0u; bx < PICTURE_SIZE; bx += SHIMMER_BLOCK) {
            bool whole = true;
            double mean_a[3] = {0.0, 0.0, 0.0};
            double mean_b[3] = {0.0, 0.0, 0.0};
            for (uint32_t y = by; y < by + SHIMMER_BLOCK; ++y) {
                for (uint32_t x = bx; x < bx + SHIMMER_BLOCK; ++x) {
                    const uint32_t index = y * PICTURE_SIZE + x;
                    whole = whole && mask[index] != 0u;
                    for (uint32_t channel = 0u; channel < 3u; ++channel) {
                        mean_a[channel] += a[index * 4u + channel];
                        mean_b[channel] += b[index * 4u + channel];
                    }
                }
            }
            if (!whole) {
                continue;
            }
            for (uint32_t channel = 0u; channel < 3u; ++channel) {
                sum += fabs(mean_a[channel] - mean_b[channel]) / (double)(SHIMMER_BLOCK * SHIMMER_BLOCK);
            }
            blocks += 1u;
        }
    }
    return blocks > 0u ? sum / (double)(blocks * 3u) : 0.0;
}

/* A shimmer measure of a run of JITTERS frames, the camera jittered a sub-pixel amount between them. */
typedef struct Shimmer {
    double change;   /* the mean change of a channel from frame to frame, levels */
    double flicker;  /* the share of texels changing by more than 8 levels (summed) from frame to frame */
    double blocks;   /* the mean change of 4 x 4 blocks' means from frame to frame: the coarser flicker, moire */
} Shimmer;

/* Over the texels the surface covers in every frame of `masks` (apart from `background` by more than 6 levels summed)
   and not next to one it doesn't (its edges left out). */
static Shimmer shimmer(uint8_t *const *frames, uint8_t *const *masks, const uint8_t *background) {
    static uint8_t drawn[PICTURE_SIZE * PICTURE_SIZE];
    static uint8_t mask[PICTURE_SIZE * PICTURE_SIZE];
    memset(drawn, 1, sizeof(drawn));
    for (uint32_t frame = 0u; frame < JITTERS; ++frame) {
        const uint8_t *m = masks[frame];
        for (uint32_t index = 0u; index < PICTURE_SIZE * PICTURE_SIZE; ++index) {
            int apart = 0;
            for (uint32_t channel = 0u; channel < 3u; ++channel) {
                apart += abs((int)m[index * 4u + channel] - (int)background[index * 4u + channel]);
            }
            drawn[index] = drawn[index] != 0u && apart > 6 ? 1u : 0u;
        }
    }
    for (uint32_t y = 0u; y < PICTURE_SIZE; ++y) {
        for (uint32_t x = 0u; x < PICTURE_SIZE; ++x) {
            bool inside = y > 0u && x > 0u && y + 1u < PICTURE_SIZE && x + 1u < PICTURE_SIZE;
            for (int dy = -1; inside && dy <= 1; ++dy) {
                for (int dx = -1; inside && dx <= 1; ++dx) {
                    inside = drawn[(uint32_t)((int)y + dy) * PICTURE_SIZE + (uint32_t)((int)x + dx)] != 0u;
                }
            }
            mask[y * PICTURE_SIZE + x] = inside ? 1u : 0u;
        }
    }
    Shimmer result;
    memset(&result, 0, sizeof(result));
    uint64_t changed = 0u;
    uint64_t counted = 0u;
    for (uint32_t frame = 0u; frame + 1u < JITTERS; ++frame) {
        const uint8_t *now = frames[frame];
        const uint8_t *next = frames[frame + 1u];
        const Difference d = difference_masked(now, next, mask);
        result.change += d.mean;
        result.blocks += block_change(now, next, mask);
        for (uint32_t index = 0u; index < PICTURE_SIZE * PICTURE_SIZE; ++index) {
            if (mask[index] == 0u) {
                continue;
            }
            int sum = 0;
            for (uint32_t channel = 0u; channel < 3u; ++channel) {
                const uint32_t at = index * 4u + channel;
                sum += abs((int)now[at] - (int)next[at]);
            }
            changed += sum > 8 ? 1u : 0u;
            counted += 1u;
        }
    }
    result.change /= (double)(JITTERS - 1u);
    result.blocks /= (double)(JITTERS - 1u);
    result.flicker = counted > 0u ? (double)changed / (double)counted : 0.0;
    return result;
}

static void check_shimmer(void) {
    printf("shimmer (%u frames a sub-pixel jitter apart, levels of 255: a texel's mean change from frame to frame and "
        "the share changing by more than 8 summed; a 4 x 4 block's mean change):\n", JITTERS);
    static const char *const names[VARIANTS + 1u] = {"_lean_spot", "step 5", "r7", "r7 aniso", "full"};
    static const uint32_t order[VARIANTS + 1u] = {VARIANTS, V_STEP5, V_R7, V_R7_ANISO, V_LEAN};
    for (uint32_t kind = 0u; kind < SHIMMER_KINDS; ++kind) {
        const uint32_t first = SCENE_SHIMMER + kind * JITTERS;
        Shimmer measures[VARIANTS + 1u];
        measures[VARIANTS] = shimmer(&full_frames[first], &full_frames[first], background_frames[kind]);
        for (uint32_t variant = 0u; variant < VARIANTS; ++variant) {
            measures[variant] = shimmer(&lean_frames[variant][first], &full_frames[first], background_frames[kind]);
        }
        printf("  %s (%u texels):\n", shimmer_names[kind], drawn_texels(full_frames[first]));
        for (uint32_t index = 0u; index <= VARIANTS; ++index) {
            const Shimmer *m = &measures[order[index]];
            printf("    %-10s change %.3f, %5.2f %% over 8; blocks %.3f\n", names[order[index]], m->change,
                100.0 * m->flicker, m->blocks);
        }
        if (kind != SHIMMER_PLAIN) {
            /* (The mips settle part of what the full shader's point samples don't: trilinear moves less, texel by
               texel and block by block.) */
            assert(measures[V_R7].change < measures[VARIANTS].change);
            assert(measures[V_R7].blocks < measures[VARIANTS].blocks);
        }
    }
    (void)fflush(stdout);
}

/* The bump Round 7 leaves out: v2's paving (x 0.05, bump 0.003, 2 cells a unit) in the full shader, with its bump
   against without, on Round 6's slab seen from the sun's mirror angle (dry and wet) and on the far plaza. */
static void check_bump(SmokeWindow *smoke) {
    printf("the bump the bake leaves out (the full shader, v2's paving with its bump 0.003 against 0):\n");
    for (uint32_t index = 0u; index < 3u; ++index) {
        R7Scene scene;
        if (index < 2u) {
            ground_scene(smoke, 4u, true, index == 0u ? 0.0f : 1.0f, 0.0f, &scene);
        } else {
            shimmer_scene(smoke, SHIMMER_PAVING, 0u, &scene);
        }
        const float detail[4] = {0.05f, 0.003f, 2.0f, 4.0f};
        memcpy(scene.batches[0].detail_parameters, detail, sizeof(detail));
        uint8_t *with = picture(smoke, &scene, false);
        scene.batches[0].detail_parameters[1] = 0.0f;
        uint8_t *without = picture(smoke, &scene, false);
        const Difference d = difference(with, without);
        uint32_t over = 0u;
        for (uint32_t texel = 0u; texel < PICTURE_SIZE * PICTURE_SIZE; ++texel) {
            int largest = 0;
            for (uint32_t channel = 0u; channel < 3u; ++channel) {
                const int c = abs((int)with[texel * 4u + channel] - (int)without[texel * 4u + channel]);
                largest = c > largest ? c : largest;
            }
            over += largest > 2 ? 1u : 0u;
        }
        static const char *const names[3] = {"slab, dry (the sun)", "slab, wet (the sun)", "far plaza, dry"};
        printf("  %-20s largest %d levels, mean %.3f, %u texels apart, %u by more than 2 levels (of %u drawn)\n",
            names[index], d.largest, d.mean, d.texels, over, drawn_texels(without));
        char file[64];
        (void)snprintf(file, sizeof(file), "bump-%u-with", index);
        dump(file, with);
        (void)snprintf(file, sizeof(file), "bump-%u-without", index);
        dump(file, without);
        free(with);
        free(without);
    }
    (void)fflush(stdout);
}

/* Round 7's reflection is _lean_spot's with eight samplers, byte for byte otherwise. */
static void check_reflection(void) {
    char path[1024];
    (void)snprintf(path, sizeof(path), "%s/production_model_lean_spot.frag.json", BTBH_GPU_SMOKE_SHADER_DIR);
    size_t base_size = 0u;
    char *base = (char *)SDL_LoadFile(path, &base_size);
    assert(base != NULL);
    (void)snprintf(path, sizeof(path), "%s/production_model_lean_spot_r7.frag.json", BTBH_GPU_SMOKE_SHADER_DIR);
    size_t size = 0u;
    char *text = (char *)SDL_LoadFile(path, &size);
    assert(text != NULL);
    printf("production_model_lean_spot_r7.frag.json: %.*s\n", (int)size, text);
    char *samplers = strstr(text, "\"samplers\": 8,");
    assert(samplers != NULL);
    samplers[strlen("\"samplers\": ")] = '7';
    assert(size == base_size && memcmp(text, base, size) == 0);
    printf("Round 7's reflection is _lean_spot's with 8 samplers in place of 7\n");
    (void)fflush(stdout);
    SDL_free(text);
    SDL_free(base);
}

/* ------------------------------------------------------------------------------------ the switch's other values */

typedef struct FolderCopy {
    const char *to;
    const char *skipped;
    uint32_t copied;
} FolderCopy;

static SDL_EnumerationResult SDLCALL copy_entry(void *user, const char *directory, const char *file) {
    FolderCopy *copy = (FolderCopy *)user;
    char from[1024];
    char to[1024];
    const size_t length = strlen(directory);
    const bool separated = length > 0u && (directory[length - 1u] == '/' || directory[length - 1u] == '\\');
    (void)snprintf(from, sizeof(from), separated ? "%s%s" : "%s/%s", directory, file);
    SDL_PathInfo info;
    if (!SDL_GetPathInfo(from, &info) || info.type != SDL_PATHTYPE_FILE ||
        strncmp(file, copy->skipped, strlen(copy->skipped)) == 0) {
        return SDL_ENUM_CONTINUE;
    }
    (void)snprintf(to, sizeof(to), "%s/%s", copy->to, file);
    assert(SDL_CopyFile(from, to));
    copy->copied += 1u;
    return SDL_ENUM_CONTINUE;
}

static SDL_EnumerationResult SDLCALL remove_entry(void *user, const char *directory, const char *file) {
    (void)user;
    char path[1024];
    const size_t length = strlen(directory);
    const bool separated = length > 0u && (directory[length - 1u] == '/' || directory[length - 1u] == '\\');
    (void)snprintf(path, sizeof(path), separated ? "%s%s" : "%s/%s", directory, file);
    (void)SDL_RemovePath(path);
    return SDL_ENUM_CONTINUE;
}

static void remove_folder(const char *path) {
    (void)SDL_EnumerateDirectory(path, remove_entry, NULL);
    (void)SDL_RemovePath(path);
}

/* One scene drawn lean on a window of its own with the switch at `value` (shaders from `directory`), twice: the
   picture, the file its lit pipelines were made with, what stdout said, and the bake's objects made. */
static uint8_t *draw_with_switch(BTBHGPUDevice *device, const char *value, const char *directory, uint32_t id,
    const char *expected_file, char **said, uint32_t *bake_objects) {
    set_switch(value);
    set_shader_dir(directory);
    SmokeWindow smoke = open_window(device, "BTBH lean r7 smoke: the switch");
    Capture capture = capture_begin();
    R7Scene scene;
    build_scene(&smoke, id, &scene);
    uint8_t *pixels = picture(&smoke, &scene, true);
    /* (A second frame says nothing more.) */
    free(picture(&smoke, &scene, true));
    *said = capture_end(&capture);
    char what[96];
    (void)snprintf(what, sizeof(what), "BTBH_GPU_DIAG_MODEL_FS=%s", value);
    for (char *c = what; *c != '\0'; ++c) {
        *c = (*c == '\r' || *c == '\n') ? ' ' : *c;
    }
    *bake_objects = expect_drawn_with(smoke.window, what, expected_file);
    close_window(&smoke);
    set_shader_dir(BTBH_GPU_SMOKE_SHADER_DIR);
    set_switch(NULL);
    return pixels;
}

static void check_switch_values(BTBHGPUDevice *device) {
    char *said = NULL;
    uint32_t bake_objects = 0u;
    const uint32_t paving = close_id(CLOSE_PAVING, 0u, 0u);
    /* A value that names no variant: an error line, and _lean_spot draws; no bake. */
    uint8_t *unknown = draw_with_switch(device, "lean_spot_r7_trilinear", BTBH_GPU_SMOKE_SHADER_DIR, paving,
        variant_files[V_LEAN], &said, &bake_objects);
    assert(count_lines_with(said, "BTBH_GPU_DIAG_MODEL_FS=lean_spot_r7_trilinear: error: no such variant") == 1u);
    assert(count_lines_with(said, " -> ") == 0u && count_lines_with(said, "baked the surface detail") == 0u);
    assert(bake_objects == 0u);
    SDL_free(said);
    expect_same_across_files("BTBH_GPU_DIAG_MODEL_FS=lean_spot_r7_trilinear against _lean_spot", unknown,
        lean_frames[V_LEAN][paving]);
    free(unknown);
    /* A btbh-env.txt line written with CRLF: Round 7. */
    uint8_t *crlf = draw_with_switch(device, "lean_spot_r7\r\n", BTBH_GPU_SMOKE_SHADER_DIR, paving,
        variant_files[V_R7], &said, &bake_objects);
    assert(count_lines_with(said, "BTBH_GPU_DIAG_MODEL_FS=lean_spot_r7: production_model_lean_spot.frag -> ") == 1u);
    assert(count_lines_with(said, "BTBH_GPU_DIAG_MODEL_FS=lean_spot_r7: baked the surface detail: ") == 1u);
    SDL_free(said);
    expect_same_across_files("BTBH_GPU_DIAG_MODEL_FS=lean_spot_r7 with CRLF against lean_spot_r7", crlf,
        lean_frames[V_R7][paving]);
    free(crlf);
    /* The variant's file missing (lean_spot_r7), then the bake's shader (lean_spot_r7_aniso; the switch says a line
       when what it does changes): an error line naming it, _lean_spot draws, no bake. */
    static const char *const missing_files[2] = {"production_model_lean_spot_r7.frag.", "production_detail_bake.frag."};
    static const char *const missing_values[2] = {"lean_spot_r7", "lean_spot_r7_aniso"};
    for (uint32_t index = 0u; index < 2u; ++index) {
        char copy_dir[1024];
        (void)snprintf(copy_dir, sizeof(copy_dir), "%s/../btbh_lean_r7_smoke_shaders", BTBH_GPU_SMOKE_SHADER_DIR);
        remove_folder(copy_dir);
        assert(SDL_CreateDirectory(copy_dir));
        FolderCopy copy = {copy_dir, missing_files[index], 0u};
        assert(SDL_EnumerateDirectory(BTBH_GPU_SMOKE_SHADER_DIR, copy_entry, &copy));
        printf("a shader folder without %s: %u files\n", missing_files[index], copy.copied);
        uint8_t *missing = draw_with_switch(device, missing_values[index], copy_dir, paving, variant_files[V_LEAN],
            &said, &bake_objects);
        char needle[128];
        (void)snprintf(needle, sizeof(needle), "error: %s%s is missing (build the shaders from diag/lean-round7)",
            missing_files[index], &SMOKE_SHADER_EXTENSION[1]);
        assert(count_lines_with(said, needle) == 1u);
        assert(count_lines_with(said, " -> ") == 0u && count_lines_with(said, "baked the surface detail") == 0u);
        assert(bake_objects == 0u);
        SDL_free(said);
        expect_same_across_files("BTBH_GPU_DIAG_MODEL_FS with a Round 7 file missing against _lean_spot", missing,
            lean_frames[V_LEAN][paving]);
        free(missing);
        remove_folder(copy_dir);
    }
    /* A lean frame with the sun's shadow on draws _lean, which no Round 7 variant replaces: said once, no bake. */
    set_switch("lean_spot_r7");
    SmokeWindow smoke = open_window(device, "BTBH lean r7 smoke: _lean");
    R7Scene scene;
    build_scene(&smoke, SCENE_GROUND_DRY, &scene);
    float projection[16];
    orthographic(8.0f, projection);
    float to_sun[3] = {to_sun_dusk[0], to_sun_dusk[1], to_sun_dusk[2]};
    normalize3(to_sun);
    const float sun_eye[3] = {to_sun[0] * 10.0f, to_sun[1] * 10.0f, to_sun[2] * 10.0f};
    const float origin[3] = {0.0f, 0.0f, 0.0f};
    const float world_up[3] = {0.0f, 1.0f, 0.0f};
    const SmokeCamera sun = look_at_up(sun_eye, origin, world_up, 1.0f, projection);
    memcpy(scene.lighting.directional_shadow_view_projection, sun.view_projection, sizeof(sun.view_projection));
    scene.lighting.directional_shadow_enabled = 1u;
    scene.lighting.directional_shadow_softness = 1.0f;
    scene.lighting.directional_shadow_filter = BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF;
    Capture capture = capture_begin();
    free(picture(&smoke, &scene, true));
    free(picture(&smoke, &scene, true));
    said = capture_end(&capture);
    bake_objects = expect_drawn_with(smoke.window, "BTBH_GPU_DIAG_MODEL_FS=lean_spot_r7 with the sun's shadow on",
        "production_model_lean.frag");
    assert(count_lines_with(said, "which no Round 7 variant replaces") == 1u);
    assert(count_lines_with(said, "baked the surface detail") == 0u && bake_objects == 0u);
    SDL_free(said);
    close_window(&smoke);
    set_switch(NULL);
}

/* A lean prewarm (into a render target) on a fresh window: the objects it made and what stdout said. */
static uint32_t prewarm(SmokeWindow *smoke, const R7Scene *scene, char **said) {
    BTBHGPUScenePost post = scene->post;
    post.flags |= (uint8_t)BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS;
    Capture capture = capture_begin();
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_prewarm_render_to_target(
        smoke->window,
        smoke->picture,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT, PICTURE_SIZE, PICTURE_SIZE, &scene->lighting, &post, scene->batches, scene->count,
        &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "prewarm: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    *said = capture_end(&capture);
    return report.prewarm_created_count;
}

/* A lean prewarm with Round 7 bakes (it makes the bake's objects more than one with the switch unset); the frames
   after it bake nothing more and make none of the bake's objects, and draw Round 7's frame. */
static void check_prewarm(BTBHGPUDevice *device) {
    const uint32_t id = close_id(CLOSE_GLASS, 0u, 0u);
    R7Scene scene;
    char *said = NULL;
    set_switch(NULL);
    SmokeWindow plain = open_window(device, "BTBH lean r7 smoke: prewarm unset");
    build_scene(&plain, id, &scene);
    const uint32_t plain_made = prewarm(&plain, &scene, &said);
    assert(count_lines_with(said, "baked the surface detail") == 0u);
    SDL_free(said);
    close_window(&plain);
    set_switch("lean_spot_r7");
    SmokeWindow smoke = open_window(device, "BTBH lean r7 smoke: prewarm");
    build_scene(&smoke, id, &scene);
    const uint32_t made = prewarm(&smoke, &scene, &said);
    const uint32_t prewarm_bakes = count_lines_with(said, "baked the surface detail");
    SDL_free(said);
    static LazyLog lazy;
    lazy_take(smoke.window, &lazy);
    Capture capture = capture_begin();
    uint8_t *frame = picture(&smoke, &scene, true);
    free(picture(&smoke, &scene, true));
    char *frame_said = capture_end(&capture);
    lazy_take(smoke.window, &lazy);
    printf("prewarm: lean_spot_r7's made %u objects (the switch unset %u) and said %u bake lines; the two frames after "
        "it said %u bake lines and made %u objects, %u of them the bake's\n", made, plain_made, prewarm_bakes,
        count_lines_with(frame_said, "baked the surface detail"), lazy.count, lazy_bake_objects(&lazy));
    (void)fflush(stdout);
    assert(prewarm_bakes == 1u && made > plain_made);
    assert(count_lines_with(frame_said, "baked the surface detail") == 0u && lazy_bake_objects(&lazy) == 0u);
    expect_same_across_files("the frame after the prewarm against r7's", frame, lean_frames[V_R7][id]);
    free(frame);
    SDL_free(frame_said);
    close_window(&smoke);
    set_switch(NULL);
}

int main(void) {
    set_shader_dir(BTBH_GPU_SMOKE_SHADER_DIR);
    for (int index = 0; index < 11; ++index) {
        if (!SDL_GetPathInfo(shader_paths[index], NULL)) {
            fprintf(stderr, "skipped: no shader %s\n", shader_paths[index]);
            return SMOKE_SKIP;
        }
    }
    static const char *const needed[3] = {
        "production_model_lean_spot_r6_5.frag", "production_model_lean_spot_r7.frag", "production_detail_bake.frag",
    };
    for (uint32_t index = 0u; index < 3u; ++index) {
        char path[1024];
        (void)snprintf(path, sizeof(path), "%s/%s%s", BTBH_GPU_SMOKE_SHADER_DIR, needed[index], SMOKE_SHADER_EXTENSION);
        if (!SDL_GetPathInfo(path, NULL)) {
            fprintf(stderr, "skipped: no shader %s\n", path);
            return SMOKE_SKIP;
        }
    }
    /* (Unbuffered: a failed assert keeps the lines before it.) */
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    (void)SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    (void)SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_SCENE_LEAN");
    (void)SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_SCENE_SHADOW_PCF");
    set_switch(NULL);
    const BTBHGPUDeviceDescriptor device_descriptor = {
        .backend = SMOKE_BACKEND,
        .required_features = BTBH_GPU_REQUIRED_FEATURES,
        .debug_mode = 1,
    };
    BTBHGPUDeviceReport device_report;
    memset(&device_report, 0, sizeof(device_report));
    BTBHGPUDevice *device = btbh_gpu_device_create(&device_descriptor, &device_report);
    if (device == NULL) {
        fprintf(stderr, "skipped: no device (%s)\n", device_report.message);
        return SMOKE_SKIP;
    }

    check_reflection();
    for (uint32_t variant = 0u; variant < VARIANTS; ++variant) {
        draw_variant(device, variant);
    }
    printf("the bake: %.2f ms (r7 window), %.2f ms (r7 aniso window)\n", bake_milliseconds[V_R7],
        bake_milliseconds[V_R7_ANISO]);
    for (uint32_t id = 0u; id < SCENE_COUNT; ++id) {
        char name[64];
        char file[96];
        for (uint32_t variant = 0u; variant < VARIANTS; ++variant) {
            (void)snprintf(file, sizeof(file), "%s-v%u", scene_name(id, name), variant);
            dump(file, lean_frames[variant][id]);
        }
        (void)snprintf(file, sizeof(file), "%s-full", scene_name(id, name));
        dump(file, full_frames[id]);
    }
    check_unchanged();
    check_close();
    check_means();
    check_shimmer();
    {
        SmokeWindow smoke = open_window(device, "BTBH lean r7 smoke: bump");
        check_bump(&smoke);
        close_window(&smoke);
    }
    check_switch_values(device);
    check_prewarm(device);

    for (uint32_t id = 0u; id < SCENE_COUNT; ++id) {
        for (uint32_t variant = 0u; variant < VARIANTS; ++variant) {
            free(lean_frames[variant][id]);
        }
        free(full_frames[id]);
    }
    for (uint32_t kind = 0u; kind < SHIMMER_KINDS; ++kind) {
        free(background_frames[kind]);
    }
    btbh_gpu_device_shutdown(device);
    btbh_gpu_device_destroy(device);
    printf("lean r7 smoke passed\n");
    return 0;
}
