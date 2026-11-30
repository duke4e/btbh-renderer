/* DIAGNOSTIC (branch diag/lean-round6, RFC 0022's Round 6, not for release): the six Round 6 variants of the lean
 * tier's production_model_lean_spot.frag, production_model_lean_spot_r6_1.frag to _6 (production_model.frag.hlsl's
 * BTBH_LEAN_R6 1-6), which BTBH_GPU_DIAG_MODEL_FS=lean_spot_r6_<n> swaps in for every _lean_spot pipeline. Each variant
 * draws on a window of its own (the switch set with SDL_SetEnvironmentVariable before it; the first, unset, is
 * _lean_spot itself), every frame a lean (f) frame with one target (the sun's shadow off, the spot's own map on with
 * its share, nothing in that map), a 128 x 128 render into a target, read back.
 *
 * - The switch: each variant's window draws its lit batches with its file alone (the lazy creation log), and stdout
 *   has one "production_model_lean_spot.frag -> <path>" line naming it (none unset). A value that names no variant
 *   says so and draws _lean_spot; a value with a trailing CR and LF draws its variant; a variant whose file is missing
 *   (a copy of the shader folder without it) says so and draws _lean_spot; a lean frame drawn with _lean says once that
 *   no variant replaces it.
 * - Step 1, the L2 ambient: in frames where only the ambient lights (the sun, fill and spot at 0, the SH with L0, L1
 *   and L2), a cube face on at six normals within KEPT_LEVELS of the full shader's diffuse SH ambient (its frame at
 *   roughness 0 with the procedural sky at 0, so its reflection is 0) and of the CPU's L2 irradiance at the normal as a
 *   flat ambient; _lean_spot's L1 differs from the full shader there (the check can tell).
 * - Step 2, an L1 SH reflection: on a rough cube (roughness 1, the SH's L2 at 0, the sky at 0) seen at an angle, at
 *   occlusion 1 and 0.5, within KEPT_LEVELS of the full shader, whose reflection there is the SH's at the reflection
 *   times the specular occlusion; step 1 (no reflection) differs from it. On a smooth metal cube the reflection shows:
 *   brighter than step 1 by REFLECTION_LEVELS in most of it.
 * - Step 3, the wetness: level ground (pattern 1 with no grain, so the full shader draws only its wetness too) within
 *   WET_LEVELS of the full shader, wet and dry; ground and paving (pattern 4) wet against dry: darker everywhere under
 *   the ambient alone, and under the sun a highlight that stands further above the surface (glossier); a pattern-7
 *   wall darker wet; dry, step 3's frames are step 2's to the byte.
 * - Step 4, the rain's ripples: with surface_wetness.z (BTBHGPUSceneLighting.rain) on wet ground, apart from step 3 on
 *   ground and paving and within WET_LEVELS of the full shader on the ground; without rain, or with rain on dry ground,
 *   step 3's frames to the byte.
 * - Step 5, step 3 and the surface detail's palette (no ripples): over large surfaces of each pattern without its
 *   bump (ground, grass, paving at two cell sizes, glass on a wall and on a roof, a facade and the facade's weather),
 *   each at PALETTE_TILES places, step 5's mean colour within PALETTE_LEVELS of the full shader's, grain and all,
 *   where step 3's is apart on the paving and the glass. The means are taken in linear light: the frames use PBR
 *   Neutral, which only subtracts 0.04 in the range they keep to, and each level is decoded first, so the grain's
 *   spread doesn't bend the mean through the tone map's curve. Level glass and the facade's weather (no grain) are the
 *   full shader's texel for texel. Without a pattern, or with the ground's (its mean is 1), step 3's frames to the
 *   byte; in the rain, its wet frames to the byte.
 * - Step 6, step 5 and the street lamps: at night with three lamps over dry and wet ground, within WET_LEVELS of the
 *   full shader, brighter than step 5 under them; with no lamp, step 5's frames to the byte.
 * - Resources: each variant's reflection (.json) is _lean_spot's, byte for byte (the same samplers and uniform
 *   buffers).
 *
 * BTBH_LEAN_R6_SMOKE_DUMP=<dir> writes the pictures as PNGs. It needs a GPU and the production shaders; with no device
 * or no Round 6 file it is skipped (77). Across two files, Vulkan draws the same light to the byte; Metal's fast math
 * may differ by a level (as the lean smoke allows). */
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
/* The largest difference of a channel, in 8-bit levels, where two frames draw the same light. */
#define KEPT_LEVELS 1
/* The wet ground against the full shader (its wetness the same code, the rest of the frame the same light). */
#define WET_LEVELS 2
/* The smooth metal's reflection: step 2 brighter than step 1 by at least this (summed over the channels). */
#define REFLECTION_LEVELS 24
/* A surface's mean colour (a channel, in levels) against the full shader's, its grain averaged out. */
#define PALETTE_LEVELS 3.0
/* Each step-5 surface is drawn at this many places, 200 units apart, and its mean taken over all of them. */
#define PALETTE_TILES 4u
#define MAX_BATCHES 4u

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

/* Variant 0 is _lean_spot itself (the switch unset), 1-4 the Round 6 steps. */
#define VARIANTS 7u
static const char *const variant_values[VARIANTS] = {
    NULL, "lean_spot_r6_1", "lean_spot_r6_2", "lean_spot_r6_3", "lean_spot_r6_4", "lean_spot_r6_5", "lean_spot_r6_6",
};
static const char *const variant_files[VARIANTS] = {
    "production_model_lean_spot.frag",
    "production_model_lean_spot_r6_1.frag",
    "production_model_lean_spot_r6_2.frag",
    "production_model_lean_spot_r6_3.frag",
    "production_model_lean_spot_r6_4.frag",
    "production_model_lean_spot_r6_5.frag",
    "production_model_lean_spot_r6_6.frag",
};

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

/* A camera at `eye` looking at `centre` with `world_up` up: a perspective one of `fov_y` radians, or `projection` when
   given. */
static SmokeCamera look_at_up(
    const float eye[3],
    const float centre[3],
    const float world_up[3],
    float fov_y,
    const float projection[16]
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
    const float far_plane = 50.0f;
    const float h = 1.0f / tanf(0.5f * fov_y);
    const float r = far_plane / (near_plane - far_plane);
    const float perspective[16] = {
        h, 0.0f, 0.0f, 0.0f,
        0.0f, h, 0.0f, 0.0f,
        0.0f, 0.0f, r, -1.0f,
        0.0f, 0.0f, r * near_plane, 0.0f,
    };
    multiply(projection != NULL ? projection : perspective, view, camera.view_projection);
    memcpy(camera.right, side, sizeof(side));
    memcpy(camera.up, up, sizeof(up));
    memcpy(camera.position, eye, sizeof(camera.position));
    return camera;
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

/* (f)'s lighting: a flat ambient (no image-based light), the sun from to_sun_dusk at `sun_energy` without its shadow,
   and Be The Bullet Hell v2's kaiju shadow: the spot's own orthographic map along the sun, 4 x 4 units round a point
   above the origin, the occluder taking 0.8 of the sun where it shadows (sun only, orthographic), no spot light. No
   batch here is drawn into that map, so it shadows nothing: the frame picks _lean_spot (or its Round 6 variant) and
   draws the light the full shader draws. */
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

/* The first nine SH coefficients (rgb each): L0, L1 (y, z, x) and L2 (the lean smoke's). */
static const float sh_l2[9][3] = {
    {0.9f, 0.8f, 0.7f}, {0.3f, 0.2f, 0.1f}, {-0.2f, 0.1f, 0.25f}, {0.15f, -0.1f, 0.05f},
    {0.2f, -0.3f, 0.4f}, {-0.1f, 0.2f, 0.1f}, {0.3f, 0.1f, -0.2f}, {0.05f, 0.15f, 0.2f}, {-0.25f, 0.1f, 0.3f},
};

/* The image-based ambient from `sh` (its first `coefficients` of nine; the rest 0), the procedural sky at 0. */
static void ibl(BTBHGPUSceneLighting *lighting, uint32_t coefficients) {
    lighting->ibl_enabled = 1u;
    memset(lighting->irradiance_sh, 0, sizeof(lighting->irradiance_sh));
    memcpy(lighting->irradiance_sh, sh_l2, (size_t)coefficients * 3u * sizeof(float));
}

/* The CPU's L2 irradiance at `n` (evaluate_irradiance_sh's basis), clamped at 0. */
static void cpu_l2(const float n[3], float out[3]) {
    const float x = n[0];
    const float y = n[1];
    const float z = n[2];
    const float basis[9] = {
        0.2820948f, 0.48860252f * y, 0.48860252f * z, 0.48860252f * x, 1.0925485f * x * y, 1.0925485f * y * z,
        0.31539157f * (3.0f * z * z - 1.0f), 1.0925485f * x * z, 0.54627424f * (x * x - y * y),
    };
    for (uint32_t channel = 0u; channel < 3u; ++channel) {
        float sum = 0.0f;
        for (uint32_t index = 0u; index < 9u; ++index) {
            sum += sh_l2[index][channel] * basis[index];
        }
        out[channel] = sum > 0.0f ? sum : 0.0f;
    }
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

/* A scene: one instance a batch (16 floats of transform, column-major, then colour and custom), its batches' scene
   and sun-map visibility, the camera, the lighting and the post. */
typedef struct R6Scene {
    SmokeCamera camera;
    float instances[MAX_BATCHES][24];
    BTBHGPUSceneGeometryBatch batches[MAX_BATCHES];
    uint8_t scene_visibility[MAX_BATCHES];
    uint8_t shadow_visibility[MAX_BATCHES];
    uint32_t count;
    BTBHGPUSceneLighting lighting;
    BTBHGPUScenePost post;
} R6Scene;

static void scene_begin(R6Scene *scene, const SmokeCamera *camera, const BTBHGPUSceneLighting *lighting) {
    memset(scene, 0, sizeof(*scene));
    scene->camera = *camera;
    scene->lighting = *lighting;
    scene->post = base_post();
}

/* A cube (the window's) at (x, y, z), scaled (sx, sy, sz), of `colour`: lit, white, roughness 0.6, out of the
   kaiju's map. */
static uint32_t scene_add(R6Scene *scene, BTBHGPUCustomMesh *cube, float x, float y, float z, float sx, float sy,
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

/* The scene rendered into the window's picture target, lean (the post's bit) or with the full shaders, read back. */
static uint8_t *picture(SmokeWindow *smoke, const R6Scene *scene, bool lean) {
    BTBHGPUScenePost post = scene->post;
    if (lean) {
        post.flags |= (uint8_t)BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS;
    }
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = btbh_gpu_window_scene_render_to_target(
        smoke->window,
        smoke->picture,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT,
        PICTURE_SIZE,
        PICTURE_SIZE,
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
    return read_texture(smoke->window, smoke->picture);
}

static void dump(const char *name, const uint8_t *pixels) {
    const char *directory = SDL_getenv("BTBH_LEAN_R6_SMOKE_DUMP");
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

static Difference difference(const uint8_t *a, const uint8_t *b) {
    Difference result;
    memset(&result, 0, sizeof(result));
    uint64_t sum = 0u;
    const uint32_t texels = PICTURE_SIZE * PICTURE_SIZE;
    for (uint32_t index = 0u; index < texels; ++index) {
        bool differs = false;
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            const int d = abs((int)a[index * 4u + channel] - (int)b[index * 4u + channel]);
            sum += (uint64_t)d;
            result.largest = d > result.largest ? d : result.largest;
            differs = differs || d != 0;
        }
        result.texels += differs ? 1u : 0u;
    }
    result.mean = (double)sum / (double)(texels * 3u);
    return result;
}

/* Asserts `a` within `levels` of `b`, and prints it. */
static Difference expect_close(const char *what, const uint8_t *a, const uint8_t *b, int levels) {
    const Difference d = difference(a, b);
    printf("%s: largest %d, mean %.5f levels, %u texels differ (at most %d)\n", what, d.largest, d.mean, d.texels,
        levels);
    (void)fflush(stdout);
    assert(d.largest <= levels);
    return d;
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

/* Texels where `b` is brighter than `a` by more than `levels` (summed over the channels), and where it is darker by
   more than that. */
static void brighter_darker(const uint8_t *a, const uint8_t *b, int levels, uint32_t *brighter, uint32_t *darker) {
    *brighter = 0u;
    *darker = 0u;
    for (uint32_t index = 0u; index < PICTURE_SIZE * PICTURE_SIZE; ++index) {
        int sa = 0;
        int sb = 0;
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            sa += a[index * 4u + channel];
            sb += b[index * 4u + channel];
        }
        *brighter += sb > sa + levels ? 1u : 0u;
        *darker += sb < sa - levels ? 1u : 0u;
    }
}

/* The brightest texel (summed over the channels). */
static int brightest(const uint8_t *pixels) {
    int best = 0;
    for (uint32_t index = 0u; index < PICTURE_SIZE * PICTURE_SIZE; ++index) {
        const int sum = pixels[index * 4u] + pixels[index * 4u + 1u] + pixels[index * 4u + 2u];
        best = sum > best ? sum : best;
    }
    return best;
}

/* The median texel (summed over the channels) of those the scene drew (apart from the corner texel's clear colour by
   more than 6 levels). */
static int median_drawn(const uint8_t *pixels) {
    static uint32_t histogram[766];
    memset(histogram, 0, sizeof(histogram));
    const int background = pixels[0] + pixels[1] + pixels[2];
    uint32_t count = 0u;
    for (uint32_t index = 0u; index < PICTURE_SIZE * PICTURE_SIZE; ++index) {
        const int sum = pixels[index * 4u] + pixels[index * 4u + 1u] + pixels[index * 4u + 2u];
        if (abs(sum - background) > 6) {
            histogram[sum] += 1u;
            count += 1u;
        }
    }
    uint32_t seen = 0u;
    for (int sum = 0; sum < 766; ++sum) {
        seen += histogram[sum];
        if (count > 0u && seen * 2u >= count) {
            return sum;
        }
    }
    return 0;
}

/* Texels brighter than the clear colour (the corner texel, after the post) by more than 24 levels (summed). */
static uint32_t lit_texels(const uint8_t *pixels) {
    const int background = pixels[0] + pixels[1] + pixels[2];
    uint32_t count = 0u;
    for (uint32_t index = 0u; index < PICTURE_SIZE * PICTURE_SIZE; ++index) {
        const int sum = pixels[index * 4u] + pixels[index * 4u + 1u] + pixels[index * 4u + 2u];
        count += sum > background + 24 ? 1u : 0u;
    }
    return count;
}

/* Texels apart from the clear colour (the corner texel, after the post) by more than 6 levels (summed): what the
   scene drew, however dim. */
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
    (void)snprintf(capture.path, sizeof(capture.path), "%s/../btbh_lean_r6_smoke_stdout.txt",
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

#define LAZY_CAPACITY 512u
typedef struct LazyPipelines {
    BTBHGPULazyCreationEntry entries[LAZY_CAPACITY];
    uint32_t count;
} LazyPipelines;

/* The graphics pipelines the window's log recorded since its last report (taken: the log forgets them). */
static void lazy_take(BTBHGPUWindow *window, LazyPipelines *out) {
    static BTBHGPULazyCreationEntry entries[BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY];
    out->count = 0u;
    uint32_t count = 0u;
    do {
        assert(btbh_gpu_window_lazy_creation_report(window, entries, BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY, &count) ==
            BTBH_GPU_OK);
        for (uint32_t index = 0u; index < count; ++index) {
            if (entries[index].kind == BTBH_GPU_LAZY_CREATION_GRAPHICS_PIPELINE && out->count < LAZY_CAPACITY) {
                out->entries[out->count] = entries[index];
                out->count += 1u;
            }
        }
    } while (count == BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY);
}

static uint32_t lazy_named(const LazyPipelines *lazy, const char *needle) {
    uint32_t found = 0u;
    for (uint32_t index = 0u; index < lazy->count; ++index) {
        found += strstr(lazy->entries[index].name, needle) != NULL ? 1u : 0u;
    }
    return found;
}

/* The window's lit pipelines since its last report were all made with `expected` (a variant's file or _lean_spot's):
   none with another variant's, another lean file or a full lit file. */
static void expect_drawn_with(BTBHGPUWindow *window, const char *what, const char *expected) {
    static LazyPipelines lazy;
    lazy_take(window, &lazy);
    /* Every lit scene file: the variants, the other lean files, the full ones (by their names' stems). */
    static const char *const others_named[] = {
        "production_model_lean.frag", "production_model_lean_unshadowed.frag", "production_model.frag",
        "production_model_2d_shadows", "production_model_unshadowed", "production_model_rc", "production_model_cover",
    };
    uint32_t others = 0u;
    for (uint32_t index = 0u; index < VARIANTS; ++index) {
        others += strcmp(variant_files[index], expected) != 0 ? lazy_named(&lazy, variant_files[index]) : 0u;
    }
    for (uint32_t index = 0u; index < sizeof(others_named) / sizeof(others_named[0]); ++index) {
        others += strcmp(others_named[index], expected) != 0 ? lazy_named(&lazy, others_named[index]) : 0u;
    }
    const uint32_t found = lazy_named(&lazy, expected);
    printf("%s: the lazy creation log names %u of the %u pipelines made %s's, %u another lit file's\n", what, found,
        lazy.count, expected, others);
    (void)fflush(stdout);
    assert(found > 0u && others == 0u);
}

/* ------------------------------------------------------------------------------------ the scenes */

static const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
static const float slate[4] = {0.6f, 0.65f, 0.7f, 1.0f};
static const float stone[4] = {0.75f, 0.7f, 0.62f, 1.0f};

static const float face_normals[6][3] = {
    {1.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, {0.0f, 0.0f, 1.0f},
    {0.0f, 0.0f, -1.0f},
};
/* Two cameras that see three faces of a cube each, at an angle: from above and from below. */
static const float corner_eyes[2][3] = {{5.0f, 4.0f, 6.5f}, {-6.0f, -4.5f, -5.0f}};

enum {
    /* Step 1: a cube face on at the six normals, the SH with L2 (only the ambient lights), roughness 0, the sky 0. */
    SCENE_AMBIENT = 0,
    /* The same with the CPU's L2 irradiance at the face's normal as a flat ambient. */
    SCENE_AMBIENT_FLAT = SCENE_AMBIENT + 6,
    /* Step 2: a rough cube (roughness 1), the SH's L0 and L1, from the two corners, occlusion 1 then 0.5. */
    SCENE_ROUGH = SCENE_AMBIENT_FLAT + 6,
    /* A smooth metal cube (roughness 0.05), from the two corners. */
    SCENE_SMOOTH = SCENE_ROUGH + 4,
    /* Step 3 and 4 (the flat ambient; the sun on, at the ground's mirror angle, or off): */
    SCENE_GROUND_DRY = SCENE_SMOOTH + 2,  /* pattern 1 without grain, dry, the sun on */
    SCENE_GROUND_WET,                     /* wet */
    SCENE_GROUND_DRY_DARK,                /* dry, the sun off */
    SCENE_GROUND_WET_DARK,                /* wet, the sun off */
    SCENE_PAVING_DRY,                     /* pattern 4, dry, the sun on */
    SCENE_PAVING_WET,
    SCENE_PAVING_DRY_DARK,
    SCENE_PAVING_WET_DARK,
    SCENE_WALL_DRY,                       /* a pattern-7 block, dry, the sun on */
    SCENE_WALL_WET,
    SCENE_GROUND_RAIN,                    /* the ground wet, in the rain */
    SCENE_PAVING_RAIN,                    /* the paving wet, in the rain */
    SCENE_GROUND_DRY_RAIN,                /* the ground dry, in the rain */
    /* Step 5: each of the PALETTE kinds below at PALETTE_TILES places (scene SCENE_PALETTE + kind x PALETTE_TILES +
       place). */
    SCENE_PALETTE,
    /* Step 6: night, three street lamps over the ground (pattern 1 without grain), dry and wet. */
    SCENE_LAMPS_DRY = SCENE_PALETTE + 8u * PALETTE_TILES,
    SCENE_LAMPS_WET,
    SCENE_COUNT
};

/* Step 5's surfaces (each pattern without its bump, the sun on, the flat ambient; seen across a large surface). */
enum {
    PALETTE_GROUND = 0,      /* pattern 1, x 0.2 */
    PALETTE_GRASS,           /* pattern 2, x 0.3 */
    PALETTE_PAVING,          /* pattern 4, x 0.2, 0.5 cells a unit (near: wide joints) */
    PALETTE_PAVING_SMALL,    /* pattern 4, x 0.2, 2 cells a unit (the joints fading out far off) */
    PALETTE_GLASS,           /* pattern 5 on a wall, 1 pane a unit */
    PALETTE_GLASS_ROOF,      /* pattern 5 on level glass (no panes) */
    PALETTE_FACADE,          /* pattern 3 on a block, x 0.2 */
    PALETTE_WEATHER,         /* pattern 7 on a block */
    PALETTE_KINDS
};

static uint32_t palette_kind(uint32_t id) {
    return (id - SCENE_PALETTE) / PALETTE_TILES;
}

/* Whether a scene is also drawn by the full shaders. */
static bool scene_has_full(uint32_t id) {
    return (id >= SCENE_AMBIENT && id < SCENE_AMBIENT + 6u) || (id >= SCENE_ROUGH && id < SCENE_ROUGH + 4u) ||
        id == SCENE_GROUND_DRY || id == SCENE_GROUND_WET || id == SCENE_GROUND_RAIN || id >= SCENE_PALETTE;
}

/* Whether a step-5 scene's surface fills the picture (a slab or a wall), or stands on the clear colour (a block). */
static bool scene_fills(uint32_t id) {
    return palette_kind(id) != PALETTE_FACADE && palette_kind(id) != PALETTE_WEATHER;
}

/* Step 5's surfaces: a 40 x 40 slab seen across from 7 units up (its near pixels a twentieth of a unit, its far ones
   half a unit along the view), a 40 x 16 wall seen at an angle, or a block; the sun on, the flat ambient; the
   pattern's bump (detail_parameters.y) 0, so the full shader's normal is the lean one's and only its albedo differs;
   each at its place, the scene moved (x, z) by (200, 130) units a place. */
static void palette_scene(const SmokeWindow *smoke, uint32_t id, R6Scene *scene) {
    const uint32_t kind = palette_kind(id);
    const float dx = 200.0f * (float)((id - SCENE_PALETTE) % PALETTE_TILES);
    const float dz = 130.0f * (float)((id - SCENE_PALETTE) % PALETTE_TILES);
    /* (Bright enough that the joints and frames stay out of PBR Neutral's toe, dim enough that the lit tops stay
       under its shoulder: in between it only subtracts 0.04, so a mean of the output is the mean of the light.) */
    /* (The wall faces away from the sun's height: more ambient there, so its frames stay out of the toe.) */
    BTBHGPUSceneLighting lighting = f_lighting(1.0f, kind == PALETTE_GLASS ? 1.0f : 0.35f);
    uint32_t surface = 0u;
    if (kind == PALETTE_GLASS) {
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
    default: detail[3] = (float)BTBH_GPU_SCENE_DETAIL_FACADE_WEATHER; break;
    }
}

static void ground_scene(const SmokeWindow *smoke, uint32_t pattern, bool sun, float wetness, float rain,
    R6Scene *scene);

/* Step 6's night: the ground (pattern 1 without grain) under three street lamps, the sun off, a dim flat ambient. */
static void lamps_scene(const SmokeWindow *smoke, float wetness, R6Scene *scene) {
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

/* A slab of ground, 8 x 8, its top at y = 0, with `pattern` (1 without grain: the full shader draws its wetness
   alone; 4 with its slabs), seen from the sun's mirror angle (its highlight in the middle). */
static void ground_scene(const SmokeWindow *smoke, uint32_t pattern, bool sun, float wetness, float rain,
    R6Scene *scene) {
    float to_sun[3] = {to_sun_dusk[0], to_sun_dusk[1], to_sun_dusk[2]};
    normalize3(to_sun);
    const float eye[3] = {-to_sun[0] * 7.0f, to_sun[1] * 7.0f, -to_sun[2] * 7.0f};
    const float centre[3] = {0.0f, 0.0f, 0.0f};
    const SmokeCamera camera = look_at(eye, centre, 0.8f);
    /* (Dim enough that the tone map keeps the wet ground's highlight apart from the dry ground's light.) */
    BTBHGPUSceneLighting lighting = f_lighting(sun ? 0.8f : 0.0f, sun ? 0.25f : 0.6f);
    lighting.surface_wetness = wetness;
    lighting.rain = rain;
    scene_begin(scene, &camera, &lighting);
    const uint32_t slab = scene_add(scene, smoke->cube, 0.0f, -0.05f, 0.0f, 8.0f, 0.1f, 8.0f, pattern == 4u ? stone :
        slate);
    BTBHGPUSceneGeometryBatch *batch = &scene->batches[slab];
    batch->surface_time = 1.25f;
    if (pattern == 1u) {
        batch->detail_parameters[0] = 0.0f;
        batch->detail_parameters[1] = 0.0f;
        batch->detail_parameters[2] = 2.0f;
        batch->detail_parameters[3] = (float)BTBH_GPU_SCENE_DETAIL_GROUND;
    } else {
        batch->detail_parameters[0] = 0.2f;
        batch->detail_parameters[1] = 0.05f;
        batch->detail_parameters[2] = 2.0f;
        batch->detail_parameters[3] = (float)BTBH_GPU_SCENE_DETAIL_PAVING;
    }
}

static void build_scene(const SmokeWindow *smoke, uint32_t id, R6Scene *scene) {
    const float centre[3] = {0.0f, 0.0f, 0.0f};
    if (id < SCENE_ROUGH) {
        const bool flat = id >= SCENE_AMBIENT_FLAT;
        const float *n = face_normals[flat ? id - SCENE_AMBIENT_FLAT : id - SCENE_AMBIENT];
        const float eye[3] = {n[0] * 9.0f, n[1] * 9.0f, n[2] * 9.0f};
        const float up_y[3] = {0.0f, 1.0f, 0.0f};
        const float up_z[3] = {0.0f, 0.0f, 1.0f};
        const SmokeCamera camera = look_at_up(eye, centre, fabsf(n[1]) > 0.5f ? up_z : up_y, 0.5f, NULL);
        BTBHGPUSceneLighting lighting = f_lighting(0.0f, 0.9f);
        if (flat) {
            float colour[3];
            cpu_l2(n, colour);
            lighting.ambient_red = colour[0];
            lighting.ambient_green = colour[1];
            lighting.ambient_blue = colour[2];
        } else {
            ibl(&lighting, 9u);
        }
        scene_begin(scene, &camera, &lighting);
        const uint32_t cube = scene_add(scene, smoke->cube, 0.0f, 0.0f, 0.0f, 3.0f, 3.0f, 3.0f, white);
        scene->batches[cube].roughness = 0.0f;
        return;
    }
    if (id < SCENE_GROUND_DRY) {
        const bool smooth = id >= SCENE_SMOOTH;
        const uint32_t which = smooth ? id - SCENE_SMOOTH : (id - SCENE_ROUGH) % 2u;
        const SmokeCamera camera = look_at(corner_eyes[which], centre, 0.7f);
        BTBHGPUSceneLighting lighting = f_lighting(0.0f, 0.9f);
        ibl(&lighting, 4u);
        scene_begin(scene, &camera, &lighting);
        const uint32_t cube = scene_add(scene, smoke->cube, 0.0f, 0.0f, 0.0f, 3.0f, 3.0f, 3.0f, white);
        if (smooth) {
            scene->batches[cube].roughness = 0.05f;
            scene->batches[cube].metalness = 1.0f;
        } else {
            scene->batches[cube].roughness = 1.0f;
            scene->batches[cube].occlusion = id - SCENE_ROUGH >= 2u ? 0.5f : 1.0f;
        }
        return;
    }
    switch (id) {
    case SCENE_GROUND_DRY: ground_scene(smoke, 1u, true, 0.0f, 0.0f, scene); return;
    case SCENE_GROUND_WET: ground_scene(smoke, 1u, true, 1.0f, 0.0f, scene); return;
    case SCENE_GROUND_DRY_DARK: ground_scene(smoke, 1u, false, 0.0f, 0.0f, scene); return;
    case SCENE_GROUND_WET_DARK: ground_scene(smoke, 1u, false, 1.0f, 0.0f, scene); return;
    case SCENE_PAVING_DRY: ground_scene(smoke, 4u, true, 0.0f, 0.0f, scene); return;
    case SCENE_PAVING_WET: ground_scene(smoke, 4u, true, 1.0f, 0.0f, scene); return;
    case SCENE_PAVING_DRY_DARK: ground_scene(smoke, 4u, false, 0.0f, 0.0f, scene); return;
    case SCENE_PAVING_WET_DARK: ground_scene(smoke, 4u, false, 1.0f, 0.0f, scene); return;
    case SCENE_GROUND_RAIN: ground_scene(smoke, 1u, true, 1.0f, 1.0f, scene); return;
    case SCENE_PAVING_RAIN: ground_scene(smoke, 4u, true, 1.0f, 1.0f, scene); return;
    case SCENE_GROUND_DRY_RAIN: ground_scene(smoke, 1u, true, 0.0f, 1.0f, scene); return;
    case SCENE_LAMPS_DRY: lamps_scene(smoke, 0.0f, scene); return;
    case SCENE_LAMPS_WET: lamps_scene(smoke, 1.0f, scene); return;
    default: break;
    }
    if (id >= SCENE_PALETTE) {
        palette_scene(smoke, id, scene);
        return;
    }
    /* SCENE_WALL_DRY, SCENE_WALL_WET: a block with the facade's weather (pattern 7) standing on dark ground, seen from
       the sun's side so its two sunlit walls and its top show. */
    assert(id == SCENE_WALL_DRY || id == SCENE_WALL_WET);
    const float eye[3] = {6.0f, 4.0f, 5.0f};
    const float look[3] = {0.0f, 1.0f, 0.0f};
    const SmokeCamera camera = look_at(eye, look, 0.8f);
    BTBHGPUSceneLighting lighting = f_lighting(0.8f, 0.25f);
    lighting.surface_wetness = id == SCENE_WALL_WET ? 1.0f : 0.0f;
    scene_begin(scene, &camera, &lighting);
    const uint32_t block = scene_add(scene, smoke->cube, 0.0f, 1.25f, 0.0f, 2.0f, 2.5f, 2.0f, stone);
    scene->batches[block].detail_parameters[3] = (float)BTBH_GPU_SCENE_DETAIL_FACADE_WEATHER;
}

static const char *const palette_names[PALETTE_KINDS] = {
    "palette-ground", "palette-grass", "palette-paving", "palette-paving-small", "palette-glass", "palette-glass-roof",
    "palette-facade", "palette-weather",
};

static const char *scene_name(uint32_t id, char buffer[48]) {
    if (id < SCENE_AMBIENT_FLAT) {
        (void)snprintf(buffer, 48, "ambient-%u", id - SCENE_AMBIENT);
    } else if (id < SCENE_ROUGH) {
        (void)snprintf(buffer, 48, "ambient-flat-%u", id - SCENE_AMBIENT_FLAT);
    } else if (id < SCENE_SMOOTH) {
        (void)snprintf(buffer, 48, "rough-%s-occlusion-%s", (id - SCENE_ROUGH) % 2u == 0u ? "above" : "below",
            id - SCENE_ROUGH >= 2u ? "0.5" : "1");
    } else if (id < SCENE_GROUND_DRY) {
        (void)snprintf(buffer, 48, "smooth-%s", id == SCENE_SMOOTH ? "above" : "below");
    } else if (id >= SCENE_PALETTE && id < SCENE_LAMPS_DRY) {
        (void)snprintf(buffer, 48, "%s-%u", palette_names[palette_kind(id)], (id - SCENE_PALETTE) % PALETTE_TILES);
    } else if (id >= SCENE_LAMPS_DRY) {
        (void)snprintf(buffer, 48, "%s", id == SCENE_LAMPS_DRY ? "lamps-dry" : "lamps-wet");
    } else {
        static const char *const names[] = {
            "ground-dry", "ground-wet", "ground-dry-dark", "ground-wet-dark", "paving-dry", "paving-wet",
            "paving-dry-dark", "paving-wet-dark", "wall-dry", "wall-wet", "ground-rain", "paving-rain",
            "ground-dry-rain",
        };
        (void)snprintf(buffer, 48, "%s", names[id - SCENE_GROUND_DRY]);
    }
    return buffer;
}

/* ------------------------------------------------------------------------------------ the variants */

/* [variant][scene]: the lean frames, each variant on a window of its own; and the full shaders' frames. */
static uint8_t *lean_frames[VARIANTS][SCENE_COUNT];
static uint8_t *full_frames[SCENE_COUNT];

static void set_switch(const char *value) {
    if (value == NULL) {
        (void)SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_DIAG_MODEL_FS");
    } else {
        assert(SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "BTBH_GPU_DIAG_MODEL_FS", value, true));
    }
}

/* The variant's window: every scene lean (and, for variant 0, with the full shaders after it); its lazy creation log
   names its file alone, and stdout has one "->" line naming it (none for _lean_spot). */
static void draw_variant(BTBHGPUDevice *device, uint32_t variant) {
    set_switch(variant_values[variant]);
    char title[64];
    (void)snprintf(title, sizeof(title), "BTBH lean r6 smoke: %s", variant_files[variant]);
    SmokeWindow smoke = open_window(device, title);
    Capture capture = capture_begin();
    for (uint32_t id = 0u; id < SCENE_COUNT; ++id) {
        R6Scene scene;
        build_scene(&smoke, id, &scene);
        lean_frames[variant][id] = picture(&smoke, &scene, true);
    }
    char *said = capture_end(&capture);
    char what[96];
    (void)snprintf(what, sizeof(what), "variant %u (%s)", variant, variant_values[variant] != NULL ?
        variant_values[variant] : "the switch unset");
    expect_drawn_with(smoke.window, what, variant_files[variant]);
    const uint32_t swaps = count_lines_with(said, "production_model_lean_spot.frag -> ");
    char named[96];
    (void)snprintf(named, sizeof(named), "%s%s (Round 6 step %u", variant_files[variant], SMOKE_SHADER_EXTENSION,
        variant);
    printf("%s: %u \"->\" lines on stdout over %u frames%s\n", what, swaps, (unsigned)SCENE_COUNT,
        variant == 0u ? "" : (strstr(said, named) != NULL ? ", naming the variant's file" : ", NOT naming its file"));
    (void)fflush(stdout);
    assert(count_lines_with(said, "BTBH_GPU_DIAG_MODEL_FS=") == (variant == 0u ? 0u : 1u));
    assert(swaps == (variant == 0u ? 0u : 1u));
    assert(variant == 0u || strstr(said, named) != NULL);
    SDL_free(said);
    if (variant == 0u) {
        for (uint32_t id = 0u; id < SCENE_COUNT; ++id) {
            if (scene_has_full(id)) {
                R6Scene scene;
                build_scene(&smoke, id, &scene);
                full_frames[id] = picture(&smoke, &scene, false);
            }
        }
    }
    close_window(&smoke);
    set_switch(NULL);
}

/* ------------------------------------------------------------------------------------ the steps */

static void check_step1(void) {
    int largest = 0;
    int l1_largest = 0;
    for (uint32_t face = 0u; face < 6u; ++face) {
        const uint8_t *step1 = lean_frames[1][SCENE_AMBIENT + face];
        const uint32_t lit = drawn_texels(step1);
        char what[128];
        (void)snprintf(what, sizeof(what), "step 1, normal (%.0f, %.0f, %.0f), the L2 ambient against the full "
            "shader's diffuse SH ambient", (double)face_normals[face][0], (double)face_normals[face][1],
            (double)face_normals[face][2]);
        const Difference full = expect_close(what, step1, full_frames[SCENE_AMBIENT + face], KEPT_LEVELS);
        (void)snprintf(what, sizeof(what), "step 1, normal (%.0f, %.0f, %.0f), against the CPU's L2 as a flat ambient",
            (double)face_normals[face][0], (double)face_normals[face][1], (double)face_normals[face][2]);
        const Difference cpu = expect_close(what, step1, lean_frames[1][SCENE_AMBIENT_FLAT + face], KEPT_LEVELS);
        const Difference l1 = difference(lean_frames[0][SCENE_AMBIENT + face], full_frames[SCENE_AMBIENT + face]);
        printf("step 1, normal (%.0f, %.0f, %.0f): %u texels drawn; _lean_spot's L1 against the full shader: largest "
            "%d levels\n", (double)face_normals[face][0], (double)face_normals[face][1], (double)face_normals[face][2],
            lit, l1.largest);
        assert(lit >= 4000u);
        largest = full.largest > largest ? full.largest : largest;
        largest = cpu.largest > largest ? cpu.largest : largest;
        l1_largest = l1.largest > l1_largest ? l1.largest : l1_largest;
    }
    printf("step 1: six normals within %d levels of the full shader's diffuse SH ambient and the CPU's L2; "
        "_lean_spot's L1 up to %d levels off\n", largest, l1_largest);
    (void)fflush(stdout);
    /* (The check can tell: without L2, _lean_spot is apart from the full shader.) */
    assert(l1_largest > KEPT_LEVELS);
}

static void check_step2(void) {
    int step1_largest = 0;
    for (uint32_t index = 0u; index < 4u; ++index) {
        const uint32_t id = SCENE_ROUGH + index;
        char name[48];
        char what[160];
        (void)snprintf(what, sizeof(what), "step 2, %s: the L1 SH reflection against the full shader's (the SH's at "
            "the reflection times the specular occlusion)", scene_name(id, name));
        (void)expect_close(what, lean_frames[2][id], full_frames[id], KEPT_LEVELS);
        const Difference step1 = difference(lean_frames[1][id], full_frames[id]);
        uint32_t brighter = 0u;
        uint32_t darker = 0u;
        brighter_darker(lean_frames[1][id], lean_frames[2][id], 3, &brighter, &darker);
        printf("step 2, %s: step 1 (no reflection) against the full shader: largest %d levels; step 2 brighter than "
            "step 1 in %u texels, darker in %u\n", name, step1.largest, brighter, darker);
        (void)fflush(stdout);
        assert(drawn_texels(lean_frames[2][id]) >= 3000u);
        assert(darker == 0u);
        step1_largest = step1.largest > step1_largest ? step1.largest : step1_largest;
    }
    assert(step1_largest > KEPT_LEVELS);
    for (uint32_t index = 0u; index < 2u; ++index) {
        const uint32_t id = SCENE_SMOOTH + index;
        uint32_t brighter = 0u;
        uint32_t darker = 0u;
        brighter_darker(lean_frames[1][id], lean_frames[2][id], REFLECTION_LEVELS, &brighter, &darker);
        const uint32_t lit = lit_texels(lean_frames[2][id]);
        char name[48];
        printf("step 2, %s metal: step 2 brighter than step 1 by more than %d levels in %u of its %u lit texels, "
            "darker in %u\n", scene_name(id, name), REFLECTION_LEVELS, brighter, lit, darker);
        (void)fflush(stdout);
        assert(lit >= 3000u);
        assert(brighter * 10u >= lit * 9u);
        assert(darker == 0u);
    }
}

static void check_step3(void) {
    char name[48];
    /* Dry, step 3 is step 2. */
    static const uint32_t dry[] = {
        SCENE_GROUND_DRY, SCENE_GROUND_DRY_DARK, SCENE_PAVING_DRY, SCENE_PAVING_DRY_DARK, SCENE_WALL_DRY,
    };
    for (uint32_t index = 0u; index < sizeof(dry) / sizeof(dry[0]); ++index) {
        char what[96];
        (void)snprintf(what, sizeof(what), "step 3, %s (surface_wetness.x 0) against step 2", scene_name(dry[index],
            name));
        expect_same_across_files(what, lean_frames[3][dry[index]], lean_frames[2][dry[index]]);
    }
    /* The ground (pattern 1 without grain) against the full shader, dry and wet. */
    (void)expect_close("step 3, ground-dry against the full shader", lean_frames[3][SCENE_GROUND_DRY],
        full_frames[SCENE_GROUND_DRY], WET_LEVELS);
    (void)expect_close("step 3, ground-wet against the full shader's wetness", lean_frames[3][SCENE_GROUND_WET],
        full_frames[SCENE_GROUND_WET], WET_LEVELS);
    const Difference shown = difference(full_frames[SCENE_GROUND_WET], full_frames[SCENE_GROUND_DRY]);
    const Difference step2 = difference(lean_frames[2][SCENE_GROUND_WET], full_frames[SCENE_GROUND_WET]);
    printf("step 3: the full shader's wet ground is %u texels apart from its dry ground; step 2 (dry) against the full "
        "shader's wet ground: largest %d levels\n", shown.texels, step2.largest);
    (void)fflush(stdout);
    assert(shown.texels >= 4000u && step2.largest > WET_LEVELS);
    /* Darker under the ambient alone, glossier under the sun: ground and paving. */
    static const uint32_t pairs[2][4] = {
        {SCENE_GROUND_DRY_DARK, SCENE_GROUND_WET_DARK, SCENE_GROUND_DRY, SCENE_GROUND_WET},
        {SCENE_PAVING_DRY_DARK, SCENE_PAVING_WET_DARK, SCENE_PAVING_DRY, SCENE_PAVING_WET},
    };
    for (uint32_t index = 0u; index < 2u; ++index) {
        const uint32_t *p = pairs[index];
        uint32_t brighter = 0u;
        uint32_t darker = 0u;
        brighter_darker(lean_frames[3][p[0]], lean_frames[3][p[1]], 6, &brighter, &darker);
        const uint32_t lit = lit_texels(lean_frames[3][p[0]]);
        uint32_t sun_brighter = 0u;
        uint32_t sun_darker = 0u;
        brighter_darker(lean_frames[3][p[2]], lean_frames[3][p[3]], 24, &sun_brighter, &sun_darker);
        /* Glossier: the sun's highlight stands further above the surface (its brightest texel above its median),
           though the wet surface is darker. */
        const int dry_peak = brightest(lean_frames[3][p[2]]);
        const int wet_peak = brightest(lean_frames[3][p[3]]);
        const int dry_median = median_drawn(lean_frames[3][p[2]]);
        const int wet_median = median_drawn(lean_frames[3][p[3]]);
        printf("step 3, %s: under the ambient alone, wet is darker than dry in %u of %u lit texels (brighter in %u); "
            "under the sun, the brightest texel %d levels above the median wet against %d dry (brightest %d against "
            "%d; %u texels brighter than dry by more than 24 levels)\n",
            index == 0u ? "ground (pattern 1)" : "paving (pattern 4)", darker, lit, brighter, wet_peak - wet_median,
            dry_peak - dry_median, wet_peak, dry_peak, sun_brighter);
        (void)fflush(stdout);
        assert(lit >= 8000u);
        assert(darker * 10u >= lit * 9u && brighter == 0u);
        assert(wet_peak > dry_peak && wet_peak - wet_median >= dry_peak - dry_median + 48);
    }
    /* The facade's weather: the steep faces darker wet. */
    uint32_t brighter = 0u;
    uint32_t darker = 0u;
    brighter_darker(lean_frames[3][SCENE_WALL_DRY], lean_frames[3][SCENE_WALL_WET], 6, &brighter, &darker);
    printf("step 3, a pattern-7 wall: wet is darker than dry in %u texels\n", darker);
    (void)fflush(stdout);
    assert(darker >= 1000u);
    /* And steps 1 and 2 draw no wetness. */
    expect_same_across_files("step 2, ground-wet against ground-dry", lean_frames[2][SCENE_GROUND_WET],
        lean_frames[2][SCENE_GROUND_DRY]);
}

static void check_step4(void) {
    static const uint32_t without[] = {SCENE_GROUND_WET, SCENE_PAVING_WET, SCENE_GROUND_DRY_RAIN, SCENE_WALL_WET};
    char name[48];
    for (uint32_t index = 0u; index < sizeof(without) / sizeof(without[0]); ++index) {
        char what[96];
        (void)snprintf(what, sizeof(what), "step 4, %s (no ripples) against step 3", scene_name(without[index], name));
        expect_same_across_files(what, lean_frames[4][without[index]], lean_frames[3][without[index]]);
    }
    (void)expect_close("step 4, ground-rain against the full shader's ripples", lean_frames[4][SCENE_GROUND_RAIN],
        full_frames[SCENE_GROUND_RAIN], WET_LEVELS);
    const Difference shown = difference(full_frames[SCENE_GROUND_RAIN], full_frames[SCENE_GROUND_WET]);
    printf("step 4: the full shader's ripples move %u texels of the wet ground\n", shown.texels);
    (void)fflush(stdout);
    static const uint32_t rain[] = {SCENE_GROUND_RAIN, SCENE_PAVING_RAIN};
    for (uint32_t index = 0u; index < 2u; ++index) {
        const Difference ripples = difference(lean_frames[4][rain[index]], lean_frames[3][rain[index]]);
        printf("step 4, %s: the ripples move %u texels against step 3 (largest %d levels)\n",
            scene_name(rain[index], name), ripples.texels, ripples.largest);
        (void)fflush(stdout);
        assert(ripples.texels >= 300u && ripples.largest >= 8);
    }
    /* Step 3 draws no ripples. */
    expect_same_across_files("step 3, ground-rain against ground-wet", lean_frames[3][SCENE_GROUND_RAIN],
        lean_frames[3][SCENE_GROUND_WET]);
}

/* The post's encoding (production_post.frag.hlsl linear_to_srgb, 1.055 c^(1/2.4) - 0.055) and its inverse. */
static double encode_level(double linear) {
    return 255.0 * (1.055 * pow(linear > 0.0 ? linear : 0.0, 1.0 / 2.4) - 0.055);
}

static double decode_level(double level) {
    return pow((level / 255.0 + 0.055) / 1.055, 2.4);
}

/* The mean colour of the texels of a surface's PALETTE_TILES frames in each one's mask (all of them, or where the
   mask is apart from its corner texel, the clear colour, by more than 6 levels summed), taken in linear light (each
   texel's level decoded) and given as the level that light encodes to; and how many of them PBR Neutral doesn't map
   affinely (the toe or the shoulder). */
static void mean_colour(uint8_t *const *frames, uint8_t *const *masks, bool all, double mean[3], uint32_t *texels,
    uint32_t *curved) {
    double sum[3] = {0.0, 0.0, 0.0};
    uint32_t count = 0u;
    uint32_t outside = 0u;
    for (uint32_t tile = 0u; tile < PALETTE_TILES; ++tile) {
        const uint8_t *pixels = frames[tile];
        const uint8_t *mask = masks[tile];
        const int background = mask[0] + mask[1] + mask[2];
        for (uint32_t index = 0u; index < PICTURE_SIZE * PICTURE_SIZE; ++index) {
            const int m = mask[index * 4u] + mask[index * 4u + 1u] + mask[index * 4u + 2u];
            if (!all && abs(m - background) <= 6) {
                continue;
            }
            double lowest = 1.0;
            double highest = 0.0;
            for (uint32_t channel = 0u; channel < 3u; ++channel) {
                const double linear = decode_level((double)pixels[index * 4u + channel]);
                sum[channel] += linear;
                lowest = linear < lowest ? linear : lowest;
                highest = linear > highest ? linear : highest;
            }
            /* (PBR Neutral takes 0.04 off where the input's lowest channel is 0.08 or more and its highest, less
               that, under 0.76.) */
            outside += lowest < 0.04 || highest >= 0.72 ? 1u : 0u;
            count += 1u;
        }
    }
    for (uint32_t channel = 0u; channel < 3u; ++channel) {
        mean[channel] = count > 0u ? encode_level(sum[channel] / (double)count) : 0.0;
    }
    *texels = count;
    *curved = outside;
}

/* The largest channel's difference of two means. */
static double mean_apart(const double a[3], const double b[3]) {
    double largest = 0.0;
    for (uint32_t channel = 0u; channel < 3u; ++channel) {
        const double d = fabs(a[channel] - b[channel]);
        largest = d > largest ? d : largest;
    }
    return largest;
}

static void check_step5(void) {
    char name[48];
    /* Without a pattern, or with the ground's (whose mean factor is 1), step 5 is step 3; in the rain it is its wet
       self (no ripples). */
    for (uint32_t id = 0u; id < SCENE_PALETTE; ++id) {
        if (id == SCENE_PAVING_DRY || id == SCENE_PAVING_WET || id == SCENE_PAVING_DRY_DARK ||
            id == SCENE_PAVING_WET_DARK || id == SCENE_PAVING_RAIN || id == SCENE_WALL_DRY || id == SCENE_WALL_WET) {
            continue;
        }
        char what[96];
        (void)snprintf(what, sizeof(what), "step 5, %s (no pattern or the ground's) against step 3", scene_name(id,
            name));
        expect_same_across_files(what, lean_frames[5][id], lean_frames[3][id]);
    }
    expect_same_across_files("step 5, paving-rain against its paving-wet (no ripples)",
        lean_frames[5][SCENE_PAVING_RAIN], lean_frames[5][SCENE_PAVING_WET]);
    /* Each pattern's mean colour against the full shader's, over its places. */
    for (uint32_t kind = 0u; kind < PALETTE_KINDS; ++kind) {
        const uint32_t first = SCENE_PALETTE + kind * PALETTE_TILES;
        double full_mean[3];
        double step5_mean[3];
        double step3_mean[3];
        uint32_t texels = 0u;
        uint32_t curved = 0u;
        uint32_t curved_lean = 0u;
        mean_colour(&full_frames[first], &lean_frames[0][first], scene_fills(first), full_mean, &texels, &curved);
        mean_colour(&lean_frames[3][first], &lean_frames[0][first], scene_fills(first), step3_mean, &texels,
            &curved_lean);
        mean_colour(&lean_frames[5][first], &lean_frames[0][first], scene_fills(first), step5_mean, &texels,
            &curved_lean);
        const double step5 = mean_apart(step5_mean, full_mean);
        const double step3 = mean_apart(step3_mean, full_mean);
        printf("step 5, %s: over %u texels at %u places (%u and %u outside PBR Neutral's affine range) the full "
            "shader's mean colour (%.1f, %.1f, %.1f), step 5's (%.1f, %.1f, %.1f): %.2f levels apart (at most %.0f); "
            "step 3's (no palette) %.2f\n", palette_names[kind], texels, PALETTE_TILES, curved, curved_lean,
            full_mean[0], full_mean[1], full_mean[2], step5_mean[0], step5_mean[1], step5_mean[2], step5,
            PALETTE_LEVELS, step3);
        (void)fflush(stdout);
        assert(texels >= 2000u * PALETTE_TILES && curved * 50u <= texels && curved_lean * 50u <= texels);
        assert(step5 <= PALETTE_LEVELS);
        if (kind == PALETTE_PAVING || kind == PALETTE_PAVING_SMALL || kind == PALETTE_GLASS ||
            kind == PALETTE_GLASS_ROOF) {
            /* (The check can tell: without the palette these are apart.) */
            assert(step3 > PALETTE_LEVELS);
        }
        if (kind == PALETTE_GLASS_ROOF || kind == PALETTE_WEATHER) {
            /* (No grain at all there: level glass is the glass's half, the weather its street darkening.) */
            for (uint32_t tile = 0u; tile < PALETTE_TILES; ++tile) {
                char tile_name[48];
                char what[96];
                (void)snprintf(what, sizeof(what), "step 5, %s against the full shader, texel for texel",
                    scene_name(first + tile, tile_name));
                (void)expect_close(what, lean_frames[5][first + tile], full_frames[first + tile], KEPT_LEVELS);
            }
        }
    }
}

static void check_step6(void) {
    char name[48];
    /* With no lamp, step 6 is step 5. */
    for (uint32_t id = 0u; id < SCENE_LAMPS_DRY; ++id) {
        char what[96];
        (void)snprintf(what, sizeof(what), "step 6, %s (no lamp) against step 5", scene_name(id, name));
        expect_same_across_files(what, lean_frames[6][id], lean_frames[5][id]);
    }
    for (uint32_t id = SCENE_LAMPS_DRY; id <= SCENE_LAMPS_WET; ++id) {
        char what[96];
        (void)snprintf(what, sizeof(what), "step 6, %s: the street lamps against the full shader's", scene_name(id,
            name));
        (void)expect_close(what, lean_frames[6][id], full_frames[id], WET_LEVELS);
        uint32_t brighter = 0u;
        uint32_t darker = 0u;
        brighter_darker(lean_frames[5][id], lean_frames[6][id], 24, &brighter, &darker);
        const Difference step5 = difference(lean_frames[5][id], full_frames[id]);
        printf("step 6, %s: the lamps brighten %u texels by more than 24 levels against step 5 (darker in %u); step 5 "
            "against the full shader: largest %d levels\n", name, brighter, darker, step5.largest);
        (void)fflush(stdout);
        assert(brighter >= 2000u && darker == 0u && step5.largest > WET_LEVELS);
        /* (No lamp in steps 1-5.) */
        expect_same_across_files("step 5 under the lamps against step 3", lean_frames[5][id], lean_frames[3][id]);
    }
}

/* Each variant's reflection is _lean_spot's, byte for byte. */
static void check_reflection(void) {
    char path[1024];
    (void)snprintf(path, sizeof(path), "%s/%s.json", BTBH_GPU_SMOKE_SHADER_DIR, variant_files[0]);
    size_t base_size = 0u;
    char *base = (char *)SDL_LoadFile(path, &base_size);
    assert(base != NULL);
    for (uint32_t variant = 1u; variant < VARIANTS; ++variant) {
        (void)snprintf(path, sizeof(path), "%s/%s.json", BTBH_GPU_SMOKE_SHADER_DIR, variant_files[variant]);
        size_t size = 0u;
        char *text = (char *)SDL_LoadFile(path, &size);
        assert(text != NULL);
        printf("%s.json: %.*s\n", variant_files[variant], (int)size, text);
        assert(size == base_size && memcmp(text, base, size) == 0);
        SDL_free(text);
    }
    printf("the four variants' reflection is _lean_spot's (%.*s)\n", (int)base_size, base);
    (void)fflush(stdout);
    SDL_free(base);
}

/* ------------------------------------------------------------------------------------ the switch's other values */

/* A copy of the shader folder without some files, beside it. */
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

/* One scene drawn lean on a window of its own with the switch at `value` (shaders from `directory`): the picture, the
   file its lit pipelines were made with, and what stdout said. */
static uint8_t *draw_with_switch(BTBHGPUDevice *device, const char *value, const char *directory, uint32_t id,
    const char *expected_file, char **said) {
    set_switch(value);
    set_shader_dir(directory);
    SmokeWindow smoke = open_window(device, "BTBH lean r6 smoke: the switch");
    Capture capture = capture_begin();
    R6Scene scene;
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
    expect_drawn_with(smoke.window, what, expected_file);
    close_window(&smoke);
    set_shader_dir(BTBH_GPU_SMOKE_SHADER_DIR);
    set_switch(NULL);
    return pixels;
}

static void check_switch_values(BTBHGPUDevice *device) {
    char *said = NULL;
    /* A value that names no variant: an error line, and _lean_spot draws. */
    uint8_t *unknown = draw_with_switch(device, "lean_spot_r6_9", BTBH_GPU_SMOKE_SHADER_DIR, SCENE_SMOOTH,
        variant_files[0], &said);
    assert(count_lines_with(said, "BTBH_GPU_DIAG_MODEL_FS=lean_spot_r6_9: error: no such variant") == 1u);
    assert(count_lines_with(said, " -> ") == 0u);
    SDL_free(said);
    expect_same_across_files("BTBH_GPU_DIAG_MODEL_FS=lean_spot_r6_9 against _lean_spot", unknown,
        lean_frames[0][SCENE_SMOOTH]);
    free(unknown);
    /* A btbh-env.txt line written with CRLF: its variant. */
    uint8_t *crlf = draw_with_switch(device, "lean_spot_r6_2\r\n", BTBH_GPU_SMOKE_SHADER_DIR, SCENE_SMOOTH,
        variant_files[2], &said);
    assert(count_lines_with(said, "BTBH_GPU_DIAG_MODEL_FS=lean_spot_r6_2: production_model_lean_spot.frag -> ") == 1u);
    SDL_free(said);
    expect_same_across_files("BTBH_GPU_DIAG_MODEL_FS=lean_spot_r6_2 with CRLF against lean_spot_r6_2", crlf,
        lean_frames[2][SCENE_SMOOTH]);
    free(crlf);
    /* A variant whose file is missing: an error line naming it, and _lean_spot draws. */
    char copy_dir[1024];
    (void)snprintf(copy_dir, sizeof(copy_dir), "%s/../btbh_lean_r6_smoke_shaders", BTBH_GPU_SMOKE_SHADER_DIR);
    remove_folder(copy_dir);
    assert(SDL_CreateDirectory(copy_dir));
    FolderCopy copy = {copy_dir, "production_model_lean_spot_r6_3.frag.", 0u};
    assert(SDL_EnumerateDirectory(BTBH_GPU_SMOKE_SHADER_DIR, copy_entry, &copy));
    printf("a shader folder without production_model_lean_spot_r6_3.frag: %u files\n", copy.copied);
    uint8_t *missing = draw_with_switch(device, "lean_spot_r6_3", copy_dir, SCENE_GROUND_WET, variant_files[0], &said);
    char needle[128];
    (void)snprintf(needle, sizeof(needle), "error: production_model_lean_spot_r6_3.frag%s is missing",
        SMOKE_SHADER_EXTENSION);
    assert(count_lines_with(said, needle) == 1u);
    assert(count_lines_with(said, " -> ") == 0u);
    SDL_free(said);
    expect_same_across_files("BTBH_GPU_DIAG_MODEL_FS=lean_spot_r6_3 without its file against _lean_spot", missing,
        lean_frames[0][SCENE_GROUND_WET]);
    free(missing);
    remove_folder(copy_dir);
    /* A lean frame with the sun's shadow on draws _lean, which no variant replaces: said once. */
    set_switch("lean_spot_r6_1");
    SmokeWindow smoke = open_window(device, "BTBH lean r6 smoke: _lean");
    R6Scene scene;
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
    expect_drawn_with(smoke.window, "BTBH_GPU_DIAG_MODEL_FS=lean_spot_r6_1 with the sun's shadow on",
        "production_model_lean.frag");
    assert(count_lines_with(said, "which no Round 6 variant replaces") == 1u);
    assert(count_lines_with(said, "production_model_lean.frag, which") == 1u);
    SDL_free(said);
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
    for (uint32_t variant = 0u; variant < VARIANTS; ++variant) {
        char path[1024];
        (void)snprintf(path, sizeof(path), "%s/%s%s", BTBH_GPU_SMOKE_SHADER_DIR, variant_files[variant],
            SMOKE_SHADER_EXTENSION);
        if (!SDL_GetPathInfo(path, NULL)) {
            fprintf(stderr, "skipped: no shader %s\n", path);
            return SMOKE_SKIP;
        }
    }
    /* (Unbuffered: a failed assert keeps the lines before it.) */
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    (void)SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    /* (The debug switches only where the checks set them.) */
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
    for (uint32_t id = 0u; id < SCENE_COUNT; ++id) {
        char name[48];
        char file[96];
        for (uint32_t variant = 0u; variant < VARIANTS; ++variant) {
            (void)snprintf(file, sizeof(file), "%s-v%u", scene_name(id, name), variant);
            dump(file, lean_frames[variant][id]);
        }
        (void)snprintf(file, sizeof(file), "%s-full", scene_name(id, name));
        dump(file, full_frames[id]);
    }
    check_step1();
    check_step2();
    check_step3();
    check_step4();
    check_step5();
    check_step6();
    check_switch_values(device);

    for (uint32_t id = 0u; id < SCENE_COUNT; ++id) {
        for (uint32_t variant = 0u; variant < VARIANTS; ++variant) {
            free(lean_frames[variant][id]);
        }
        free(full_frames[id]);
    }
    btbh_gpu_device_shutdown(device);
    btbh_gpu_device_destroy(device);
    printf("lean r6 smoke passed\n");
    return 0;
}
