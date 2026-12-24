/* FSR 3 behind a moving body (0.49.1, asked for by Be The Bullet Hell v2): a car drives down a sunlit street under a
 * camera that stands still, or pans, at v2's distance and lens. The upscaler's picture of the moment is compared with
 * what it settles on when the same moment is held still.
 *
 * btbh_gpu_fsr3_motion_smoke
 *   At 1920 x 1080 the ground behind the car stays within GROUND_LEVELS (rms) of the held picture at two speeds: with
 *   AMD's own disocclusion threshold it was 8.4 and 11.4 levels off (ghosts of the car, a stippled shadow). And a held
 *   camera and a pan stay within REST_LEVELS away from the car, so that a lower threshold drops no history there.
 *   At 3840 x 2160 a slow car's shadow stays within SHADOW_LEVELS (0.49.2): its map steps a texel every few frames, and
 *   FSR 3 kept lit and shadowed street side by side along its edges (rows of dots, 4.1 levels).
 * btbh_gpu_fsr3_motion_smoke measure <shader directory> <directory or -> [<height> [<render scale> [<scenes>]]]
 *   Every scene's error with a set of shaders, printed; the pictures raw into the directory.
 *
 * It needs a GPU and the production shaders; with no device, or no FSR 3, it is skipped (77). */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_smoke_meshes.h"
#include "btbh_gpu_smoke_present.h"
#include "btbh_gpu_internal.h"

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_hints.h>

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SMOKE_SKIP 77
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

/* Column-major 4x4 helpers in the renderer's convention (right-handed, depth 0..1). */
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
    float near_plane;
    float far_plane;
    float fov_y;
} SmokeCamera;

static SmokeCamera look_at(
    const float eye[3],
    const float centre[3],
    float fov_y,
    float aspect,
    float near_plane,
    float far_plane,
    const float projection_override[16]
) {
    SmokeCamera camera;
    memset(&camera, 0, sizeof(camera));
    camera.near_plane = near_plane;
    camera.far_plane = far_plane;
    camera.fov_y = fov_y;
    float forward[3] = {centre[0] - eye[0], centre[1] - eye[1], centre[2] - eye[2]};
    normalize3(forward);
    const float world_up[3] = {0.0f, 1.0f, 0.0f};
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
    float projection[16];
    if (projection_override != NULL) {
        memcpy(projection, projection_override, sizeof(projection));
    } else {
        const float h = 1.0f / tanf(0.5f * fov_y);
        const float r = camera.far_plane / (camera.near_plane - camera.far_plane);
        const float perspective[16] = {
            h / aspect, 0.0f, 0.0f, 0.0f,
            0.0f, h, 0.0f, 0.0f,
            0.0f, 0.0f, r, -1.0f,
            0.0f, 0.0f, r * camera.near_plane, 0.0f,
        };
        memcpy(projection, perspective, sizeof(projection));
    }
    multiply(projection, view, camera.view_projection);
    memcpy(camera.right, side, sizeof(side));
    memcpy(camera.up, up, sizeof(up));
    memcpy(camera.position, eye, sizeof(camera.position));
    return camera;
}

/* The street's size: v2's cars are 0.63 units long and 0.19 high (73 pixels long at 3840 x 2160). */
#define STREET_SCALE 0.34f

/* Instances: 16 floats of transform (column-major), colour, custom. */
static void instance(float out[24], float x, float y, float z, float sx, float sy, float sz, const float colour[4]) {
    memset(out, 0, 24 * sizeof(float));
    out[0] = STREET_SCALE * sx;
    out[5] = STREET_SCALE * sy;
    out[10] = STREET_SCALE * sz;
    out[12] = STREET_SCALE * x;
    out[13] = STREET_SCALE * y;
    out[14] = STREET_SCALE * z;
    out[15] = 1.0f;
    memcpy(&out[16], colour, 4 * sizeof(float));
}

static BTBHGPUSceneGeometryBatch cube_batch(BTBHGPUCustomMesh *cube, uint32_t first, uint32_t count) {
    BTBHGPUSceneGeometryBatch batch;
    memset(&batch, 0, sizeof(batch));
    batch.kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
    batch.custom_mesh = cube;
    batch.material_slot = -1;
    batch.first_instance = first;
    batch.instance_count = count;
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
    /* No stencil: compare always, replace with reference 0. */
    batch.stencil_pass = BTBH_GPU_SCENE_STENCIL_REPLACE;
    batch.spot_shadow_visible = 1u;
    return batch;
}

/* A unit cube (-0.5..0.5), 24 floats a vertex: position, normal, uv, tangent, colour, joints, weights.
   Its faces are wound so that the renderer takes their outsides for back faces (and turns their normals in);
   front_facing winds them the other way, for the checks that need the sun to light the faces it faces. */
static BTBHGPUCustomMesh *create_cube_wound(BTBHGPUWindow *window, bool front_facing) {
    static const float faces[6][3] = {
        {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1},
    };
    float vertices[24][24];
    uint32_t indices[36];
    memset(vertices, 0, sizeof(vertices));
    for (uint32_t face = 0u; face < 6u; ++face) {
        const float *n = faces[face];
        float u[3] = {n[1], n[2], n[0]};
        float v[3];
        cross3(n, u, v);
        for (uint32_t corner = 0u; corner < 4u; ++corner) {
            const float su = (corner == 1u || corner == 2u) ? 0.5f : -0.5f;
            const float sv = corner >= 2u ? 0.5f : -0.5f;
            float *vertex = vertices[face * 4u + corner];
            /* Floats: position 0-2, normal 3-5, uv 6-7, tangent 8-11, colour 12-15, joints 16-19,
               weights 20-23 (the renderer's 96-byte model vertex). */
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
        const uint32_t quad[6] = {base, base + 1u, base + 2u, base, base + 2u, base + 3u};
        const uint32_t reversed[6] = {base, base + 2u, base + 1u, base, base + 3u, base + 2u};
        memcpy(&indices[face * 6u], front_facing ? reversed : quad, sizeof(quad));
    }
    BTBHGPUCustomMeshReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUCustomMesh *mesh = smoke_custom_mesh_create(
        window,
        vertices,
        (uint32_t)sizeof(vertices),
        24u,
        indices,
        36u,
        &report
    );
    if (mesh == NULL) {
        fprintf(stderr, "cube: %s\n", report.message);
    }
    assert(mesh != NULL);
    return mesh;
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

/* ---------------------------------------------------------------------------------------------- the street and car */

#define TEXTURE_SIZE 256u
#define MAX_INSTANCES 64u
/* v2's classic camera: 45 degrees down, a 45 degree lens, the street 22.6 units off, near at 0.05 of that. */
#define CAMERA_DISTANCE 22.633f
#define CAMERA_FOV 0.785398f
/* The car's boxes in STREET_SCALE: centre from the car's place (on the ground, its middle), size. */
#define CAR_BOXES 6u
static const float car_boxes[CAR_BOXES][6] = {
    {0.0f, 0.21f, 0.0f, 1.85f, 0.24f, 0.78f},
    {-0.1f, 0.44f, 0.0f, 0.95f, 0.22f, 0.66f},
    {0.6f, 0.1f, 0.36f, 0.3f, 0.2f, 0.1f},
    {-0.6f, 0.1f, 0.36f, 0.3f, 0.2f, 0.1f},
    {0.6f, 0.1f, -0.36f, 0.3f, 0.2f, 0.1f},
    {-0.6f, 0.1f, -0.36f, 0.3f, 0.2f, 0.1f},
};

typedef struct SmokeWindow {
    BTBHGPUWindow *window;
    BTBHGPUCustomMesh *cube;
    BTBHGPUTexture *asphalt;
    BTBHGPUTexture *frame;
    uint32_t width;
    uint32_t height;
    uint32_t render_width;
    uint32_t render_height;
} SmokeWindow;

typedef struct SceneCase {
    const char *name;
    float car_speed;    /* units a frame, along +x */
    float pan_x;        /* the camera's, units a frame */
    float pan_z;
    bool shadow;
    bool low;           /* the camera near the ground, looking along the street */
    float turn;         /* and turning, radians a frame */
} SceneCase;

/* (v2's cars cover about 4 pixels a frame at 3840 x 2160: 0.037 units.) */
static const SceneCase scene_cases[] = {
    {"car", 0.037f, 0.0f, 0.0f, true, false, 0.0f},
    {"car-fast", 0.095f, 0.0f, 0.0f, true, false, 0.0f},
    {"car-slow", 0.012f, 0.0f, 0.0f, true, false, 0.0f},
    {"car-no-shadow", 0.037f, 0.0f, 0.0f, false, false, 0.0f},
    {"pan", 0.0f, 0.05f, 0.035f, true, false, 0.0f},
    {"pan-slow", 0.0f, 0.008f, 0.005f, true, false, 0.0f},
    {"pan-car", 0.037f, 0.05f, 0.035f, true, false, 0.0f},
    {"still", 0.0f, 0.0f, 0.0f, true, false, 0.0f},
    {"low-forward", 0.037f, 0.05f, 0.0f, true, true, 0.0f},
    {"low-aside", 0.0f, 0.0f, 0.02f, true, true, 0.0f},
    {"low-turn", 0.037f, 0.02f, 0.0f, true, true, 0.01f},
    {"car-crawl", 0.0055f, 0.0f, 0.0f, true, false, 0.0f},
    {"follow", 0.037f, 0.037f, 0.0f, true, false, 0.0f},
};
#define SCENE_COUNT ((uint32_t)(sizeof(scene_cases) / sizeof(scene_cases[0])))
#define MOVING_FRAMES 40u
#define HELD_FRAMES 64u

static BTBHGPUSceneLighting street_lighting(bool shadow) {
    BTBHGPUSceneLighting lighting;
    memset(&lighting, 0, sizeof(lighting));
    lighting.ambient_red = 0.55f;
    lighting.ambient_green = 0.7f;
    lighting.ambient_blue = 1.0f;
    lighting.ambient_energy = 0.35f;
    lighting.directional_energy = 2.2f;
    lighting.directional_red = 1.0f;
    lighting.directional_green = 0.93f;
    lighting.directional_blue = 0.82f;
    lighting.spot_range = 1.0f;
    lighting.spot_falloff = 1.0f;
    lighting.spot_inner_cutoff = 1.0f;
    const float sun[3] = {9.0f, 9.0f, 3.0f};
    lighting.directional_x = -sun[0];
    lighting.directional_y = -sun[1];
    lighting.directional_z = -sun[2];
    const float centre[3] = {0.0f, 0.0f, 0.0f};
    const float rcp = 1.0f / 14.0f;
    const float range = 1.0f / (1.0f - 40.0f);
    const float orthographic[16] = {
        rcp, 0.0f, 0.0f, 0.0f,
        0.0f, rcp, 0.0f, 0.0f,
        0.0f, 0.0f, range, 0.0f,
        0.0f, 0.0f, range * 1.0f, 1.0f,
    };
    const SmokeCamera light = look_at(sun, centre, 1.0f, 1.0f, 1.0f, 40.0f, orthographic);
    memcpy(lighting.directional_shadow_view_projection, light.view_projection,
        sizeof(lighting.directional_shadow_view_projection));
    lighting.directional_shadow_enabled = shadow ? 1u : 0u;
    lighting.directional_shadow_softness = 1.5f;
    lighting.directional_shadow_filter = BTBH_GPU_SCENE_SHADOW_FILTER_SOFT;
    return lighting;
}

/* How far the scene has come at `frame` of its MOVING_FRAMES: 0 at the last one. */
static float frames_left(uint32_t frame) {
    return (float)frame - (float)(MOVING_FRAMES - 1u);
}

static SmokeCamera street_camera(const SmokeWindow *smoke, const SceneCase *scene, uint32_t frame) {
    const float centre[3] = {scene->pan_x * frames_left(frame), 0.0f, scene->pan_z * frames_left(frame)};
    if (scene->low) {
        const float turned = scene->turn * frames_left(frame);
        const float low_eye[3] = {centre[0] - 3.5f, 0.45f, centre[2] + 0.9f};
        const float ahead[3] = {low_eye[0] + cosf(turned), 0.33f, low_eye[2] - 0.25f + sinf(turned)};
        return look_at(low_eye, ahead, CAMERA_FOV, (float)smoke->width / (float)smoke->height, 0.05f, 500.0f, NULL);
    }
    const float yaw = 0.35f;
    const float drop = 0.70710678f * CAMERA_DISTANCE;
    const float eye[3] = {centre[0] + drop * sinf(yaw), drop, centre[2] + drop * cosf(yaw)};
    return look_at(eye, centre, CAMERA_FOV, (float)smoke->width / (float)smoke->height, 0.05f * CAMERA_DISTANCE,
        8.0f * CAMERA_DISTANCE + 300.0f, NULL);
}

static uint32_t street_random(uint32_t *state) {
    *state = *state * 1664525u + 1013904223u;
    return *state >> 16;
}

/* Grey grain with a few joints: what an asphalt's texture leaves for the upscaler to keep. */
static BTBHGPUTexture *create_asphalt(BTBHGPUWindow *window) {
    uint8_t *pixels = malloc(TEXTURE_SIZE * TEXTURE_SIZE * 4u);
    assert(pixels != NULL);
    uint32_t state = 77u;
    for (uint32_t index = 0u; index < TEXTURE_SIZE * TEXTURE_SIZE; ++index) {
        const uint32_t x = index % TEXTURE_SIZE;
        const uint32_t y = index / TEXTURE_SIZE;
        const uint32_t level = ((x & 127u) < 3u || (y & 127u) < 3u) ? 84u : 100u + (street_random(&state) % 12u);
        pixels[index * 4u] = (uint8_t)level;
        pixels[index * 4u + 1u] = (uint8_t)level;
        pixels[index * 4u + 2u] = (uint8_t)level;
        pixels[index * 4u + 3u] = 255u;
    }
    BTBHGPUTextureReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUTexture *texture = btbh_gpu_window_texture_create_rgba8_ex(window, pixels, TEXTURE_SIZE, TEXTURE_SIZE, 1u,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, BTBH_GPU_TEXTURE_WRAP_REPEAT, BTBH_GPU_TEXTURE_COLOR_SPACE_SRGB, &report);
    if (texture == NULL) {
        fprintf(stderr, "asphalt: %s\n", report.message);
    }
    assert(texture != NULL);
    free(pixels);
    return texture;
}

/* One frame of the scene at `frame`; held: nothing has moved since the frame before. */
static void present_street(const SmokeWindow *smoke, const SceneCase *scene, uint32_t frame, bool held, bool reset,
    uint8_t *upscale_mode) {
    const SmokeCamera camera = street_camera(smoke, scene, frame);
    const BTBHGPUSceneLighting lighting = street_lighting(scene->shadow);
    float instances[MAX_INSTANCES][24];
    float motions[MAX_INSTANCES][4];
    memset(motions, 0, sizeof(motions));
    uint32_t count = 0u;
    const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    const float paint[4] = {0.9f, 0.88f, 0.8f, 1.0f};
    const float kerb[4] = {0.75f, 0.7f, 0.62f, 1.0f};
    const float brick[4] = {0.6f, 0.42f, 0.33f, 1.0f};
    const float steel[4] = {0.35f, 0.4f, 0.45f, 1.0f};
    const float body[4] = {0.62f, 0.3f, 0.22f, 1.0f};
    const float glass[4] = {0.12f, 0.15f, 0.22f, 1.0f};
    instance(instances[count++], 0.0f, -0.05f, 0.0f, 120.0f, 0.1f, 120.0f, white);
    const uint32_t first_plain = count;
    for (int dash = -8; dash <= 8; ++dash) {
        instance(instances[count++], (float)dash * 2.2f, 0.004f, 1.1f, 0.9f, 0.008f, 0.12f, paint);
        instance(instances[count++], (float)dash * 2.2f + 0.8f, 0.004f, -1.1f, 0.9f, 0.008f, 0.12f, paint);
    }
    instance(instances[count++], 0.0f, 0.04f, -2.3f, 90.0f, 0.08f, 0.12f, kerb);
    instance(instances[count++], 0.0f, 0.04f, 2.3f, 90.0f, 0.08f, 0.12f, kerb);
    for (int house = -3; house <= 3; ++house) {
        const float high = 0.7f + 0.35f * (float)((house + 3) % 3);
        instance(instances[count++], (float)house * 3.1f, 0.5f * high, -4.2f, 2.1f, high, 1.9f, brick);
        instance(instances[count++], (float)house * 3.1f + 1.3f, 0.6f, 2.7f, 0.05f, 1.2f, 0.05f, steel);
    }
    const uint32_t car = count;
    const float car_x = scene->car_speed * frames_left(frame) / STREET_SCALE;
    for (uint32_t part = 0u; part < CAR_BOXES; ++part) {
        const float *box = car_boxes[part];
        motions[count][0] = held ? 0.0f : scene->car_speed;
        instance(instances[count++], car_x + box[0], box[1], box[2], box[3], box[4], box[5],
            part == 0u ? body : glass);
    }
    assert(car + CAR_BOXES == count && count <= MAX_INSTANCES);
    BTBHGPUSceneGeometryBatch batches[2] = {
        cube_batch(smoke->cube, 0u, 1u),
        cube_batch(smoke->cube, first_plain, count - first_plain),
    };
    batches[0].albedo_texture = smoke->asphalt;
    batches[0].uv_scale_x = 20.0f;
    batches[0].uv_scale_y = 20.0f;
    batches[0].roughness = 0.95f;
    BTBHGPUScenePost post;
    memset(&post, 0, sizeof(post));
    post.tonemap_white = 1.0f;
    post.exposure = 1.0f;
    post.contrast = 1.0f;
    post.saturation = 1.0f;
    post.blur_curve = 1.0f;
    post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_ACES;
    post.upscale_mode = BTBH_GPU_SCENE_UPSCALE_FSR3;
    post.temporal_camera_near = camera.near_plane;
    post.temporal_camera_far = camera.far_plane;
    post.temporal_vertical_fov = camera.fov_y;
    post.temporal_frame_seconds = 1.0f / 60.0f;
    post.temporal_reactive_scale = 1.0f;
    post.temporal_reset = reset ? 1u : 0u;
    post.temporal_instance_motions = &motions[0][0];
    post.temporal_instance_motion_count = count;
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const BTBHGPUResult result = smoke_present_instances(
        smoke->window,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3],
        shader_paths[4], shader_paths[5], shader_paths[6], shader_paths[7],
        shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT,
        smoke->render_width,
        smoke->render_height,
        camera.view_projection,
        camera.right,
        camera.up,
        camera.position,
        &lighting,
        &post,
        &instances[0][0],
        count,
        count,
        batches,
        2u,
        40u, 60u, 90u, 255u,
        &report
    );
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "%s, frame %u: %s\n", scene->name, frame, report.message);
    }
    assert(result == BTBH_GPU_OK);
    *upscale_mode = report.upscale_mode;
    BTBHGPUTextureReport copied;
    assert(btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->frame, &copied) == BTBH_GPU_OK);
}

/* The scene's last moving frame, as the upscaler shows it on the way. NULL without FSR 3. */
static uint8_t *moving_picture(const SmokeWindow *smoke, const SceneCase *scene) {
    uint8_t upscale_mode = 0u;
    for (uint32_t frame = 0u; frame < MOVING_FRAMES; ++frame) {
        present_street(smoke, scene, frame, frame == 0u, frame == 0u, &upscale_mode);
    }
    return upscale_mode == BTBH_GPU_SCENE_UPSCALE_FSR3 ? read_texture(smoke->window, smoke->frame) : NULL;
}

/* The same moment held still until the upscaler has settled. */
static uint8_t *held_picture(const SmokeWindow *smoke, const SceneCase *scene) {
    uint8_t upscale_mode = 0u;
    for (uint32_t frame = 0u; frame < HELD_FRAMES; ++frame) {
        present_street(smoke, scene, MOVING_FRAMES - 1u, true, frame == 0u, &upscale_mode);
    }
    return upscale_mode == BTBH_GPU_SCENE_UPSCALE_FSR3 ? read_texture(smoke->window, smoke->frame) : NULL;
}

/* Where a pixel's error counts: 1 the ground round and behind the car (the car itself and its outline left out),
   2 the car, 0 the rest. */
static uint8_t *street_regions(const SmokeWindow *smoke, const SceneCase *scene) {
    const SmokeCamera camera = street_camera(smoke, scene, MOVING_FRAMES - 1u);
    float forward[3];
    cross3(camera.up, camera.right, forward);
    const float tangent = tanf(0.5f * CAMERA_FOV);
    const float aspect = (float)smoke->width / (float)smoke->height;
    uint8_t *regions = calloc((size_t)smoke->width * smoke->height, 1u);
    assert(regions != NULL);
    for (uint32_t y = 0u; y < smoke->height; ++y) {
        for (uint32_t x = 0u; x < smoke->width; ++x) {
            const float sx = (2.0f * ((float)x + 0.5f) / (float)smoke->width - 1.0f) * tangent * aspect;
            const float sy = (1.0f - 2.0f * ((float)y + 0.5f) / (float)smoke->height) * tangent;
            float ray[3];
            for (int axis = 0; axis < 3; ++axis) {
                ray[axis] = forward[axis] + sx * camera.right[axis] + sy * camera.up[axis];
            }
            uint8_t region = 0u;
            const float ground = -camera.position[1] / ray[1];
            const float gx = camera.position[0] + ground * ray[0];
            const float gz = camera.position[2] + ground * ray[2];
            if (ground > 0.0f && gx > -3.0f * STREET_SCALE && gx < 1.3f * STREET_SCALE && fabsf(gz) < 1.0f * STREET_SCALE) {
                region = 1u;
            }
            for (uint32_t part = 0u; part < CAR_BOXES; ++part) {
                float enter = 0.0f;
                float leave = 1e9f;
                for (int axis = 0; axis < 3; ++axis) {
                    const float half = STREET_SCALE * 0.5f * car_boxes[part][3 + axis] + 0.01f;
                    const float a = (STREET_SCALE * car_boxes[part][axis] - half - camera.position[axis]) / ray[axis];
                    const float b = (STREET_SCALE * car_boxes[part][axis] + half - camera.position[axis]) / ray[axis];
                    enter = fmaxf(enter, fminf(a, b));
                    leave = fminf(leave, fmaxf(a, b));
                }
                if (enter < leave) {
                    region = 2u;
                }
            }
            regions[y * smoke->width + x] = region;
        }
    }
    return regions;
}

typedef struct RegionError {
    double rmse;       /* of the luminance, 8-bit levels */
    double share;      /* of the pixels off by more than 12 levels, per cent */
} RegionError;

static RegionError region_error(const SmokeWindow *smoke, const uint8_t *a, const uint8_t *b, const uint8_t *regions,
    uint8_t region) {
    double sum = 0.0;
    double over = 0.0;
    double count = 0.0;
    for (size_t index = 0u; index < (size_t)smoke->width * smoke->height; ++index) {
        if (regions[index] != region) {
            continue;
        }
        double difference = 0.0;
        for (int channel = 0; channel < 3; ++channel) {
            const double weight = channel == 1 ? 0.6 : 0.2;
            difference += weight * ((double)a[index * 4u + channel] - (double)b[index * 4u + channel]);
        }
        sum += difference * difference;
        over += fabs(difference) > 12.0 ? 1.0 : 0.0;
        count += 1.0;
    }
    assert(count > 0.0);
    const RegionError error = {sqrt(sum / count), 100.0 * over / count};
    return error;
}

static SmokeWindow open_window(BTBHGPUDevice *device, uint32_t height, float render_scale) {
    SmokeWindow smoke;
    memset(&smoke, 0, sizeof(smoke));
    smoke.width = height * 16u / 9u;
    smoke.height = height;
    smoke.render_width = (uint32_t)((float)smoke.width * render_scale + 0.5f);
    smoke.render_height = (uint32_t)((float)smoke.height * render_scale + 0.5f);
    const BTBHGPUWindowDescriptor descriptor = {
        .title = "BTBH FSR 3 motion smoke",
        .width = smoke.width,
        .height = smoke.height,
        .hidden = 1,
        .high_pixel_density = 0,
    };
    BTBHGPUWindowReport report;
    memset(&report, 0, sizeof(report));
    smoke.window = btbh_gpu_window_create(&descriptor, &report);
    assert(smoke.window != NULL);
    assert(btbh_gpu_window_claim(device, smoke.window, &report) == BTBH_GPU_OK);
    smoke.cube = create_cube_wound(smoke.window, true);
    smoke.asphalt = create_asphalt(smoke.window);
    BTBHGPUTextureReport texture_report;
    smoke.frame = btbh_gpu_window_render_target_create(
        smoke.window, smoke.width, smoke.height, BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(smoke.frame != NULL);
    return smoke;
}

static void close_window(SmokeWindow *smoke) {
    btbh_gpu_texture_destroy(smoke->frame);
    btbh_gpu_texture_destroy(smoke->asphalt);
    btbh_gpu_custom_mesh_destroy(smoke->cube);
    btbh_gpu_window_destroy(smoke->window);
}

static void write_raw(const char *directory, const char *scene, const char *kind, const SmokeWindow *smoke,
    const uint8_t *pixels) {
    char path[1024];
    (void)snprintf(path, sizeof(path), "%s/%s-%s-%ux%u.raw", directory, scene, kind, smoke->width, smoke->height);
    FILE *file = fopen(path, "wb");
    assert(file != NULL);
    assert(fwrite(pixels, 4u, (size_t)smoke->width * smoke->height, file) == (size_t)smoke->width * smoke->height);
    fclose(file);
}

#define GROUND_LEVELS 6.5
#define REST_LEVELS 5.0
#define SHADOW_LEVELS 3.7

static int check(BTBHGPUDevice *device) {
    static const char *const names[] = {"car", "car-fast", "pan", "still"};
    SmokeWindow smoke = open_window(device, 1080u, 0.67f);
    uint32_t checked = 0u;
    for (uint32_t index = 0u; index < SCENE_COUNT; ++index) {
        const SceneCase *scene = &scene_cases[index];
        bool wanted = false;
        for (uint32_t name = 0u; name < 4u; ++name) {
            wanted = wanted || strcmp(scene->name, names[name]) == 0;
        }
        if (!wanted) {
            continue;
        }
        uint8_t *moving = moving_picture(&smoke, scene);
        if (moving == NULL) {
            fprintf(stderr, "skipped: no FSR 3 here\n");
            return SMOKE_SKIP;
        }
        uint8_t *held = held_picture(&smoke, scene);
        uint8_t *regions = street_regions(&smoke, scene);
        const double ground = region_error(&smoke, moving, held, regions, 1u).rmse;
        const double rest = region_error(&smoke, moving, held, regions, 0u).rmse;
        printf("%-9s behind the car %.2f levels, away from it %.2f\n", scene->name, ground, rest);
        fflush(stdout);
        assert(ground < GROUND_LEVELS);
        assert(rest < REST_LEVELS);
        free(regions);
        free(held);
        free(moving);
        ++checked;
    }
    assert(checked == 4u);
    close_window(&smoke);
    smoke = open_window(device, 2160u, 0.67f);
    for (uint32_t index = 0u; index < SCENE_COUNT; ++index) {
        const SceneCase *scene = &scene_cases[index];
        if (strcmp(scene->name, "car-slow") != 0) {
            continue;
        }
        uint8_t *moving = moving_picture(&smoke, scene);
        assert(moving != NULL);
        uint8_t *held = held_picture(&smoke, scene);
        uint8_t *regions = street_regions(&smoke, scene);
        const double ground = region_error(&smoke, moving, held, regions, 1u).rmse;
        printf("%-9s in its shadow %.2f levels (3840 x 2160)\n", scene->name, ground);
        fflush(stdout);
        assert(ground < SHADOW_LEVELS);
        free(regions);
        free(held);
        free(moving);
        ++checked;
    }
    assert(checked == 5u);
    close_window(&smoke);
    return 0;
}

static int measure(BTBHGPUDevice *device, const char *directory, uint32_t height, float render_scale,
    uint32_t scene_limit) {
    SmokeWindow smoke = open_window(device, height, render_scale);
    for (uint32_t index = 0u; index < scene_limit; ++index) {
        const SceneCase *scene = &scene_cases[index];
        uint8_t *moving = moving_picture(&smoke, scene);
        if (moving == NULL) {
            fprintf(stderr, "skipped: no FSR 3 here\n");
            return SMOKE_SKIP;
        }
        uint8_t *held = held_picture(&smoke, scene);
        uint8_t *regions = street_regions(&smoke, scene);
        const RegionError ground = region_error(&smoke, moving, held, regions, 1u);
        const RegionError car = region_error(&smoke, moving, held, regions, 2u);
        const RegionError rest = region_error(&smoke, moving, held, regions, 0u);
        printf("%-14s behind %6.2f (%5.2f %%)  car %6.2f (%5.2f %%)  rest %6.3f (%5.3f %%)\n", scene->name, ground.rmse,
            ground.share, car.rmse, car.share, rest.rmse, rest.share);
        if (strcmp(directory, "-") != 0) {
            write_raw(directory, scene->name, "moving", &smoke, moving);
            write_raw(directory, scene->name, "held", &smoke, held);
        }
        free(regions);
        free(held);
        free(moving);
    }
    close_window(&smoke);
    return 0;
}

int main(int argc, char **argv) {
    /* (A directory alone, `check <shader directory>`: the checks with another set of shaders.) */
    const char *shaders = argc > 2 ? argv[2] : BTBH_GPU_SMOKE_SHADER_DIR;
    for (int index = 0; index < 11; ++index) {
        (void)snprintf(shader_paths[index], sizeof(shader_paths[index]), "%s/%s%s", shaders, shader_names[index],
            SMOKE_SHADER_EXTENSION);
        FILE *file = fopen(shader_paths[index], "rb");
        if (file == NULL) {
            fprintf(stderr, "skipped: no shader %s\n", shader_paths[index]);
            return SMOKE_SKIP;
        }
        fclose(file);
    }
    (void)SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    const bool measuring = argc > 1 && strcmp(argv[1], "measure") == 0;
    const BTBHGPUDeviceDescriptor device_descriptor = {
        .backend = SMOKE_BACKEND,
        .required_features = BTBH_GPU_REQUIRED_FEATURES,
        .debug_mode = measuring ? 0 : 1,
    };
    BTBHGPUDeviceReport device_report;
    memset(&device_report, 0, sizeof(device_report));
    BTBHGPUDevice *device = btbh_gpu_device_create(&device_descriptor, &device_report);
    if (device == NULL) {
        fprintf(stderr, "skipped: no device (%s)\n", device_report.message);
        return SMOKE_SKIP;
    }
    const int status = !measuring ? check(device) :
        measure(device, argc > 3 ? argv[3] : "-", argc > 4 ? (uint32_t)atoi(argv[4]) : 1080u,
            argc > 5 ? (float)atof(argv[5]) : 0.67f, argc > 6 ? (uint32_t)atoi(argv[6]) : SCENE_COUNT);
    btbh_gpu_device_destroy(device);
    if (status == 0) {
        printf("btbh_gpu_fsr3_motion_smoke: passed\n");
    }
    return status;
}
