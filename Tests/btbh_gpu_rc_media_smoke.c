/* RFC 0039 (0.48.0): the radiance cascades work on the two fans a frame with a history reads, and take partly opaque
 * media. Rendered into a target through a kept view in a hidden window, on a debug device except when measuring.
 *
 * btbh_gpu_rc_media_smoke [bytes [<directory>]]
 *   Eight frames of a city at night while the field moves by whole texels and a glow moves, at Low and High, with
 *   source_tops 0 and 1, additive and not: two fans draw every pixel and every byte of the history as all four do
 *   (BTBH_DEBUG_RC_ALL_FANS). With a directory the frames are written there raw, to compare builds.
 *   Then media: clear ones (extinction 0) draw the field byte for byte as none; a band of smoke across the pillars'
 *   scene leaves exp(-extinction x its depth) of the light behind it, to 4 %, nothing changed in front of it; one below
 *   the ground's height is passed over; one of another size than the field is left out; the refusals keep what was set.
 *   Then the fast reconstruction (RFC 0040): HIGH without the filter's dispatch, LOW with it, both pictures close to the
 *   smooth ones; and smooth again, byte for byte.
 * btbh_gpu_rc_media_smoke old <shader directory> <directory>
 *   The same frames with an earlier release's shaders (0.10.0 or later), written there; then a render with media set is
 *   refused, naming the trace shader.
 * btbh_gpu_rc_media_smoke sizes <shader directory> <directory>
 *   One frame with a history of the city at sizes from 1920 x 1080 to 9 x 9, both tiers, additive and not, smooth
 *   and fast, with a set of shaders, written raw there: to compare two sets pixel for pixel.
 * btbh_gpu_rc_media_smoke bench <repeats> [<shader directory>]
 *   Each pass's GPU time (BTBH_DEBUG_RC_BENCH) in the city at 1920 x 1080: all four fans, two, two with media, and two
 *   with the fast reconstruction, ten rounds.
 *
 * It needs a GPU and the production shaders; with no device it is skipped (77). */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_smoke_message.h"
#include "btbh_gpu_smoke_meshes.h"
#include "btbh_gpu_internal.h"

#include <SDL3/SDL.h>

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SMOKE_SKIP 77
#define MAX_BOXES 96u
#define MAX_HOUSES 48u
#define MAX_EMITTERS 8u
#define FIELD_MAX 64u
#define FRAME_COUNT 8u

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
typedef char ShaderPaths[11][1024];
static ShaderPaths shader_paths;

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

static SmokeCamera look_at(const float eye[3], const float centre[3], float fov_y) {
    SmokeCamera camera;
    memset(&camera, 0, sizeof(camera));
    float forward[3] = { centre[0] - eye[0], centre[1] - eye[1], centre[2] - eye[2] };
    normalize3(forward);
    const float world_up[3] = { 0.0f, 1.0f, 0.0f };
    float side[3];
    float up[3];
    cross3(forward, world_up, side);
    normalize3(side);
    cross3(side, forward, up);
    const float view[16] = {
        side[0], up[0], -forward[0], 0.0f,
        side[1], up[1], -forward[1], 0.0f,
        side[2], up[2], -forward[2], 0.0f,
        -dot3(eye, side), -dot3(eye, up), dot3(eye, forward), 1.0f,
    };
    const float near_plane = 0.1f;
    const float far_plane = 60.0f;
    const float h = 1.0f / tanf(0.5f * fov_y);
    const float r = far_plane / (near_plane - far_plane);
    const float projection[16] = {
        h, 0.0f, 0.0f, 0.0f,
        0.0f, h, 0.0f, 0.0f,
        0.0f, 0.0f, r, -1.0f,
        0.0f, 0.0f, r * near_plane, 0.0f,
    };
    multiply(projection, view, camera.view_projection);
    memcpy(camera.right, side, sizeof(side));
    memcpy(camera.up, up, sizeof(up));
    memcpy(camera.position, eye, sizeof(camera.position));
    return camera;
}

/* A unit cube (-0.5..0.5), 24 floats a vertex, wound so the renderer takes its outsides for front faces. */
static BTBHGPUCustomMesh *create_cube(BTBHGPUWindow *window) {
    static const float faces[6][3] = {
        { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 },
    };
    float vertices[24][24];
    uint32_t indices[36];
    memset(vertices, 0, sizeof(vertices));
    for (uint32_t face = 0u; face < 6u; ++face) {
        const float *n = faces[face];
        float u[3] = { n[1], n[2], n[0] };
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
        const uint32_t reversed[6] = { base, base + 2u, base + 1u, base, base + 3u, base + 2u };
        memcpy(&indices[face * 6u], reversed, sizeof(reversed));
    }
    BTBHGPUCustomMeshReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUCustomMesh *mesh = smoke_custom_mesh_create(
        window, vertices, (uint32_t)sizeof(vertices), 24u, indices, 36u, &report);
    if (mesh == NULL) {
        fprintf(stderr, "cube: %s\n", report.message);
    }
    assert(mesh != NULL);
    return mesh;
}

/* The texture's bytes, RGBA (4 a texel), read back through SDL_GPU. */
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

static bool load_shader_paths(ShaderPaths *paths, const char *directory) {
    for (int index = 0; index < 11; ++index) {
        (void)snprintf((*paths)[index], sizeof((*paths)[index]), "%s/%s%s", directory, shader_names[index],
            SMOKE_SHADER_EXTENSION);
        FILE *file = fopen((*paths)[index], "rb");
        if (file == NULL) {
            fprintf(stderr, "skipped: no shader %s\n", (*paths)[index]);
            return false;
        }
        fclose(file);
    }
    return true;
}

static BTBHGPUSceneGeometryBatch cube_batch(BTBHGPUCustomMesh *cube) {
    BTBHGPUSceneGeometryBatch batch;
    memset(&batch, 0, sizeof(batch));
    batch.kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
    batch.custom_mesh = cube;
    batch.material_slot = -1;
    batch.instance_count = 1u;
    batch.albedo_red = 255u;
    batch.albedo_green = 255u;
    batch.albedo_blue = 255u;
    batch.albedo_alpha = 255u;
    batch.uv_scale_x = 1.0f;
    batch.uv_scale_y = 1.0f;
    batch.normal_scale = 1.0f;
    batch.roughness = 0.8f;
    batch.occlusion = 1.0f;
    batch.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS;
    batch.cull_mode = BTBH_GPU_SCENE_CULL_BACK;
    batch.stencil_pass = BTBH_GPU_SCENE_STENCIL_REPLACE;
    batch.spot_shadow_visible = 1u;
    return batch;
}

/* ---------------------------------------------------------------------------------------------- the scenes */

typedef struct House { float x0, z0, x1, z1, top; } House;

typedef enum Place { PLACE_PILLARS = 0, PLACE_CITY = 1 } Place;

typedef struct Options {
    const char *name;
    Place place;
    BTBHGPUSceneRadianceCascadesTier tier;
    bool additive;
    uint8_t source_tops;
} Options;

typedef struct Scene {
    SmokeCamera camera;
    BTBHGPUSceneLighting lighting;
    BTBHGPUScenePost post;
    float instances[MAX_BOXES][24];
    BTBHGPUSceneGeometryBatch batches[MAX_BOXES];
    uint32_t count;
    House houses[MAX_HOUSES];
    uint32_t house_count;
    BTBHGPUSceneRadianceEmitter emitters[MAX_EMITTERS];
    uint32_t emitter_count;
    float samples[FIELD_MAX * FIELD_MAX * 2u];
} Scene;

static uint64_t field_revision;

static void add_box(Scene *scene, BTBHGPUSceneGeometryBatch batch, float x0, float y0, float z0, float x1, float y1,
    float z1, float grey) {
    assert(scene->count < MAX_BOXES);
    const uint32_t index = scene->count++;
    float *instance = scene->instances[index];
    memset(instance, 0, 24u * sizeof(float));
    instance[0] = x1 - x0;
    instance[5] = y1 - y0;
    instance[10] = z1 - z0;
    instance[12] = 0.5f * (x0 + x1);
    instance[13] = 0.5f * (y0 + y1);
    instance[14] = 0.5f * (z0 + z1);
    instance[15] = 1.0f;
    instance[16] = instance[17] = instance[18] = grey;
    instance[19] = 1.0f;
    batch.first_instance = index;
    scene->batches[index] = batch;
}

static void add_house(Scene *scene, BTBHGPUCustomMesh *cube, float x0, float z0, float x1, float z1, float top) {
    assert(scene->house_count < MAX_HOUSES);
    scene->houses[scene->house_count++] = (House){ x0, z0, x1, z1, top };
    add_box(scene, cube_batch(cube), x0, 0.0f, z0, x1, top, z1, 0.65f);
}

static void add_lamp(Scene *scene, BTBHGPUCustomMesh *cube, float x, float z, float energy) {
    BTBHGPUSceneGeometryBatch glow = cube_batch(cube);
    glow.emission_red = 255u;
    glow.emission_green = 190u;
    glow.emission_blue = 120u;
    glow.emission_energy = energy;
    add_box(scene, glow, x - 0.3f, 0.5f, z - 0.3f, x + 0.3f, 0.6f, z + 0.3f, 0.85f);
}

static void add_emitter(Scene *scene, float x, float y, float z, float radius, float energy, float red, float green,
    float blue) {
    assert(scene->emitter_count < MAX_EMITTERS);
    BTBHGPUSceneRadianceEmitter *emitter = &scene->emitters[scene->emitter_count++];
    memset(emitter, 0, sizeof(*emitter));
    emitter->stable_id = scene->emitter_count;
    emitter->position_x = x;
    emitter->position_y = y;
    emitter->position_z = z;
    emitter->radius = radius;
    emitter->height = 0.5f;
    emitter->red = red;
    emitter->green = green;
    emitter->blue = blue;
    emitter->energy = energy;
    emitter->direction_z = 1.0f;
    emitter->inner_cutoff = -1.0f;
    emitter->outer_cutoff = -2.0f;
    emitter->shape = BTBH_GPU_SCENE_RADIANCE_EMITTER_DISK;
}

/* The occlusion field as Be The Bullet Hell v2 writes it (btbh_gpu_rc_tops_smoke.c, build_field): 0 and the house's
   top where a texel's centre is in a house, elsewhere the distance to the nearest inside centre, and its top. */
static void build_field(Scene *scene, float origin_x, float origin_z, float cell, uint32_t size) {
    static uint8_t inside[FIELD_MAX * FIELD_MAX];
    for (uint32_t texel = 0u; texel < size * size; ++texel) {
        const float x = origin_x + ((float)(texel % size) + 0.5f) * cell;
        const float z = origin_z + ((float)(texel / size) + 0.5f) * cell;
        inside[texel] = 0u;
        for (uint32_t index = 0u; index < scene->house_count; ++index) {
            const House *house = &scene->houses[index];
            if (x > house->x0 && x < house->x1 && z > house->z0 && z < house->z1) {
                inside[texel] = (uint8_t)(index + 1u);
            }
        }
    }
    for (uint32_t texel = 0u; texel < size * size; ++texel) {
        float nearest = 1.0e6f;
        float top = 0.0f;
        for (uint32_t other = 0u; other < size * size; ++other) {
            if (inside[other] == 0u) {
                continue;
            }
            const float dx = (float)(texel % size) - (float)(other % size);
            const float dz = (float)(texel / size) - (float)(other / size);
            const float distance = (dx * dx + dz * dz) * cell * cell;
            if (distance < nearest) {
                nearest = distance;
                top = scene->houses[inside[other] - 1u].top;
            }
        }
        scene->samples[texel * 2u] = nearest < 1.0e6f ? sqrtf(nearest) : 1.0e6f;
        scene->samples[texel * 2u + 1u] = top;
    }
}

/* `frame` moves the city's shot by a quarter of a unit each and the field by whole texels now and then. */
static void build_scene(BTBHGPUCustomMesh *cube, const Options *options, uint32_t frame, Scene *scene) {
    memset(scene, 0, sizeof(*scene));
    const float eye[3] = { 0.0f, 26.0f, 10.0f };
    const float centre[3] = { 0.0f, 0.0f, 0.0f };
    scene->camera = look_at(eye, centre, 0.85f);
    BTBHGPUSceneLighting *lighting = &scene->lighting;
    lighting->ambient_red = 0.6f;
    lighting->ambient_green = 0.7f;
    lighting->ambient_blue = 1.0f;
    lighting->ambient_energy = 0.04f;
    lighting->directional_y = -1.0f;
    lighting->directional_red = lighting->directional_green = lighting->directional_blue = 1.0f;
    lighting->spot_range = 8.0f;
    lighting->spot_falloff = 1.0f;
    lighting->spot_inner_cutoff = 1.0f;

    add_box(scene, cube_batch(cube), -24.0f, -0.5f, -24.0f, 24.0f, 0.0f, 24.0f, 0.55f);
    if (options->place == PLACE_PILLARS) {
        /* One light three texels wide, and pillars a unit wide at uneven angles round it. */
        add_emitter(scene, 0.25f, 0.3f, 0.25f, options->tier == BTBH_GPU_SCENE_RC_LOW ? 1.5f : 0.75f, 12.0f, 1.0f, 0.75f,
            0.45f);
        static const float pillars[7][2] = {
            { 3.0f, 1.0f }, { 2.0f, -4.0f }, { -3.0f, -2.0f }, { -5.0f, 3.0f }, { 1.0f, 5.0f }, { 6.0f, -3.0f },
            { -1.0f, -6.0f }
        };
        for (uint32_t index = 0u; index < 7u; ++index) {
            const float x = pillars[index][0];
            const float z = pillars[index][1];
            add_house(scene, cube, x, z, x + 1.0f, z + 1.0f, 0.735f);
        }
    } else {
        /* Blocks of 4 x 4 units, streets of 2, one to three storeys, an open square in the middle; a lamp at every
           other crossing, a fire on a low roof, coloured glows in the streets and a shot on the square. */
        for (int32_t row = -2; row <= 2; ++row) {
            for (int32_t column = -2; column <= 2; ++column) {
                if (row == 0 && column == 0) {
                    continue;
                }
                const float x = (float)column * 6.0f - 2.0f;
                const float z = (float)row * 6.0f - 2.0f;
                const int32_t storeys = (row * 7 + column * 3 + 40) % 3 + 1;
                add_house(scene, cube, x, z, x + 4.0f, z + 4.0f, 0.35f * (float)storeys + 0.035f);
            }
        }
        for (int32_t crossing = 0; crossing < 16; ++crossing) {
            const int32_t row = crossing / 4;
            const int32_t column = crossing % 4;
            if (((row + column) & 1) == 0) {
                add_lamp(scene, cube, (float)column * 6.0f - 9.0f, (float)row * 6.0f - 9.0f, 2.0f);
            }
        }
        add_emitter(scene, -2.5f + 0.25f * (float)frame, 0.55f, 0.5f, 0.45f, 3.0f, 1.0f, 0.75f, 0.45f);
        add_emitter(scene, 3.0f, 0.3f, 7.0f, 0.4f, 4.0f, 0.2f, 0.6f, 1.0f);
        add_emitter(scene, -9.0f, 0.3f, 2.0f, 0.4f, 4.0f, 1.0f, 0.2f, 0.5f);
        add_emitter(scene, 5.0f, 0.4f, -6.0f, 0.6f, 5.0f, 1.0f, 0.45f, 0.15f);
    }
    if (options->source_tops != 0u) {
        for (uint32_t index = 0u; index < scene->emitter_count; ++index) {
            scene->emitters[index].top_above = 0.1f;
        }
    }

    BTBHGPUScenePost *post = &scene->post;
    post->tonemap_white = 1.0f;
    post->exposure = 1.0f;
    post->contrast = 1.0f;
    post->saturation = 1.0f;
    post->blur_curve = 1.0f;
    post->tonemap_mode = BTBH_GPU_SCENE_TONEMAP_REINHARD;
    post->upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
    BTBHGPUSceneRadianceCascades *cascades = &post->radiance_cascades;
    cascades->tier = options->tier;
    cascades->auto_frame_budget_milliseconds = 16.0f;
    cascades->indirect_intensity = 1.0f;
    cascades->hero_omni_emitter_index = -1;
    cascades->invalidate = frame == 0u ? 1u : 0u;
    cascades->additive = options->additive ? 1u : 0u;
    cascades->source_tops = options->source_tops;
    const bool low = options->tier == BTBH_GPU_SCENE_RC_LOW;
    const float cell = low ? 1.0f : 0.5f;
    const uint32_t size = low ? 32u : 64u;
    const float half = 0.5f * cell * (float)size;
    const float origin_x = -half + cell * (frame >= 3u ? 1.0f : 0.0f);
    const float origin_z = -half - cell * (frame >= 5u ? 2.0f : 0.0f);
    build_field(scene, origin_x, origin_z, cell, size);
    cascades->occlusion_cascade_count = 1u;
    cascades->occlusion_cascades[0].origin_world_x = origin_x;
    cascades->occlusion_cascades[0].origin_world_z = origin_z;
    cascades->occlusion_cascades[0].cell_size = cell;
    cascades->occlusion_cascades[0].width = size;
    cascades->occlusion_cascades[0].height = size;
    cascades->occlusion_cascades[0].revision = ++field_revision;
    cascades->occlusion_cascades[0].samples = scene->samples;
    cascades->emitters = scene->emitters;
    cascades->emitter_count = scene->emitter_count;
}

/* ----------------------------------------------------------------------------------------------- rendering */

typedef struct SmokeWindow {
    BTBHGPUWindow *window;
    BTBHGPUCustomMesh *cube;
    BTBHGPUTexture *target;
    uint32_t width;
    uint32_t height;
} SmokeWindow;

static void set_switch(const char *name, const char *value) {
    if (value == NULL) {
        assert(SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), name));
    } else {
        assert(SDL_SetEnvironmentVariable(SDL_GetEnvironment(), name, value, true));
    }
}

static BTBHGPUSceneReport render_expecting(SmokeWindow *smoke, const Options *options, uint32_t frame,
    BTBHGPUResult expected) {
    static Scene scene;
    build_scene(smoke->cube, options, frame, &scene);
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    /* A kept view: a plain render to a target has no cascades' history, and the fresh fans only exist with one. */
    const BTBHGPUSceneTargetView view = { .view_id = 1u };
    const BTBHGPUResult result = btbh_gpu_window_scene_render_to_target_view(
        smoke->window, smoke->target,
        shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3], shader_paths[4], shader_paths[5],
        shader_paths[6], shader_paths[7], shader_paths[8], shader_paths[9], shader_paths[10],
        SMOKE_SHADER_FORMAT, smoke->width, smoke->height,
        scene.camera.view_projection, scene.camera.right, scene.camera.up, scene.camera.position,
        &scene.lighting, &scene.post, &scene.instances[0][0], scene.count, scene.count, scene.batches,
        NULL, NULL, scene.count, 12u, 14u, 20u, 255u, &view, &report
    );
    if (expected != BTBH_GPU_OK) {
        assert(result == expected);
        return report;
    }
    if (result != BTBH_GPU_OK || report.radiance_cascades.active_tier != options->tier) {
        fprintf(stderr, "%s: result %d, cascades tier %d (fallback %d): %s\n", options->name, (int)result,
            (int)report.radiance_cascades.active_tier, (int)report.radiance_cascades.fallback_reason, report.message);
    }
    assert(result == BTBH_GPU_OK);
    assert(report.radiance_cascades.active_tier == options->tier);
    /* Every frame but a sequence's first has a history, or what is compared and measured isn't what it says. */
    const uint32_t history = report.radiance_cascades.pass_telemetry.temporal_history_valid;
    if (history != (frame > 0u ? 1u : 0u)) {
        fprintf(stderr, "%s: frame %u: history %u\n", options->name, frame, history);
    }
    assert(history == (frame > 0u ? 1u : 0u));
    return report;
}

static void render(SmokeWindow *smoke, const Options *options, uint32_t frame) {
    (void)render_expecting(smoke, options, frame, BTBH_GPU_OK);
}

/* ------------------------------------------------------------------------------------------------- bytes */

typedef struct Sequence {
    float fans[FRAME_COUNT]; /* 2 or 4: how many fans the frame's trace and merges worked on */
    uint8_t *images[FRAME_COUNT];
    void *fields[FRAME_COUNT]; /* the history each frame wrote; NULL where the build has no BTBH_DEBUG_RC_DUMP */
    size_t field_size;
} Sequence;

static Sequence render_sequence(SmokeWindow *smoke, const Options *options, const char *dump) {
    Sequence sequence;
    memset(&sequence, 0, sizeof(sequence));
    for (uint32_t frame = 0u; frame < FRAME_COUNT; ++frame) {
        (void)SDL_RemovePath(dump);
        set_switch("BTBH_DEBUG_RC_DUMP", dump);
        render(smoke, options, frame);
        set_switch("BTBH_DEBUG_RC_DUMP", NULL);
        sequence.images[frame] = read_texture(smoke->window, smoke->target);
        size_t size = 0u;
        uint8_t *both = SDL_LoadFile(dump, &size);
        if (both != NULL) {
            const size_t field_size = (size - sizeof(float)) / 2u;
            sequence.field_size = field_size;
            sequence.fields[frame] = malloc(field_size);
            assert(sequence.fields[frame] != NULL);
            memcpy(sequence.fields[frame], both + field_size, field_size);
            memcpy(&sequence.fans[frame], both + field_size * 2u, sizeof(float));
            SDL_free(both);
        }
    }
    (void)SDL_RemovePath(dump);
    return sequence;
}

static void free_sequence(Sequence *sequence) {
    for (uint32_t frame = 0u; frame < FRAME_COUNT; ++frame) {
        free(sequence->images[frame]);
        free(sequence->fields[frame]);
    }
}

/* Frames whose picture, and whose history, differ. */
static void compare(const SmokeWindow *smoke, const Sequence *a, const Sequence *b, uint32_t *pictures,
    uint32_t *fields) {
    *pictures = 0u;
    *fields = 0u;
    for (uint32_t frame = 0u; frame < FRAME_COUNT; ++frame) {
        *pictures += memcmp(a->images[frame], b->images[frame], (size_t)smoke->width * smoke->height * 4u) != 0;
        *fields += a->fields[frame] != NULL && b->fields[frame] != NULL &&
            memcmp(a->fields[frame], b->fields[frame], a->field_size) != 0;
    }
}

/* fresh: the shaders know the two fans (0.48.0 or later); with older ones every frame works on all four. */
static void check_bytes(SmokeWindow *smoke, const char *directory, bool fresh) {
    char dump[1200];
    (void)snprintf(dump, sizeof(dump), "%sbtbh-rc-bytes-%llu.bin", SDL_GetPrefPath("btbh", "rc-media-smoke"),
        (unsigned long long)SDL_GetTicksNS());
    uint32_t failures = 0u;
    for (uint32_t index = 0u; index < 8u; ++index) {
        char name[64];
        Options options = {
            .name = name,
            .place = PLACE_CITY,
            .tier = (index & 1u) != 0u ? BTBH_GPU_SCENE_RC_HIGH : BTBH_GPU_SCENE_RC_LOW,
            .source_tops = (index & 2u) != 0u ? 1u : 0u,
            .additive = (index & 4u) == 0u,
        };
        (void)snprintf(name, sizeof(name), "%s-tops%u-%s", (index & 1u) != 0u ? "high" : "low", options.source_tops,
            options.additive ? "additive" : "on");
        Sequence two = render_sequence(smoke, &options, dump);
        Sequence again = render_sequence(smoke, &options, dump);
        set_switch("BTBH_DEBUG_RC_ALL_FANS", "1");
        Sequence all = render_sequence(smoke, &options, dump);
        set_switch("BTBH_DEBUG_RC_ALL_FANS", NULL);
        uint32_t counts[4];
        compare(smoke, &two, &again, &counts[0], &counts[1]);
        compare(smoke, &two, &all, &counts[2], &counts[3]);
        for (uint32_t frame = 0u; frame < FRAME_COUNT; ++frame) {
            assert(two.fields[frame] != NULL && all.fields[frame] != NULL);
            /* The first frame has no history. */
            assert(two.fans[frame] == (fresh && frame > 0u ? 2.0f : 4.0f));
            assert(all.fans[frame] == 4.0f);
        }
        printf("%-22s %u frames; differing pictures/histories: again %u/%u, all four fans %u/%u\n", name, FRAME_COUNT,
            counts[0], counts[1], counts[2], counts[3]);
        for (uint32_t count = 0u; count < 4u; ++count) {
            failures += counts[count];
        }
        if (directory != NULL) {
            for (uint32_t frame = 0u; frame < FRAME_COUNT; ++frame) {
                char path[1200];
                (void)snprintf(path, sizeof(path), "%s/%s-%u.rgba", directory, name, frame);
                assert(SDL_SaveFile(path, two.images[frame], (size_t)smoke->width * smoke->height * 4u));
            }
        }
        free_sequence(&two);
        free_sequence(&again);
        free_sequence(&all);
    }
    assert(failures == 0u);
}

/* --------------------------------------------------------------------------------------------------- media */

/* A quarter's light (rotation 0 looks along +x: light from the east) at a texel of the finish's quadrants, rgb summed. */
static double quadrant_light(const uint16_t *field, uint32_t size, uint32_t rotation, uint32_t x, uint32_t y) {
    const uint16_t *texel = &field[((size_t)(rotation * size + y) * size + x) * 4u];
    double sum = 0.0;
    for (uint32_t channel = 0u; channel < 3u; ++channel) {
        const uint32_t bits = texel[channel];
        const int exponent = (int)((bits >> 10u) & 31u);
        const double mantissa = (double)(bits & 1023u) / 1024.0;
        assert(exponent < 31);
        sum += exponent == 0 ? ldexp(mantissa, -14) : ldexp(1.0 + mantissa, exponent - 15);
    }
    return sum;
}

/* The finish's quadrants of the pillars' scene with a band of smoke over x in [-6, -4) (NULL: no media at all). */
static uint16_t *render_media(SmokeWindow *smoke, BTBHGPUSceneRadianceCascadesTier tier, const float *extinction,
    float top, const char *dump, uint32_t *size) {
    const Options options = { .name = "media", .place = PLACE_PILLARS, .tier = tier, .additive = true };
    const uint32_t cells = tier == BTBH_GPU_SCENE_RC_LOW ? 32u : 64u;
    static float samples[FIELD_MAX * FIELD_MAX * 2u];
    for (uint32_t texel = 0u; texel < cells * cells; ++texel) {
        const float x = -16.0f + ((float)(texel % cells) + 0.5f) * (32.0f / (float)cells);
        samples[texel * 2u] = extinction != NULL && x > -6.0f && x < -4.0f ? *extinction : 0.0f;
        samples[texel * 2u + 1u] = top;
    }
    const BTBHGPUSceneRadianceCascadesMedia media = { .width = cells, .height = cells, .samples = samples };
    assert(btbh_gpu_window_scene_set_radiance_cascades_media(smoke->window, extinction != NULL ? &media : NULL, NULL) ==
        BTBH_GPU_OK);
    set_switch("BTBH_DEBUG_RC_DUMP", dump);
    render(smoke, &options, 0u);
    set_switch("BTBH_DEBUG_RC_DUMP", NULL);
    assert(btbh_gpu_window_scene_set_radiance_cascades_media(smoke->window, NULL, NULL) == BTBH_GPU_OK);
    size_t bytes = 0u;
    uint16_t *field = SDL_LoadFile(dump, &bytes);
    assert(field != NULL);
    (void)SDL_RemovePath(dump);
    *size = (uint32_t)lround(sqrt((double)bytes / 2.0 / 32.0));
    return field;
}

static void check_media(SmokeWindow *smoke) {
    char dump[1200];
    (void)snprintf(dump, sizeof(dump), "%sbtbh-rc-media-%llu.bin", SDL_GetPrefPath("btbh", "rc-media-smoke"),
        (unsigned long long)SDL_GetTicksNS());
    uint32_t failures = 0u;
    for (uint32_t tier_index = 0u; tier_index < 2u; ++tier_index) {
        const BTBHGPUSceneRadianceCascadesTier tier =
            tier_index == 0u ? BTBH_GPU_SCENE_RC_LOW : BTBH_GPU_SCENE_RC_HIGH;
        const float clear = 0.0f;
        const float extinctions[3] = { 0.2f, 0.7f, 2.0f };
        uint32_t size = 0u;
        uint16_t *none = render_media(smoke, tier, NULL, 1.0f, dump, &size);
        uint16_t *empty = render_media(smoke, tier, &clear, 1.0f, dump, &size);
        const double per_unit = (double)size / 32.0;
        /* West of the light at the origin, on its row, looking east (rotation 0): behind the band and in front. */
        const uint32_t row = (uint32_t)(16.25 * per_unit);
        const uint32_t first = (uint32_t)(6.0 * per_unit);
        const uint32_t count = (uint32_t)(2.0 * per_unit);
        const uint32_t front = (uint32_t)(13.0 * per_unit);
        double behind_none = 0.0;
        double behind_empty = 0.0;
        for (uint32_t x = first; x < first + count; ++x) {
            behind_none += quadrant_light(none, size, 0u, x, row);
            behind_empty += quadrant_light(empty, size, 0u, x, row);
        }
        assert(behind_none > 0.0);
        const bool same = memcmp(none, empty, (size_t)size * size * 32u) == 0;
        printf("media %-4s clear: %s (%.4f of the light without)", tier_index == 0u ? "low" : "high",
            same ? "the same bytes" : "DIFFERENT", behind_empty / behind_none);
        failures += same ? 0u : 1u;
        for (uint32_t index = 0u; index < 3u; ++index) {
            uint16_t *smoked = render_media(smoke, tier, &extinctions[index], 1.0f, dump, &size);
            uint16_t *below = render_media(smoke, tier, &extinctions[index], -1.0f, dump, &size);
            double behind = 0.0;
            double passed = 0.0;
            for (uint32_t x = first; x < first + count; ++x) {
                behind += quadrant_light(smoked, size, 0u, x, row);
                passed += quadrant_light(below, size, 0u, x, row);
            }
            const double share = behind / behind_empty;
            const double expected = exp(-2.0 * (double)extinctions[index]);
            const double in_front = quadrant_light(smoked, size, 0u, front, row) /
                quadrant_light(empty, size, 0u, front, row);
            printf("; %.1f: %.4f (exp %.4f), in front %.4f, passed over %.4f", (double)extinctions[index], share,
                expected, in_front, passed / behind_empty);
            failures += fabs(share - expected) > 0.04;
            failures += fabs(in_front - 1.0) > 0.001;
            failures += fabs(passed / behind_empty - 1.0) > 0.001;
            SDL_free(smoked);
            SDL_free(below);
        }
        printf("\n");
        SDL_free(none);
        SDL_free(empty);
    }
    /* Media of another size than the field are left out: the picture is as without. */
    {
        const Options options = { .name = "other size", .place = PLACE_PILLARS, .tier = BTBH_GPU_SCENE_RC_HIGH,
            .additive = true };
        render(smoke, &options, 0u);
        uint8_t *without = read_texture(smoke->window, smoke->target);
        const float thick[8] = { 5.0f, 9.0f, 5.0f, 9.0f, 5.0f, 9.0f, 5.0f, 9.0f };
        const BTBHGPUSceneRadianceCascadesMedia other = { .width = 2u, .height = 2u, .samples = thick };
        assert(btbh_gpu_window_scene_set_radiance_cascades_media(smoke->window, &other, NULL) == BTBH_GPU_OK);
        render(smoke, &options, 0u);
        uint8_t *with = read_texture(smoke->window, smoke->target);
        failures += memcmp(without, with, (size_t)smoke->width * smoke->height * 4u) != 0;
        assert(btbh_gpu_window_scene_set_radiance_cascades_media(smoke->window, NULL, NULL) == BTBH_GPU_OK);
        free(without);
        free(with);
    }
    float bad[2] = { -0.1f, 1.0f };
    BTBHGPUSceneRadianceCascadesMedia media = { .width = 1u, .height = 1u, .samples = bad };
    BTBHGPUSceneReport report;
    failures += btbh_gpu_window_scene_set_radiance_cascades_media(smoke->window, &media, &report) !=
        BTBH_GPU_INVALID_ARGUMENT;
    bad[0] = NAN;
    failures += btbh_gpu_window_scene_set_radiance_cascades_media(smoke->window, &media, &report) !=
        BTBH_GPU_INVALID_ARGUMENT;
    media.samples = NULL;
    failures += btbh_gpu_window_scene_set_radiance_cascades_media(smoke->window, &media, &report) !=
        BTBH_GPU_INVALID_ARGUMENT;
    failures += btbh_gpu_window_scene_set_radiance_cascades_media(NULL, NULL, &report) != BTBH_GPU_INVALID_ARGUMENT;
    printf("media refusals: %s\n", report.message);
    if (failures != 0u) {
        fprintf(stderr, "media: %u checks failed\n", failures);
    }
    assert(failures == 0u);
}

static void check_old_shaders(SmokeWindow *smoke, const char *shader_directory) {
    const Options options = { .name = "old shaders", .place = PLACE_CITY, .tier = BTBH_GPU_SCENE_RC_HIGH,
        .additive = true };
    static float samples[FIELD_MAX * FIELD_MAX * 2u];
    const BTBHGPUSceneRadianceCascadesMedia media = { .width = 64u, .height = 64u, .samples = samples };
    assert(btbh_gpu_window_scene_set_radiance_cascades_media(smoke->window, &media, NULL) == BTBH_GPU_OK);
    const BTBHGPUSceneReport report = render_expecting(smoke, &options, 0u, BTBH_GPU_INVALID_ARGUMENT);
    assert(btbh_gpu_window_scene_set_radiance_cascades_media(smoke->window, NULL, NULL) == BTBH_GPU_OK);
    char trace_path[1200];
    (void)snprintf(trace_path, sizeof(trace_path), "%s/production_hrc_trace.comp", shader_directory);
    printf("old shaders, media: refused: %s\n", report.message);
    assert(smoke_message_names(report.message, sizeof(report.message), trace_path));
}

/* ----------------------------------------------------------------------------------------- cost */

static void set_fast(SmokeWindow *smoke, bool fast) {
    assert(btbh_gpu_window_scene_set_radiance_cascades_reconstruction(smoke->window,
        fast ? BTBH_GPU_SCENE_RC_RECONSTRUCTION_FAST : BTBH_GPU_SCENE_RC_RECONSTRUCTION_SMOOTH, NULL) == BTBH_GPU_OK);
}

/* The mean difference of two pictures, in 8-bit levels a channel. */
static double mean_difference(const SmokeWindow *smoke, const uint8_t *a, const uint8_t *b) {
    const size_t count = (size_t)smoke->width * smoke->height * 4u;
    double sum = 0.0;
    for (size_t index = 0u; index < count; ++index) {
        sum += abs((int)a[index] - (int)b[index]);
    }
    return sum / (double)count;
}

static void check_reconstruction(SmokeWindow *smoke) {
    for (uint32_t index = 0u; index < 4u; ++index) {
        const Options options = {
            .name = "reconstruction",
            .place = PLACE_CITY,
            .tier = (index & 1u) != 0u ? BTBH_GPU_SCENE_RC_HIGH : BTBH_GPU_SCENE_RC_LOW,
            .source_tops = 1u,
            .additive = (index & 2u) == 0u,
        };
        const bool high = options.tier == BTBH_GPU_SCENE_RC_HIGH;
        uint8_t *images[3];
        for (uint32_t pass = 0u; pass < 3u; ++pass) {
            set_fast(smoke, pass == 1u);
            render(smoke, &options, 0u);
            const BTBHGPUSceneReport report = render_expecting(smoke, &options, 1u, BTBH_GPU_OK);
            assert(report.radiance_cascades.pass_telemetry.reconstruct_dispatch_count == (pass == 1u && high ? 0u : 1u));
            assert(report.radiance_cascades.internal_width == (high ? smoke->width : smoke->width / 4u));
            images[pass] = read_texture(smoke->window, smoke->target);
        }
        const double fast = mean_difference(smoke, images[0], images[1]);
        const double again = mean_difference(smoke, images[0], images[2]);
        printf("reconstruction %-4s %-8s fast against smooth: %.3f levels; smooth again: %.3f\n", high ? "high" : "low",
            options.additive ? "additive" : "on", fast, again);
        assert(fast > 0.0 && fast < 2.0);
        assert(again == 0.0);
        for (uint32_t pass = 0u; pass < 3u; ++pass) {
            free(images[pass]);
        }
    }
    BTBHGPUSceneReport report;
    assert(btbh_gpu_window_scene_set_radiance_cascades_reconstruction(smoke->window,
        (BTBHGPUSceneRadianceCascadesReconstruction)2, &report) == BTBH_GPU_INVALID_ARGUMENT);
    assert(btbh_gpu_window_scene_set_radiance_cascades_reconstruction(NULL,
        BTBH_GPU_SCENE_RC_RECONSTRUCTION_FAST, &report) == BTBH_GPU_INVALID_ARGUMENT);
}

static void write_sizes(SmokeWindow *smoke, const char *directory) {
    static const uint32_t sizes[6][2] = {
        { 1920u, 1080u }, { 1280u, 800u }, { 641u, 359u }, { 250u, 133u }, { 40u, 23u }, { 9u, 9u }
    };
    BTBHGPUTexture *kept = smoke->target;
    const uint32_t kept_size[2] = { smoke->width, smoke->height };
    for (uint32_t index = 0u; index < 6u * 8u; ++index) {
        smoke->width = sizes[index / 8u][0];
        smoke->height = sizes[index / 8u][1];
        BTBHGPUTextureReport texture_report;
        smoke->target = btbh_gpu_window_render_target_create(smoke->window, smoke->width, smoke->height,
            BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
        assert(smoke->target != NULL);
        const Options options = {
            .name = "size",
            .place = PLACE_CITY,
            .tier = (index & 1u) != 0u ? BTBH_GPU_SCENE_RC_HIGH : BTBH_GPU_SCENE_RC_LOW,
            .source_tops = 1u,
            .additive = (index & 2u) == 0u,
        };
        set_fast(smoke, (index & 4u) != 0u);
        render(smoke, &options, 0u);
        render(smoke, &options, 1u);
        uint8_t *image = read_texture(smoke->window, smoke->target);
        char path[1200];
        (void)snprintf(path, sizeof(path), "%s/%ux%u-%s-%s%s.rgba", directory, smoke->width, smoke->height,
            (index & 1u) != 0u ? "high" : "low", options.additive ? "additive" : "on",
            (index & 4u) != 0u ? "-fast" : "");
        assert(SDL_SaveFile(path, image, (size_t)smoke->width * smoke->height * 4u));
        free(image);
        btbh_gpu_texture_destroy(smoke->target);
    }
    set_fast(smoke, false);
    smoke->target = kept;
    smoke->width = kept_size[0];
    smoke->height = kept_size[1];
}

/* With a shader directory: two fans, smooth and fast, two rounds, to run sets of shaders in turn. */
static void measure(SmokeWindow *smoke, const char *repeats, bool set) {
    static const char *const modes[4] = { "all", "two", "media", "fast" };
    /* Four clouds six units wide, everywhere else clear: every step reads the medium. */
    static float smoke_samples[FIELD_MAX * FIELD_MAX * 2u];
    for (uint32_t round = 0u; round < (set ? 2u : 10u); ++round) {
        for (uint32_t index = 0u; index < 8u; ++index) {
            const uint32_t mode = (index / 2u + round) % 4u;
            if (set && mode != 1u && mode != 3u) {
                continue;
            }
            const Options options = {
                .name = "city",
                .place = PLACE_CITY,
                .tier = (index & 1u) != 0u ? BTBH_GPU_SCENE_RC_HIGH : BTBH_GPU_SCENE_RC_LOW,
                .source_tops = 1u,
                .additive = true,
            };
            set_switch("BTBH_DEBUG_RC_ALL_FANS", mode == 0u ? "1" : NULL);
            const uint32_t cells = options.tier == BTBH_GPU_SCENE_RC_LOW ? 32u : 64u;
            for (uint32_t texel = 0u; texel < cells * cells; ++texel) {
                const float x = fabsf(((float)(texel % cells) + 0.5f) * 32.0f / (float)cells - 16.0f) - 7.0f;
                const float z = fabsf(((float)(texel / cells) + 0.5f) * 32.0f / (float)cells - 16.0f) - 7.0f;
                smoke_samples[texel * 2u] = x * x + z * z < 9.0f ? 0.3f : 0.0f;
                smoke_samples[texel * 2u + 1u] = 2.0f;
            }
            const BTBHGPUSceneRadianceCascadesMedia media = {
                .width = cells, .height = cells, .samples = smoke_samples
            };
            assert(btbh_gpu_window_scene_set_radiance_cascades_media(smoke->window, mode == 2u ? &media : NULL, NULL) ==
                BTBH_GPU_OK);
            set_fast(smoke, mode == 3u);
            render(smoke, &options, 0u);
            render(smoke, &options, 1u);
            /* Both phases of the history. */
            fprintf(stderr, "== %s %s\n", (index & 1u) != 0u ? "high" : "low", modes[mode]);
            set_switch("BTBH_DEBUG_RC_BENCH", repeats);
            render(smoke, &options, 2u);
            render(smoke, &options, 2u);
            set_switch("BTBH_DEBUG_RC_BENCH", NULL);
        }
    }
    set_switch("BTBH_DEBUG_RC_ALL_FANS", NULL);
}

int main(int argc, char **argv) {
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    const char *mode = argc > 1 ? argv[1] : "bytes";
    const char *argument = argc > 2 ? argv[2] : NULL;
    const bool bench = strcmp(mode, "bench") == 0;
    const bool old = strcmp(mode, "old") == 0;
    const bool sizes = strcmp(mode, "sizes") == 0;
    if ((bench && argument == NULL) || ((old || sizes) && argc < 4)) {
        fprintf(stderr, "%s needs its arguments\n", mode);
        return 2;
    }
    if (!load_shader_paths(&shader_paths, old || sizes ? argument :
            bench && argc > 3 ? argv[3] : BTBH_GPU_SMOKE_SHADER_DIR)) {
        return SMOKE_SKIP;
    }
    (void)SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    const BTBHGPUDeviceDescriptor device_descriptor = {
        .backend = SMOKE_BACKEND,
        .required_features = BTBH_GPU_REQUIRED_FEATURES,
        .debug_mode = bench ? 0u : 1u,
    };
    BTBHGPUDeviceReport device_report;
    memset(&device_report, 0, sizeof(device_report));
    BTBHGPUDevice *device = btbh_gpu_device_create(&device_descriptor, &device_report);
    if (device == NULL) {
        fprintf(stderr, "skipped: no device (%s)\n", device_report.message);
        return SMOKE_SKIP;
    }
    SmokeWindow smoke;
    memset(&smoke, 0, sizeof(smoke));
    smoke.width = bench ? 1920u : 256u;
    smoke.height = bench ? 1080u : 256u;
    const BTBHGPUWindowDescriptor descriptor = {
        .title = "BTBH RC media smoke", .width = 320, .height = 180, .hidden = 1, .high_pixel_density = 0,
    };
    BTBHGPUWindowReport window_report;
    memset(&window_report, 0, sizeof(window_report));
    smoke.window = btbh_gpu_window_create(&descriptor, &window_report);
    assert(smoke.window != NULL);
    assert(btbh_gpu_window_claim(device, smoke.window, &window_report) == BTBH_GPU_OK);
    smoke.cube = create_cube(smoke.window);
    BTBHGPUTextureReport texture_report;
    smoke.target = btbh_gpu_window_render_target_create(smoke.window, smoke.width, smoke.height,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(smoke.target != NULL);
    if (bench) {
        measure(&smoke, argument, argc > 3);
    } else if (sizes) {
        write_sizes(&smoke, argv[3]);
    } else if (old) {
        check_bytes(&smoke, argv[3], false);
        check_old_shaders(&smoke, argument);
    } else {
        check_bytes(&smoke, argument, true);
        check_media(&smoke);
        check_reconstruction(&smoke);
    }
    btbh_gpu_texture_destroy(smoke.target);
    btbh_gpu_custom_mesh_destroy(smoke.cube);
    btbh_gpu_window_destroy(smoke.window);
    btbh_gpu_device_destroy(device);
    puts("btbh_gpu_rc_media_smoke: passed");
    return 0;
}
