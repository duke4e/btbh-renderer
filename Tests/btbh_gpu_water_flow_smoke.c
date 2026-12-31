/* RFC 0035 (0.43.0): the water flow map (BTBHGPUSceneGeometryBatch.water_flow), rendered into a target and read back
 * (hidden windows, a debug device).
 *
 * - The gallery, each scene without a flow: a water plane (an albedo and a normal map) with a box standing in it, lit
 *   under the sun's shadow, the omni shadow, none and the radiance cascades; the plane see-through, unlit (opaque: the
 *   scene shader; see-through: the fast unlit shader), SURFACE_WATER (under the sun's shadow, none and the omni
 *   shadow), PIXEL_WATER, ICE, under a cover layer and height-faded; the box with a world detail and with a
 *   world-detail table; the plane on a heightfield (height_lift: the lifted twins), with DEPTH_PREPASS (the prepassed
 *   twins) and both.
 *   Each renders twice the same; with BTBH_WATER_FLOW_BASELINE_SHADER_DIR=<dir> (0.42.0's compiled shaders) the same,
 *   to the byte, with those shaders (in another window, whose pipelines are made from them).
 * - The plane draws a flow with the _flow twin of its scene file (RFC 0035's decision 10). Where its file has none
 *   (still ice and a cover bit: the cover files; the height fade's bit: the _fade files) the present refuses the flow,
 *   naming the batch and the bit.
 * - A flow that moves nothing: the plane with a flow whose map's a is 0 everywhere (its velocity, foam and gains not),
 *   and with one whose a is 1 at speed_scale 0, draws byte for byte as without it in every other scene; the see-through
 *   unlit plane, which leaves the fast unlit shader for the lit _flow twin's unlit path, within a few levels (printed).
 * - Nearly still: a flow of r = g = 128 (a 255th of the speed: 128 isn't 127.5) draws within a few levels of the frame
 *   without it, in every scene that takes a flow.
 * - Lean frames (BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS) ignore the flow: every gallery scene but the cascades'
 *   (which a lean frame refuses) draws byte for byte as without one with a moving flow, a nearly still one and two
 *   flows the full frames refuse (the map NULL, period 0), ice, the cover bit and the height fade included; the
 *   see-through unlit plane so stays on the fast unlit shader.
 * - Moving: a uniform flow at half its period (phase 0 alone, half a period old) draws as the plane without the flow
 *   with its uv_offset moved back by the C copy's displacement (btbh_gpu_water_flow.h's shift); frames a quarter period
 *   apart differ, half a period apart they don't (the phases swap); frames just before and after each phase's reset
 *   differ about as much as two frames as far apart elsewhere (the phase that jumps weighs 0 there); and a map that
 *   moves only its left half (world x below 0) moves the left of the picture as the uniform flow does and leaves its
 *   right byte for byte as without a flow; a map that covers only the left half of the plane (its coordinate beyond
 *   0..1 to the right, where the clamped edge would repeat the edge texels' flow) leaves the right byte for byte as
 *   without a flow too (a counts as 0 beyond the map).
 * - Foam: b 255 takes the lit plane toward white (brighter with foam 1 than 0.5, both brighter than none); on the water
 *   surface it whitens the crests.
 * - PIXEL_WATER's mask below a coordinate of 0 (since 0.47.2, found by Tyrian3D): with a mask whose sizes aren't
 *   powers of two (50 x 44), the plane (its coordinate -1.5..1.5) draws as with its coordinate two whole textures on
 *   (0.5..3.5).
 * - PIXEL_WATER's glints, from straight above (since 0.51.2, found by Tyrian3D): what the sun's highlights add to the
 *   picture doesn't repeat. Moved over itself by 5 to 16 units of the water's scale it is less than 0.6 like itself
 *   (0.44; the grid until then: 0.80), without a flow and with a moving one.
 * - Refusals through the present, naming the batch and water_flow: the map NULL, sRGB, a 2D array, another window's;
 *   world_to_uv, speed_scale, period, strength, foam, time not finite, period 0; flags, reserved; a flow beside a
 *   world-detail texture or a table with map_layers; on a refracting batch; with either cover bit (the window without
 *   a cover too) or the height fade's bit; the see-through unlit plane with the soft fade's bit or IN_VOLUMES.
 * - Through btbh_gpu_window_scene_present_views (the window's frame copied out): no flow, a flow that moves nothing
 *   (a 0, speed 0) byte for byte as none, a moving flow drawn, for the sun's plane and the lifted, prepassed one.
 * - The twins, in a copy of the shaders: a prewarm (btbh_gpu_window_scene_prewarm_render_to_target) of a flowing batch
 *   makes its twin's pipeline, so that with the twins then removed from the copy its window still draws the flow, as
 *   the shaders' own window does; another window without them (a renderer's shaders from before 0.43.0, as far as
 *   the flow goes) fails a flowing batch's present naming the twin its frame picks (the sun's shadow, the omni's, none,
 *   the cascades), and draws it without a flow, in a lean frame and through a lean prewarm. The copy is deleted after.
 * - BTBH_SMOKE_BENCH=1 (after the checks; =flow, the bench alone): eight coplanar screen-filling water layers
 *   (LESS_EQUAL: every layer shades every pixel) under the sun's shadow at 1920x1080 and 960x600, lit and
 *   SURFACE_WATER, with and without a moving flow, and (with the baseline shaders) without a flow through those, in
 *   interleaved turns of 20 frames: the difference over eight is the flow's cost per screen of water.
 * - BTBH_WATER_FLOW_DUMP=<dir> writes the pictures.
 *
 * It needs a GPU and the production shaders; with no device it is skipped (77). */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_smoke_message.h"
#include "btbh_gpu_internal.h"
#include "btbh_gpu_water_flow.h"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_timer.h>

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SMOKE_SKIP 77
#define TARGET_SIZE 160u
#define TEXELS (TARGET_SIZE * TARGET_SIZE)
#define FLOATS 24u
#define MAX_BATCHES 8u
#define MAX_INSTANCES 8u
/* The water plane: [-6, 6]^2 at y = 0, 48 quads a side, its texture coordinate x / 4 and z / 4 (0.25 a world unit). */
#define PLANE_HALF 6.0f
#define PLANE_QUADS 48u
#define TEXTURE_PER_WORLD 0.25f
/* Two pictures agree when at most DIFFERING_LIMIT pixels differ by more than PIXEL_TOLERANCE in a channel. */
#define PIXEL_TOLERANCE 6
#define DIFFERING_LIMIT (TEXELS / 200u)
/* The flow maps: 64 x 64 over the plane (u = x / 12 + 1/2, v = z / 12 + 1/2). */
#define FLOW_SIZE 64u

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

typedef struct ShaderSet {
    char paths[11][1100];
} ShaderSet;

static void shader_set_in(ShaderSet *set, const char *directory) {
    for (int index = 0; index < 11; ++index) {
        (void)snprintf(set->paths[index], sizeof(set->paths[index]), "%s/%s%s", directory, shader_names[index],
            SMOKE_SHADER_EXTENSION);
    }
}

typedef struct SmokeWindow {
    BTBHGPUWindow *window;
    ShaderSet shaders;
    BTBHGPUTexture *target;
    BTBHGPUTexture *albedo;             /* sRGB noise */
    BTBHGPUTexture *normal;             /* unit normals, tilted up to about 20 degrees */
    BTBHGPUTexture *shore;              /* PIXEL_WATER's ORM: the mask in blue, 8-texel blocks */
    BTBHGPUTexture *detail_albedo;
    BTBHGPUTexture *detail_normal;
    BTBHGPUTexture *detail_orm;
    BTBHGPUTexture *maps;               /* the table's array: 4 layers */
    BTBHGPUSceneWorldDetail detail;
    BTBHGPUSceneWorldDetailTableEntry entries[2];
    BTBHGPUSceneWorldDetailTable table;
    BTBHGPUCustomMesh *plane;
    BTBHGPUCustomMesh *box;
    BTBHGPUTexture *heights;            /* the lifted plane's heightfield: gentle swells */
    BTBHGPUSceneHeightLift lift;
    BTBHGPUTexture *copied;             /* the window's frame copied out (present_views), the window's size */
} SmokeWindow;

/* ------------------------------------------------------------------------------------------------- helpers */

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

/* Column-major, right-handed, depth 0..1; `projection` NULL: a perspective one of fov_y and aspect. */
static SmokeCamera look_at(const float eye[3], const float centre[3], float fov_y, float aspect,
    const float *projection) {
    SmokeCamera camera;
    memset(&camera, 0, sizeof(camera));
    float forward[3] = { centre[0] - eye[0], centre[1] - eye[1], centre[2] - eye[2] };
    normalize3(forward);
    const float world_up[3] = { 0.0f, 1.0f, 0.0f };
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
    if (projection != NULL) {
        multiply(projection, view, camera.view_projection);
    } else {
        const float near_plane = 0.1f;
        const float far_plane = 80.0f;
        const float h = 1.0f / tanf(0.5f * fov_y);
        const float r = far_plane / (near_plane - far_plane);
        const float perspective[16] = {
            h / aspect, 0.0f, 0.0f, 0.0f,
            0.0f, h, 0.0f, 0.0f,
            0.0f, 0.0f, r, -1.0f,
            0.0f, 0.0f, r * near_plane, 0.0f,
        };
        multiply(perspective, view, camera.view_projection);
    }
    memcpy(camera.right, side, sizeof(side));
    memcpy(camera.up, up, sizeof(up));
    memcpy(camera.position, eye, sizeof(camera.position));
    return camera;
}

static uint32_t smoke_random(uint32_t *state) {
    *state = *state * 1664525u + 1013904223u;
    return *state >> 8u;
}

static BTBHGPUTexture *texture_from(BTBHGPUWindow *window, const uint8_t *pixels, uint32_t size,
    BTBHGPUTextureFilter filter, BTBHGPUTextureWrap wrap, BTBHGPUTextureColorSpace color_space) {
    BTBHGPUTextureReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUTexture *texture = btbh_gpu_window_texture_create_rgba8_ex(window, pixels, size, size,
        filter == BTBH_GPU_TEXTURE_FILTER_TRILINEAR ? 1u : 0u, filter, wrap, color_space, &report);
    if (texture == NULL) {
        fprintf(stderr, "texture: %s\n", report.message);
    }
    assert(texture != NULL);
    return texture;
}

/* 64 x 64 noise, each channel low..low + span - 1, alpha 255. */
static BTBHGPUTexture *noise_texture(BTBHGPUWindow *window, uint32_t seed, uint8_t low, uint8_t span,
    BTBHGPUTextureColorSpace color_space) {
    uint8_t pixels[64u * 64u * 4u];
    uint32_t state = seed;
    for (size_t i = 0u; i < sizeof(pixels); ++i) {
        pixels[i] = (i % 4u) == 3u ? 255u : (uint8_t)(low + smoke_random(&state) % span);
    }
    return texture_from(window, pixels, 64u, BTBH_GPU_TEXTURE_FILTER_TRILINEAR, BTBH_GPU_TEXTURE_WRAP_REPEAT,
        color_space);
}

/* A normal map of unit normals: x and y up to about 0.35, z rebuilt. */
static BTBHGPUTexture *normal_texture(BTBHGPUWindow *window, uint32_t seed) {
    uint8_t pixels[64u * 64u * 4u];
    uint32_t state = seed;
    for (size_t texel = 0u; texel < 64u * 64u; ++texel) {
        const float x = ((float)(smoke_random(&state) % 1000u) / 999.0f - 0.5f) * 0.7f;
        const float y = ((float)(smoke_random(&state) % 1000u) / 999.0f - 0.5f) * 0.7f;
        const float z = sqrtf(1.0f - x * x - y * y);
        pixels[texel * 4u + 0u] = (uint8_t)lroundf((x * 0.5f + 0.5f) * 255.0f);
        pixels[texel * 4u + 1u] = (uint8_t)lroundf((y * 0.5f + 0.5f) * 255.0f);
        pixels[texel * 4u + 2u] = (uint8_t)lroundf((z * 0.5f + 0.5f) * 255.0f);
        pixels[texel * 4u + 3u] = 255u;
    }
    return texture_from(window, pixels, 64u, BTBH_GPU_TEXTURE_FILTER_TRILINEAR, BTBH_GPU_TEXTURE_WRAP_REPEAT,
        BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR);
}

/* PIXEL_WATER's ORM: occlusion 1, roughness 0.55, the water mask in blue in 8-texel blocks (a checker of shores). */
static BTBHGPUTexture *shore_texture(BTBHGPUWindow *window) {
    uint8_t pixels[64u * 64u * 4u];
    for (uint32_t y = 0u; y < 64u; ++y) {
        for (uint32_t x = 0u; x < 64u; ++x) {
            uint8_t *texel = &pixels[(y * 64u + x) * 4u];
            texel[0] = 255u;
            texel[1] = 140u;
            texel[2] = ((x / 8u + y / 8u) % 3u) != 0u ? 255u : 0u;
            texel[3] = 255u;
        }
    }
    return texture_from(window, pixels, 64u, BTBH_GPU_TEXTURE_FILTER_TRILINEAR, BTBH_GPU_TEXTURE_WRAP_REPEAT,
        BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR);
}

/* A flow map (linear RGBA8, FLOW_SIZE square): `left` in the columns below `split`, `right` from it on. */
static BTBHGPUTexture *flow_texture(BTBHGPUWindow *window, const uint8_t left[4], const uint8_t right[4],
    uint32_t split, BTBHGPUTextureColorSpace color_space) {
    uint8_t pixels[FLOW_SIZE * FLOW_SIZE * 4u];
    for (uint32_t y = 0u; y < FLOW_SIZE; ++y) {
        for (uint32_t x = 0u; x < FLOW_SIZE; ++x) {
            memcpy(&pixels[(y * FLOW_SIZE + x) * 4u], x < split ? left : right, 4u);
        }
    }
    return texture_from(window, pixels, FLOW_SIZE, BTBH_GPU_TEXTURE_FILTER_LINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP,
        color_space);
}

static BTBHGPUTexture *uniform_flow(BTBHGPUWindow *window, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    const uint8_t texel[4] = { r, g, b, a };
    return flow_texture(window, texel, texel, FLOW_SIZE, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR);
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

typedef struct Difference {
    uint32_t differing;      /* pixels with a channel off by more than PIXEL_TOLERANCE */
    uint32_t any;            /* pixels that differ at all */
    int largest;
} Difference;

/* Over the columns first..last - 1 of every row. */
static Difference compare_columns(const uint8_t *a, const uint8_t *b, uint32_t first, uint32_t last) {
    Difference difference;
    memset(&difference, 0, sizeof(difference));
    for (uint32_t row = 0u; row < TARGET_SIZE; ++row) {
        for (uint32_t column = first; column < last; ++column) {
            const uint32_t index = row * TARGET_SIZE + column;
            int worst = 0;
            for (uint32_t channel = 0u; channel < 3u; ++channel) {
                const int delta = abs((int)a[index * 4u + channel] - (int)b[index * 4u + channel]);
                worst = delta > worst ? delta : worst;
            }
            difference.any += worst > 0 ? 1u : 0u;
            difference.differing += worst > PIXEL_TOLERANCE ? 1u : 0u;
            difference.largest = worst > difference.largest ? worst : difference.largest;
        }
    }
    return difference;
}

static Difference compare_pictures(const uint8_t *a, const uint8_t *b) {
    return compare_columns(a, b, 0u, TARGET_SIZE);
}

/* The mean difference of two pictures' channels, 0..255. */
static double mean_difference(const uint8_t *a, const uint8_t *b) {
    double sum = 0.0;
    for (uint32_t index = 0u; index < TEXELS; ++index) {
        for (uint32_t channel = 0u; channel < 3u; ++channel) {
            sum += fabs((double)a[index * 4u + channel] - (double)b[index * 4u + channel]);
        }
    }
    return sum / (3.0 * TEXELS);
}

/* The mean of the picture's channels, 0..255. */
static double mean_level(const uint8_t *pixels) {
    double sum = 0.0;
    for (uint32_t index = 0u; index < TEXELS; ++index) {
        sum += (double)pixels[index * 4u] + (double)pixels[index * 4u + 1u] + (double)pixels[index * 4u + 2u];
    }
    return sum / (3.0 * TEXELS);
}

static void dump(const char *name, const char *mode, const uint8_t *pixels) {
    const char *directory = SDL_getenv("BTBH_WATER_FLOW_DUMP");
    if (directory == NULL || directory[0] == '\0') {
        return;
    }
    char path[1200];
    (void)snprintf(path, sizeof(path), "%s/flow-%s-%s.png", directory, name, mode);
    assert(btbh_gpu_write_png_rgba8(path, TARGET_SIZE, TARGET_SIZE, pixels) == BTBH_GPU_OK);
}

/* ------------------------------------------------------------------------------------------------ meshes */

typedef struct MeshData {
    float *vertices;
    uint32_t *indices;
    uint32_t vertex_count;
    uint32_t index_count;
} MeshData;

static void mesh_data_free(MeshData *data) {
    free(data->vertices);
    free(data->indices);
    memset(data, 0, sizeof(*data));
}

/* The water plane at y = 0: facing up, tangent +x, its texture coordinate TEXTURE_PER_WORLD a world unit along x and
   z; joints.x 1 (the table's second entry). */
static MeshData plane_data(void) {
    const uint32_t quads = PLANE_QUADS;
    MeshData data;
    data.vertex_count = (quads + 1u) * (quads + 1u);
    data.index_count = quads * quads * 6u;
    data.vertices = calloc((size_t)data.vertex_count * FLOATS, sizeof(float));
    data.indices = calloc(data.index_count, sizeof(uint32_t));
    assert(data.vertices != NULL && data.indices != NULL);
    for (uint32_t l = 0u; l <= quads; ++l) {
        for (uint32_t k = 0u; k <= quads; ++k) {
            float *vertex = &data.vertices[((size_t)l * (quads + 1u) + k) * FLOATS];
            vertex[0] = -PLANE_HALF + 2.0f * PLANE_HALF * (float)k / (float)quads;
            vertex[2] = -PLANE_HALF + 2.0f * PLANE_HALF * (float)l / (float)quads;
            vertex[4] = 1.0f;
            vertex[6] = vertex[0] * TEXTURE_PER_WORLD;
            vertex[7] = vertex[2] * TEXTURE_PER_WORLD;
            vertex[8] = 1.0f;
            vertex[11] = 1.0f;
            vertex[12] = 1.0f;
            vertex[13] = 1.0f;
            vertex[14] = 1.0f;
            vertex[15] = 1.0f;
            vertex[16] = 1.0f;
            vertex[20] = 1.0f;
        }
    }
    uint32_t cursor = 0u;
    for (uint32_t l = 0u; l < quads; ++l) {
        for (uint32_t k = 0u; k < quads; ++k) {
            const uint32_t a = l * (quads + 1u) + k;
            const uint32_t b = a + 1u;
            const uint32_t c = a + quads + 1u;
            const uint32_t d = c + 1u;
            /* Clockwise seen from above (the pipelines' front face). */
            const uint32_t wound[6] = { a, b, d, a, d, c };
            memcpy(&data.indices[cursor], wound, sizeof(wound));
            cursor += 6u;
        }
    }
    return data;
}

/* An axis-aligned box (centre, half sizes): 24 vertices and 36 indices, its outsides front faces; joints.x 1. */
static MeshData box_data(const float centre[3], const float half[3]) {
    static const float faces[6][3] = {
        { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 },
    };
    MeshData data;
    data.vertex_count = 24u;
    data.index_count = 36u;
    data.vertices = calloc((size_t)24u * FLOATS, sizeof(float));
    data.indices = calloc(36u, sizeof(uint32_t));
    assert(data.vertices != NULL && data.indices != NULL);
    for (uint32_t face = 0u; face < 6u; ++face) {
        const float *n = faces[face];
        const float u[3] = { n[1], n[2], n[0] };
        float v[3];
        cross3(n, u, v);
        for (uint32_t corner = 0u; corner < 4u; ++corner) {
            const float su = (corner == 1u || corner == 2u) ? 1.0f : -1.0f;
            const float sv = corner >= 2u ? 1.0f : -1.0f;
            float *vertex = &data.vertices[((size_t)face * 4u + corner) * FLOATS];
            for (int axis = 0; axis < 3; ++axis) {
                vertex[axis] = centre[axis] + half[axis] * (n[axis] + su * u[axis] + sv * v[axis]);
                vertex[3 + axis] = n[axis];
                vertex[8 + axis] = u[axis];
            }
            vertex[6] = 0.5f * su + 0.5f;
            vertex[7] = 0.5f * sv + 0.5f;
            vertex[11] = 1.0f;
            vertex[12] = 1.0f;
            vertex[13] = 0.9f;
            vertex[14] = 0.8f;
            vertex[15] = 1.0f;
            vertex[16] = 1.0f;
            vertex[20] = 1.0f;
        }
        const uint32_t base = face * 4u;
        const uint32_t wound[6] = { base, base + 2u, base + 1u, base, base + 3u, base + 2u };
        memcpy(&data.indices[face * 6u], wound, sizeof(wound));
    }
    return data;
}

static BTBHGPUCustomMesh *create_mesh(BTBHGPUWindow *window, const MeshData *data) {
    BTBHGPUCustomMeshReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUCustomMesh *mesh = btbh_gpu_window_custom_mesh_create(window, data->vertices,
        data->vertex_count * FLOATS * (uint32_t)sizeof(float), data->vertex_count, data->indices, data->index_count,
        &report);
    if (mesh == NULL) {
        fprintf(stderr, "mesh: %s\n", report.message);
    }
    assert(mesh != NULL);
    return mesh;
}

/* The instance's column-major matrix: a uniform scale and a translation; its colour; custom (0.25, 0.5, 0.6, 3). */
static void instance_at(float out[FLOATS], float x, float y, float z, float scale, const float colour[4]) {
    memset(out, 0, FLOATS * sizeof(float));
    out[0] = scale;
    out[5] = scale;
    out[10] = scale;
    out[12] = x;
    out[13] = y;
    out[14] = z;
    out[15] = 1.0f;
    memcpy(&out[16], colour, 4u * sizeof(float));
    out[20] = 0.25f;
    out[21] = 0.5f;
    out[22] = 0.6f;
    out[23] = 3.0f;
}

/* ------------------------------------------------------------------------------------------------ scenes */

typedef enum Shadows { SHADOWS_NONE = 0, SHADOWS_SUN = 1, SHADOWS_OMNI = 2 } Shadows;

typedef enum Surface {
    SURFACE_LIT = 0,
    SURFACE_SEE_THROUGH,         /* lit, alpha 0.65, over a floor */
    SURFACE_UNLIT,               /* opaque: the scene shader's unlit path */
    SURFACE_UNLIT_SEE_THROUGH,   /* without a flow the fast unlit shader; with one the scene shader */
    SURFACE_WATER,
    SURFACE_PIXEL_WATER,
    SURFACE_ICE,
} Surface;

typedef struct Options {
    const char *name;
    Shadows shadows;
    Surface surface;
    bool cascades;       /* the radiance cascades, the box glowing */
    bool detail;         /* the box with a world detail */
    bool table;          /* the box with a world-detail table */
    bool cover;          /* the plane under a cover layer */
    bool fade;           /* the plane height-faded */
    bool lifted;         /* the plane on a heightfield (height_lift: the lifted vertex shader) */
    bool prepass;        /* the plane with DEPTH_PREPASS (the prepassed pipelines) */
} Options;

static const Options gallery[] = {
    { .name = "sun", .shadows = SHADOWS_SUN },
    { .name = "omni", .shadows = SHADOWS_OMNI },
    { .name = "unshadowed", .shadows = SHADOWS_NONE },
    { .name = "cascades", .shadows = SHADOWS_SUN, .cascades = true },
    { .name = "see-through", .shadows = SHADOWS_SUN, .surface = SURFACE_SEE_THROUGH },
    { .name = "unlit", .shadows = SHADOWS_SUN, .surface = SURFACE_UNLIT },
    { .name = "unlit-see-through", .shadows = SHADOWS_SUN, .surface = SURFACE_UNLIT_SEE_THROUGH },
    { .name = "water", .shadows = SHADOWS_SUN, .surface = SURFACE_WATER },
    { .name = "water-unshadowed", .shadows = SHADOWS_NONE, .surface = SURFACE_WATER },
    { .name = "water-omni", .shadows = SHADOWS_OMNI, .surface = SURFACE_WATER },
    { .name = "pixel-water", .shadows = SHADOWS_SUN, .surface = SURFACE_PIXEL_WATER },
    { .name = "ice", .shadows = SHADOWS_SUN, .surface = SURFACE_ICE },
    { .name = "cover", .shadows = SHADOWS_SUN, .cover = true },
    { .name = "fade", .shadows = SHADOWS_SUN, .fade = true },
    { .name = "detail", .shadows = SHADOWS_SUN, .detail = true },
    { .name = "table", .shadows = SHADOWS_OMNI, .table = true },
    { .name = "lifted", .shadows = SHADOWS_SUN, .lifted = true },
    { .name = "prepassed", .shadows = SHADOWS_SUN, .prepass = true },
    { .name = "lifted-prepassed", .shadows = SHADOWS_OMNI, .lifted = true, .prepass = true },
};
#define GALLERY_COUNT (sizeof(gallery) / sizeof(gallery[0]))

typedef struct Scene {
    const char *name;
    SmokeCamera camera;
    BTBHGPUSceneLighting lighting;
    BTBHGPUScenePost post;
    bool cover;
    float instances[MAX_INSTANCES][FLOATS];
    uint32_t instance_count;
    BTBHGPUSceneGeometryBatch batches[MAX_BATCHES];
    uint32_t batch_count;
    uint32_t plane_batch;
} Scene;

static BTBHGPUSceneGeometryBatch base_batch(void) {
    BTBHGPUSceneGeometryBatch batch;
    memset(&batch, 0, sizeof(batch));
    batch.kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
    batch.material_slot = -1;
    batch.instance_count = 1u;
    batch.albedo_red = 255u;
    batch.albedo_green = 255u;
    batch.albedo_blue = 255u;
    batch.albedo_alpha = 255u;
    batch.uv_scale_x = 1.0f;
    batch.uv_scale_y = 1.0f;
    batch.normal_scale = 1.0f;
    batch.roughness = 0.5f;
    batch.occlusion = 1.0f;
    batch.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS;
    batch.cull_mode = BTBH_GPU_SCENE_CULL_BACK;
    batch.stencil_pass = BTBH_GPU_SCENE_STENCIL_REPLACE;
    return batch;
}

static uint32_t add_instance(Scene *scene, float x, float y, float z, float scale, const float colour[4]) {
    assert(scene->instance_count < MAX_INSTANCES);
    const uint32_t index = scene->instance_count++;
    instance_at(scene->instances[index], x, y, z, scale, colour);
    return index;
}

static uint32_t add_batch(Scene *scene, BTBHGPUSceneGeometryBatch batch) {
    assert(scene->batch_count < MAX_BATCHES);
    scene->batches[scene->batch_count] = batch;
    return scene->batch_count++;
}

static BTBHGPUSceneLighting scene_lighting(Shadows shadows) {
    BTBHGPUSceneLighting lighting;
    memset(&lighting, 0, sizeof(lighting));
    lighting.ambient_red = 0.8f;
    lighting.ambient_green = 0.85f;
    lighting.ambient_blue = 1.0f;
    lighting.ambient_energy = 0.35f;
    const float sun[3] = { 4.0f, 9.0f, 3.0f };
    lighting.directional_x = -sun[0];
    lighting.directional_y = -sun[1];
    lighting.directional_z = -sun[2];
    lighting.directional_energy = 1.8f;
    lighting.directional_red = 1.0f;
    lighting.directional_green = 0.95f;
    lighting.directional_blue = 0.9f;
    lighting.spot_range = 8.0f;
    lighting.spot_falloff = 1.0f;
    lighting.spot_inner_cutoff = 1.0f;
    lighting.spot_outer_cutoff = 0.0f;
    if (shadows != SHADOWS_NONE) {
        const float centre[3] = { 0.0f, 0.0f, 0.0f };
        const float rcp = 1.0f / 7.0f;
        const float range = 1.0f / (1.0f - 30.0f);
        const float orthographic[16] = {
            rcp, 0.0f, 0.0f, 0.0f,
            0.0f, rcp, 0.0f, 0.0f,
            0.0f, 0.0f, range, 0.0f,
            0.0f, 0.0f, range, 1.0f,
        };
        const SmokeCamera light = look_at(sun, centre, 1.0f, 1.0f, orthographic);
        memcpy(lighting.directional_shadow_view_projection, light.view_projection,
            sizeof(lighting.directional_shadow_view_projection));
        lighting.directional_shadow_enabled = 1u;
        lighting.directional_shadow_softness = 1.0f;
        lighting.directional_shadow_filter = BTBH_GPU_SCENE_SHADOW_FILTER_SOFT;
    }
    if (shadows == SHADOWS_OMNI) {
        const float eye[3] = { -0.6f, 2.6f, 0.4f };
        lighting.spot_position_x = eye[0];
        lighting.spot_position_y = eye[1];
        lighting.spot_position_z = eye[2];
        lighting.spot_range = 7.0f;
        lighting.spot_direction_y = -1.0f;
        lighting.spot_energy = 2.0f;
        lighting.spot_red = 1.0f;
        lighting.spot_green = 0.7f;
        lighting.spot_blue = 0.4f;
        lighting.spot_inner_cutoff = 0.2f;
        lighting.spot_outer_cutoff = -1.0f;
        lighting.spot_shadow_enabled = 1u;
        lighting.spot_shadow_is_omni = 1u;
        lighting.spot_shadow_near = 0.1f;
        lighting.spot_shadow_softness = 1.0f;
        static const float faces[6][3] = {
            { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 },
        };
        for (uint32_t face = 0u; face < 6u; ++face) {
            float target[3] = { eye[0] + faces[face][0], eye[1] + faces[face][1], eye[2] + faces[face][2] };
            if (face == 2u || face == 3u) {
                target[0] += 0.001f;
                target[2] += 0.001f;
            }
            const SmokeCamera view = look_at(eye, target, 1.5707964f, 1.0f, NULL);
            memcpy(lighting.omni_shadow_view_projection[face], view.view_projection, sizeof(view.view_projection));
        }
    }
    return lighting;
}

static BTBHGPUScenePost scene_post(void) {
    BTBHGPUScenePost post;
    memset(&post, 0, sizeof(post));
    post.tonemap_white = 1.0f;
    post.exposure = 1.0f;
    post.contrast = 1.0f;
    post.saturation = 1.0f;
    post.blur_curve = 1.0f;
    post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_REINHARD;
    post.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
    return post;
}

/* The scene's plane (batch plane_batch) takes `flow` (NULL: none) and the uv offsets given. The camera's eye and centre
   have x 0: the picture's middle column is world x 0 at every depth. */
static void build_scene(const SmokeWindow *smoke, const Options *options, const BTBHGPUSceneWaterFlow *flow,
    float uv_offset_x, float uv_offset_y, Scene *scene) {
    memset(scene, 0, sizeof(*scene));
    scene->name = options->name;
    const float eye[3] = { 0.0f, 4.6f, 4.4f };
    const float centre[3] = { 0.0f, 0.0f, -0.6f };
    scene->camera = look_at(eye, centre, 0.95f, 1.0f, NULL);
    scene->lighting = scene_lighting(options->shadows);
    scene->post = scene_post();
    scene->cover = options->cover;
    if (options->cascades) {
        BTBHGPUScenePost *post = &scene->post;
        post->radiance_cascades.tier = BTBH_GPU_SCENE_RC_LOW;
        post->radiance_cascades.auto_frame_budget_milliseconds = 16.0f;
        post->radiance_cascades.indirect_intensity = 1.0f;
        post->radiance_cascades.hero_omni_emitter_index = -1;
        post->radiance_cascades.invalidate = 1u;
    }
    static const float white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    static const float water_tint[4] = { 0.55f, 0.75f, 0.9f, 1.0f };

    if (options->surface == SURFACE_SEE_THROUGH || options->surface == SURFACE_UNLIT_SEE_THROUGH) {
        /* A floor under the see-through plane. */
        BTBHGPUSceneGeometryBatch floor = base_batch();
        floor.custom_mesh = smoke->plane;
        floor.albedo_red = 70u;
        floor.albedo_green = 90u;
        floor.albedo_blue = 60u;
        floor.first_instance = add_instance(scene, 0.0f, -0.8f, 0.0f, 1.0f, white);
        (void)add_batch(scene, floor);
    }

    BTBHGPUSceneGeometryBatch plane = base_batch();
    plane.custom_mesh = smoke->plane;
    plane.albedo_texture = smoke->albedo;
    plane.normal_texture = smoke->normal;
    plane.uv_offset_x = uv_offset_x;
    plane.uv_offset_y = uv_offset_y;
    plane.roughness = 0.35f;
    plane.flags = BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW;
    plane.water_flow = flow;
    switch (options->surface) {
        case SURFACE_SEE_THROUGH:
            plane.transparency_enabled = 1u;
            plane.albedo_alpha = 165u;
            plane.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL;
            break;
        case SURFACE_UNLIT:
            plane.unlit_enabled = 1u;
            break;
        case SURFACE_UNLIT_SEE_THROUGH:
            plane.unlit_enabled = 1u;
            plane.transparency_enabled = 1u;
            plane.albedo_alpha = 175u;
            plane.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL;
            break;
        case SURFACE_WATER:
            plane.surface_variant = BTBH_GPU_SCENE_SURFACE_WATER;
            plane.surface_time = 1.3f;
            break;
        case SURFACE_PIXEL_WATER:
            plane.surface_variant = BTBH_GPU_SCENE_SURFACE_PIXEL_WATER;
            plane.surface_time = 2.1f;
            plane.orm_texture = smoke->shore;
            plane.surface_parameters0[0] = 1.0f;
            plane.surface_parameters0[1] = 1.0f;
            plane.surface_parameters0[2] = 220.0f;
            plane.surface_parameters1[0] = 0.02f;
            plane.surface_parameters1[1] = 0.08f;
            plane.surface_parameters1[2] = 0.12f;
            plane.surface_parameters1[3] = 0.35f;
            break;
        case SURFACE_ICE:
            plane.surface_variant = BTBH_GPU_SCENE_SURFACE_ICE;
            break;
        case SURFACE_LIT:
        default:
            break;
    }
    if (options->cover) {
        plane.flags2 |= (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0;
    }
    if (options->fade) {
        plane.flags2 |= (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE;
        plane.surface_parameters1[2] = 1.0f;
        plane.surface_parameters1[3] = 0.3f;
    }
    if (options->lifted) {
        plane.height_lift = &smoke->lift;
    }
    if (options->prepass) {
        plane.flags2 |= (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS;
    }
    plane.first_instance = add_instance(scene, 0.0f, 0.0f, 0.0f, 1.0f,
        options->surface == SURFACE_WATER || options->surface == SURFACE_PIXEL_WATER ? water_tint : white);
    if (options->fade) {
        /* H -0.5 (custom y) under the plane, F 0.6 (custom z): a fifth of its pixels cut. */
        scene->instances[plane.first_instance][21] = -0.5f;
    }
    scene->plane_batch = add_batch(scene, plane);

    /* A box standing in the water, casting the sun's (and the omni) shadow on it; glowing under the cascades. */
    BTBHGPUSceneGeometryBatch block = base_batch();
    block.custom_mesh = smoke->box;
    block.albedo_red = 200u;
    block.albedo_green = 150u;
    block.albedo_blue = 120u;
    block.spot_shadow_visible = 1u;
    if (options->cascades) {
        block.emission_red = 255u;
        block.emission_green = 160u;
        block.emission_blue = 80u;
        block.emission_energy = 2.5f;
    }
    if (options->detail) {
        block.world_detail = &smoke->detail;
    }
    if (options->table) {
        block.world_detail_table = &smoke->table;
    }
    block.first_instance = add_instance(scene, 0.0f, 0.0f, 0.0f, 1.0f, white);
    (void)add_batch(scene, block);
}

static BTBHGPUResult render_with(const SmokeWindow *smoke, const Scene *scene, BTBHGPUSceneReport *report) {
    memset(report, 0, sizeof(*report));
    BTBHGPUSceneCover cover;
    memset(&cover, 0, sizeof(cover));
    if (scene->cover) {
        cover.layers[0].color[0] = 0.92f;
        cover.layers[0].color[1] = 0.93f;
        cover.layers[0].color[2] = 0.96f;
        /* Patches on the level plane, by the vertex normal alone (normal_influence 0: the patches' noisy edge is a
           threshold on the slope, which the nearly still flow's tilt of a thousandth flips here and there). */
        cover.layers[0].amount = 0.1f;
        cover.layers[0].edge_noise_degrees = 8.0f;
        cover.layers[0].bump = 0.5f;
        cover.layers[0].pattern = BTBH_GPU_SCENE_COVER_SNOW;
    }
    BTBHGPUSceneReport cover_report;
    assert(btbh_gpu_window_scene_set_cover(smoke->window, scene->cover ? &cover : NULL, &cover_report) ==
        BTBH_GPU_OK);
    const ShaderSet *set = &smoke->shaders;
    return btbh_gpu_window_scene_render_to_target(
        smoke->window, smoke->target,
        set->paths[0], set->paths[1], set->paths[2], set->paths[3],
        set->paths[4], set->paths[5], set->paths[6], set->paths[7],
        set->paths[8], set->paths[9], set->paths[10],
        SMOKE_SHADER_FORMAT, TARGET_SIZE, TARGET_SIZE,
        scene->camera.view_projection, scene->camera.right, scene->camera.up, scene->camera.position,
        &scene->lighting, &scene->post,
        &scene->instances[0][0], scene->instance_count, scene->instance_count,
        scene->batches, NULL, NULL, scene->batch_count,
        24u, 26u, 34u, 255u, report);
}

static uint8_t *render(const SmokeWindow *smoke, const Scene *scene) {
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = render_with(smoke, scene, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "%s: %s\n", scene->name, report.message);
    }
    assert(result == BTBH_GPU_OK);
    return read_texture(smoke->window, smoke->target);
}

/* A flow over the plane (u = x / 12 + 1/2, v = z / 12 + 1/2) with `map`. */
static BTBHGPUSceneWaterFlow plane_flow(BTBHGPUTexture *map, float speed_scale, float period, float time) {
    BTBHGPUSceneWaterFlow flow;
    memset(&flow, 0, sizeof(flow));
    flow.flow = map;
    flow.world_to_uv[0] = 1.0f / (2.0f * PLANE_HALF);
    flow.world_to_uv[1] = 1.0f / (2.0f * PLANE_HALF);
    flow.world_to_uv[2] = 0.5f;
    flow.world_to_uv[3] = 0.5f;
    flow.texture_per_world[0] = TEXTURE_PER_WORLD;
    flow.texture_per_world[1] = TEXTURE_PER_WORLD;
    flow.speed_scale = speed_scale;
    flow.period = period;
    flow.strength = 1.0f;
    flow.time = time;
    return flow;
}

/* ----------------------------------------------------------------------------------------------- the checks */

static void expect_refused(SmokeWindow *smoke, Scene *scene, const char *what, const char *needle);

/* Why a scene's plane can't take a flow (its file has no _flow twin, RFC 0035's decision 10: still ice and a cover bit
   draw with the cover files, the height fade's bit with the _fade files): what the refusal names, or NULL. */
static const char *twinless(const Options *options) {
    if (options->surface == SURFACE_ICE) {
        return "still ice (surface_variant ICE) draws with the cover files";
    }
    if (options->cover) {
        return "a cover bit (flags2 COVER_0 or COVER_1)";
    }
    if (options->fade) {
        return "the height fade's bit (flags2 HEIGHT_FADE)";
    }
    return NULL;
}

/* The gallery without a flow (twice the same, and the same with the baseline shaders); with a flow that moves nothing
   (byte for byte); with a nearly still one (within a few levels); the scenes without a twin refuse a flow. */
static void check_gallery(SmokeWindow *smoke, SmokeWindow *baseline) {
    static Scene scene;
    BTBHGPUTexture *idle = uniform_flow(smoke->window, 255u, 30u, 255u, 0u);
    BTBHGPUTexture *full = uniform_flow(smoke->window, 255u, 0u, 0u, 255u);
    BTBHGPUTexture *still = uniform_flow(smoke->window, 128u, 128u, 0u, 255u);
    uint32_t baseline_checked = 0u;
    uint32_t worst_still = 0u;
    uint32_t refused = 0u;
    for (uint32_t index = 0u; index < GALLERY_COUNT; ++index) {
        const Options *options = &gallery[index];
        build_scene(smoke, options, NULL, 0.0f, 0.0f, &scene);
        uint8_t *none = render(smoke, &scene);
        uint8_t *again = render(smoke, &scene);
        assert(memcmp(none, again, (size_t)TEXELS * 4u) == 0);
        free(again);
        dump(options->name, "none", none);
        if (baseline != NULL) {
            /* The same scene from the baseline window's own meshes and textures (made alike). */
            static Scene old_scene;
            build_scene(baseline, options, NULL, 0.0f, 0.0f, &old_scene);
            uint8_t *old = render(baseline, &old_scene);
            const Difference against_old = compare_pictures(none, old);
            if (against_old.any != 0u) {
                fprintf(stderr, "%s: %u px differ from the baseline shaders' (largest %d)\n", options->name,
                    against_old.any, against_old.largest);
                dump(options->name, "baseline", old);
            }
            assert(against_old.any == 0u);
            free(old);
            baseline_checked += 1u;
        }
        const char *refusal = twinless(options);
        if (refusal != NULL) {
            BTBHGPUSceneWaterFlow flow = plane_flow(still, 0.5f, 2.0f, 0.7f);
            build_scene(smoke, options, &flow, 0.0f, 0.0f, &scene);
            expect_refused(smoke, &scene, options->name, refusal);
            printf("%-18s twice the same%s; a flow refused (no _flow twin)\n", options->name,
                baseline != NULL ? ", as the baseline shaders" : "");
            refused += 1u;
            free(none);
            continue;
        }
        /* A flow that moves nothing: a 0 (the velocity, foam and gains don't matter), and a 1 with speed_scale 0 (the
           velocity full, no foam). Byte for byte as none; the see-through unlit plane, drawn with the lit _flow twin's
           unlit path where it had the fast unlit shader, within a few levels (printed). */
        const bool fast_unlit = options->surface == SURFACE_UNLIT_SEE_THROUGH;
        BTBHGPUSceneWaterFlow flows[2];
        flows[0] = plane_flow(idle, 1.5f, 2.0f, 0.7f);
        flows[0].foam = 1.0f;
        flows[0].strength = 0.6f;
        flows[1] = plane_flow(full, 0.0f, 2.0f, 0.7f);
        flows[1].foam = 1.0f;
        Difference unmoved[2];
        for (uint32_t which = 0u; which < 2u; ++which) {
            build_scene(smoke, options, &flows[which], 0.0f, 0.0f, &scene);
            uint8_t *picture = render(smoke, &scene);
            unmoved[which] = compare_pictures(none, picture);
            if (unmoved[which].any != 0u) {
                fprintf(stderr, "%s, %s: %u px differ from no flow (largest %d)\n", options->name,
                    which == 0u ? "a 0" : "speed 0", unmoved[which].any, unmoved[which].largest);
                dump(options->name, which == 0u ? "zero" : "speed0", picture);
            }
            if (fast_unlit) {
                assert(unmoved[which].differing <= DIFFERING_LIMIT);
            } else {
                assert(unmoved[which].any == 0u);
            }
            free(picture);
        }
        /* Nearly still: 128 moves a 255th of the speed (here 0.5 a second; 2 thousandths of a world unit and a
           thousandth of a repeat at most). */
        BTBHGPUSceneWaterFlow flow = plane_flow(still, 0.5f, 2.0f, 0.7f);
        build_scene(smoke, options, &flow, 0.0f, 0.0f, &scene);
        uint8_t *calm = render(smoke, &scene);
        const Difference against_calm = compare_pictures(none, calm);
        char unmoved_text[96];
        if (fast_unlit) {
            (void)snprintf(unmoved_text, sizeof(unmoved_text),
                "against the fast unlit shader %u and %u px (largest %d)",
                unmoved[0].any, unmoved[1].any, unmoved[0].largest > unmoved[1].largest ? unmoved[0].largest :
                unmoved[1].largest);
        } else {
            (void)snprintf(unmoved_text, sizeof(unmoved_text), "byte for byte");
        }
        printf("%-18s twice the same%s; a 0 and speed 0 %s; nearly still: %5u px differ (%4u by more than %d, largest "
            "%3d)\n", options->name, baseline != NULL ? ", as the baseline shaders" : "", unmoved_text,
            against_calm.any, against_calm.differing, PIXEL_TOLERANCE, against_calm.largest);
        dump(options->name, "still", calm);
        assert(against_calm.differing <= DIFFERING_LIMIT);
        worst_still = against_calm.differing > worst_still ? against_calm.differing : worst_still;
        free(calm);
        free(none);
    }
    btbh_gpu_texture_destroy(idle);
    btbh_gpu_texture_destroy(full);
    btbh_gpu_texture_destroy(still);
    printf("gallery: %u scenes twice the same%s; %u refuse a flow (no _flow twin); in the others a flow that moves "
        "nothing (a 0, or speed 0) draws byte for byte as none (the see-through unlit one within a few levels), a "
        "nearly still flow within %d levels (at most %u px past it)\n", (unsigned)GALLERY_COUNT,
        baseline_checked > 0u ? ", as the baseline shaders" : "", refused, PIXEL_TOLERANCE, worst_still);
    assert(refused == 3u);
}

/* Lean frames ignore the flow (RFC 0035): every gallery scene but the cascades' (a lean frame refuses them) draws byte
   for byte as without a flow with a moving one, a nearly still one, and two the full frames refuse (the map NULL,
   period 0); the scenes without a twin (ice, the cover bit, the height fade) take a flow there too, and the
   see-through unlit plane stays on the fast unlit shader (the frame without a flow's). */
static void check_lean(SmokeWindow *smoke) {
    static Scene scene;
    BTBHGPUTexture *moving = uniform_flow(smoke->window, 230u, 70u, 255u, 255u);
    BTBHGPUTexture *still = uniform_flow(smoke->window, 128u, 128u, 0u, 255u);
    uint32_t scenes = 0u;
    uint32_t frames = 0u;
    for (uint32_t index = 0u; index < GALLERY_COUNT; ++index) {
        const Options *options = &gallery[index];
        if (options->cascades) {
            continue;
        }
        build_scene(smoke, options, NULL, 0.0f, 0.0f, &scene);
        scene.post.flags |= BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS;
        uint8_t *none = render(smoke, &scene);
        dump(options->name, "lean", none);
        BTBHGPUSceneWaterFlow flows[4];
        flows[0] = plane_flow(moving, 1.5f, 2.0f, 0.7f);
        flows[0].foam = 1.0f;
        flows[1] = plane_flow(still, 0.5f, 2.0f, 0.7f);
        flows[2] = plane_flow(NULL, 1.0f, 2.0f, 0.5f);
        flows[3] = plane_flow(moving, 1.0f, 0.0f, 0.5f);
        static const char *const names[4] = { "moving", "nearly still", "the map NULL", "period 0" };
        for (uint32_t which = 0u; which < 4u; ++which) {
            build_scene(smoke, options, &flows[which], 0.0f, 0.0f, &scene);
            scene.post.flags |= BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS;
            uint8_t *picture = render(smoke, &scene);
            const Difference against_none = compare_pictures(none, picture);
            if (against_none.any != 0u) {
                fprintf(stderr, "%s, lean, %s: %u px differ from no flow (largest %d)\n", options->name,
                    names[which], against_none.any, against_none.largest);
                dump(options->name, "lean-flow", picture);
            }
            assert(against_none.any == 0u);
            free(picture);
            frames += 1u;
        }
        free(none);
        scenes += 1u;
    }
    btbh_gpu_texture_destroy(moving);
    btbh_gpu_texture_destroy(still);
    printf("lean frames: %u scenes (ice, the cover bit and the height fade among them) draw byte for byte as without a "
        "flow with a moving one, a nearly still one and two the full frames refuse (the map NULL, period 0): %u "
        "frames, none refused; the see-through unlit plane stays on the fast unlit shader\n", scenes, frames);
}

/* The uniform flow's frame at `time` (the lit, unshadowed scene). */
static uint8_t *render_flow_at(SmokeWindow *smoke, BTBHGPUTexture *map, float time) {
    static Scene scene;
    const BTBHGPUSceneWaterFlow flow = plane_flow(map, 1.5f, 2.0f, time);
    build_scene(smoke, &gallery[2], &flow, 0.0f, 0.0f, &scene);
    return render(smoke, &scene);
}

static void check_moving(SmokeWindow *smoke) {
    static Scene scene;
    const Options *options = &gallery[2];   /* unshadowed, lit */
    BTBHGPUTexture *east = uniform_flow(smoke->window, 255u, 128u, 0u, 255u);
    build_scene(smoke, options, NULL, 0.0f, 0.0f, &scene);
    uint8_t *none = render(smoke, &scene);

    /* Half a period (time 1 of a period of 2): phase 0 alone, 1 s old. The C copy's displacement, as a uv_offset. */
    BTBHGPUSceneWaterFlow flow = plane_flow(east, 1.5f, 2.0f, 1.0f);
    build_scene(smoke, options, &flow, 0.0f, 0.0f, &scene);
    const BTBHGPUSceneGeometryBatch *plane = &scene.batches[scene.plane_batch];
    float tiles[4];
    float controls[4];
    uint32_t mode[4] = { 0u, 0u, 0u, 0u };
    float phases[4];
    btbh_gpu_water_flow_pack(plane, tiles, controls, mode, phases);
    assert(phases[0] == 1.0f && phases[1] == 0.0f && phases[2] == 0.0f);
    const float texel[4] = { 1.0f, 128.0f / 255.0f, 0.0f, 1.0f };
    BTBHGPUWaterFlowShift shift;
    btbh_gpu_water_flow_shift(texel, controls, phases, &shift);
    uint8_t *half = render(smoke, &scene);
    build_scene(smoke, options, NULL, -shift.texture[0][0], -shift.texture[0][1], &scene);
    uint8_t *moved = render(smoke, &scene);
    const Difference against_moved = compare_pictures(half, moved);
    const Difference against_none = compare_pictures(half, none);
    printf("moving: half a period (%.4f, %.6f repeats back) against the uv_offset moved as far: %u px differ (%u by "
        "more than %d, largest %d); against no flow %u px\n", (double)shift.texture[0][0],
        (double)shift.texture[0][1], against_moved.any, against_moved.differing, PIXEL_TOLERANCE,
        against_moved.largest, against_none.any);
    dump("moving", "half", half);
    dump("moving", "offset", moved);
    assert(shift.texture[0][0] > 0.3f);
    assert(against_moved.differing <= DIFFERING_LIMIT);
    assert(against_none.differing > TEXELS / 5u);

    /* A quarter period apart, different pictures; half a period apart, the same (the two phases swap: phase 1 at
       time t + period / 2 is phase 0 at t, with its weight; the blend repeats every half period). */
    uint8_t *quarter = render_flow_at(smoke, east, 0.5f);
    uint8_t *three_quarters = render_flow_at(smoke, east, 1.5f);
    const Difference quarter_half = compare_pictures(quarter, half);
    const Difference quarters = compare_pictures(quarter, three_quarters);
    printf("moving: a quarter period against a half %u px differ; against three quarters (the phases swapped) %u px "
        "(largest %d)\n", quarter_half.any, quarters.any, quarters.largest);
    assert(quarter_half.differing > TEXELS / 10u);
    assert(quarters.differing <= DIFFERING_LIMIT / 4u);
    free(quarter);
    free(three_quarters);

    /* Each phase's reset (phase 0's at time 2, phase 1's at time 1): the frames 4 ms before and after differ about as
       much as two frames 8 ms apart elsewhere (time 0.5; the noise albedo moves a fifth of a texel in 8 ms, so every
       pair differs): the phase that jumps weighs 0 there. The mean difference a channel, at most 1.75 times (one
       phase alone, as at a reset, moves its noise more than a blend of two: about the square root of 2). */
    const float gap = 0.004f;
    const float times[3] = { 0.5f, 1.0f, 2.0f };
    double steps[3];
    for (uint32_t index = 0u; index < 3u; ++index) {
        uint8_t *before = render_flow_at(smoke, east, times[index] - gap);
        uint8_t *after = render_flow_at(smoke, east, times[index] + gap);
        const Difference across = compare_pictures(before, after);
        steps[index] = mean_difference(before, after);
        printf("moving: 8 ms across time %.1f%s: a mean %.3f levels a channel (%u px differ, largest %d)\n",
            (double)times[index],
            index == 0u ? " (no reset)" : (index == 1u ? " (phase 1's reset)" : " (phase 0's reset)"),
            steps[index], across.any, across.largest);
        free(before);
        free(after);
    }
    assert(steps[0] > 0.0);
    assert(steps[1] <= 1.75 * steps[0] && steps[2] <= 1.75 * steps[0]);

    /* The map read at the flat world position: only its left half (x below 0) flows. The picture's left 40 % draws
       as the uniform flow's; its right 40 % byte for byte as no flow. */
    const uint8_t moving[4] = { 255u, 128u, 0u, 255u };
    const uint8_t idle[4] = { 255u, 128u, 0u, 0u };
    BTBHGPUTexture *split = flow_texture(smoke->window, moving, idle, FLOW_SIZE / 2u,
        BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR);
    uint8_t *halves = render_flow_at(smoke, split, 1.0f);
    const uint32_t edge = TARGET_SIZE * 2u / 5u;
    const Difference left = compare_columns(halves, half, 0u, edge);
    const Difference right = compare_columns(halves, none, TARGET_SIZE - edge, TARGET_SIZE);
    const Difference left_none = compare_columns(halves, none, 0u, edge);
    printf("moving: a map flowing on its left half: the picture's left against the uniform flow %u px differ (largest "
        "%d), against none %u; its right against none %u px\n", left.any, left.largest, left_none.any, right.any);
    dump("moving", "split", halves);
    assert(left.differing <= DIFFERING_LIMIT / 2u);
    assert(left_none.differing > TEXELS / 10u);
    assert(right.any == 0u);
    free(halves);
    btbh_gpu_texture_destroy(split);

    /* A map that covers only the plane's left half (u = x / 6 + 1: 0..1 for x from -6 to 0), flowing everywhere, its
       edge texels too: beyond it (x above 0) a counts as 0, so the right of the picture draws byte for byte as no
       flow, where the clamped sampler alone would repeat the edge's flow; its left as the uniform flow. */
    BTBHGPUSceneWaterFlow partial = plane_flow(east, 1.5f, 2.0f, 1.0f);
    partial.world_to_uv[0] = 1.0f / PLANE_HALF;
    partial.world_to_uv[2] = 1.0f;
    build_scene(smoke, options, &partial, 0.0f, 0.0f, &scene);
    uint8_t *covered = render(smoke, &scene);
    const Difference covered_left = compare_columns(covered, half, 0u, edge);
    const Difference beyond = compare_columns(covered, none, TARGET_SIZE - edge, TARGET_SIZE);
    printf("moving: a map over the plane's left half only: the picture's left against the uniform flow %u px differ "
        "(largest %d); its right (beyond the map) against none %u px\n", covered_left.any, covered_left.largest,
        beyond.any);
    dump("moving", "beyond", covered);
    assert(covered_left.differing <= DIFFERING_LIMIT / 2u);
    assert(beyond.any == 0u);
    free(covered);
    free(half);
    free(moved);
    free(none);
    btbh_gpu_texture_destroy(east);
}

static void check_foam(SmokeWindow *smoke) {
    static Scene scene;
    BTBHGPUTexture *foamy = uniform_flow(smoke->window, 128u, 128u, 255u, 255u);
    for (uint32_t surface = 0u; surface < 2u; ++surface) {
        const Options *options = surface == 0u ? &gallery[2] : &gallery[8];   /* lit or SURFACE_WATER, unshadowed */
        double levels[3];
        uint8_t *pictures[3];
        static const float gains[3] = { 0.0f, 0.5f, 1.0f };
        for (uint32_t gain = 0u; gain < 3u; ++gain) {
            BTBHGPUSceneWaterFlow flow = plane_flow(foamy, 0.5f, 2.0f, 0.7f);
            flow.foam = gains[gain];
            build_scene(smoke, options, &flow, 0.0f, 0.0f, &scene);
            pictures[gain] = render(smoke, &scene);
            levels[gain] = mean_level(pictures[gain]);
        }
        const Difference full = compare_pictures(pictures[0], pictures[2]);
        printf("foam on the %s plane: mean level %.1f without, %.1f at 0.5, %.1f at 1 (%u px differ)\n",
            surface == 0u ? "lit" : "SURFACE_WATER", levels[0], levels[1], levels[2], full.any);
        dump(options->name, "foam", pictures[2]);
        if (surface == 0u) {
            assert(levels[1] > levels[0] + 10.0 && levels[2] > levels[1] + 10.0);
        } else {
            /* The crests' foam: a lighter pale where the waves crest. */
            assert(levels[2] > levels[0] + 1.0 && full.differing > TEXELS / 20u);
        }
        for (uint32_t gain = 0u; gain < 3u; ++gain) {
            free(pictures[gain]);
        }
    }
    btbh_gpu_texture_destroy(foamy);
}

/* PIXEL_WATER's mask where the plane's coordinate is below 0 (since 0.47.2, found by Tyrian3D on NVIDIA's Vulkan
   driver): the mask is read by texel (smooth_water_mask), wrapped by the shader, so a mask that repeats draws the same
   with the coordinate a whole number of textures on. The plane's coordinate runs -1.5..1.5: more than half of it reads
   texels below 0. The mask's sizes aren't powers of two (50 x 44, in 10 x 11 texel blocks), where a remainder taken
   unsigned differs from the signed one (with a power of two the two agree, which hid it in the gallery's 64 x 64
   shore). */
static void check_mask_wrap(SmokeWindow *smoke) {
    enum { MASK_WIDTH = 50, MASK_HEIGHT = 44 };
    static uint8_t pixels[MASK_WIDTH * MASK_HEIGHT * 4];
    static const uint8_t blocks[4][5] = {
        { 1u, 0u, 0u, 1u, 0u }, { 0u, 1u, 0u, 0u, 1u }, { 1u, 1u, 0u, 1u, 0u }, { 0u, 0u, 1u, 0u, 0u },
    };
    for (uint32_t y = 0u; y < MASK_HEIGHT; ++y) {
        for (uint32_t x = 0u; x < MASK_WIDTH; ++x) {
            uint8_t *texel = &pixels[(y * MASK_WIDTH + x) * 4u];
            texel[0] = 255u;
            texel[1] = 140u;
            texel[2] = blocks[y / 11u][x / 10u] != 0u ? 255u : 0u;
            texel[3] = 255u;
        }
    }
    BTBHGPUTextureReport texture_report;
    memset(&texture_report, 0, sizeof(texture_report));
    BTBHGPUTexture *mask = btbh_gpu_window_texture_create_rgba8_ex(smoke->window, pixels, MASK_WIDTH, MASK_HEIGHT, 0u,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, BTBH_GPU_TEXTURE_WRAP_REPEAT, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR,
        &texture_report);
    assert(mask != NULL);
    const Options options = { .name = "mask-wrap", .shadows = SHADOWS_NONE, .surface = SURFACE_PIXEL_WATER };
    static Scene scene;
    uint8_t *pictures[2];
    for (uint32_t moved = 0u; moved < 2u; ++moved) {
        build_scene(smoke, &options, NULL, moved != 0u ? 2.0f : 0.0f, moved != 0u ? 2.0f : 0.0f, &scene);
        scene.batches[scene.plane_batch].orm_texture = mask;
        pictures[moved] = render(smoke, &scene);
        dump(options.name, moved != 0u ? "moved" : "below-zero", pictures[moved]);
    }
    const Difference difference = compare_pictures(pictures[0], pictures[1]);
    printf("PIXEL_WATER's mask (50 x 44) below a coordinate of 0 against two whole textures on: %u px differ (%u by "
        "more than %d, largest %d)\n", difference.any, difference.differing, PIXEL_TOLERANCE, difference.largest);
    assert(difference.differing == 0u);
    free(pictures[0]);
    free(pictures[1]);
    btbh_gpu_texture_destroy(mask);
}

/* How much a picture (TARGET_SIZE square) repeats: the most it is like itself (their correlation) moved by from `low` to
   `high` pixels any way, its broad light and dark (a mean of 41 pixels square) taken out. */
static double picture_repeats(const float *picture, uint32_t low, uint32_t high) {
    static float fine[TARGET_SIZE][TARGET_SIZE];
    const int32_t size = (int32_t)TARGET_SIZE, reach = 20;
    for (int32_t y = 0; y < size; ++y) {
        for (int32_t x = 0; x < size; ++x) {
            const int32_t y0 = SDL_max(y - reach, 0), y1 = SDL_min(y + reach, size - 1);
            const int32_t x0 = SDL_max(x - reach, 0), x1 = SDL_min(x + reach, size - 1);
            double sum = 0.0;
            for (int32_t j = y0; j <= y1; ++j) {
                for (int32_t i = x0; i <= x1; ++i) {
                    sum += picture[j * size + i];
                }
            }
            fine[y][x] = picture[y * size + x] - (float)(sum / ((y1 - y0 + 1) * (x1 - x0 + 1)));
        }
    }
    double most = -1.0;
    for (int32_t dy = 0; dy <= (int32_t)high; ++dy) {
        for (int32_t dx = -(int32_t)high; dx <= (int32_t)high; ++dx) {
            const int32_t distance = dx * dx + dy * dy;
            if (distance < (int32_t)(low * low) || distance > (int32_t)(high * high) || (dy == 0 && dx < 0)) {
                continue;
            }
            double both = 0.0, first = 0.0, second = 0.0;
            for (int32_t y = 0; y < size - dy; ++y) {
                for (int32_t x = SDL_max(-dx, 0); x < size - SDL_max(dx, 0); ++x) {
                    const double a = fine[y][x], b = fine[y + dy][x + dx];
                    both += a * b;
                    first += a * a;
                    second += b * b;
                }
            }
            most = SDL_max(most, both / sqrt(SDL_max(first * second, 1.0e-12)));
        }
    }
    return most;
}

/* PIXEL_WATER's sun glints don't lie in a grid (since 0.51.2, found by Tyrian3D: the chop's three waves cross in a
   lattice, and its highlights drew rows and columns of pale blocks). The water from straight above and far away, the sun
   overhead: 32 units of its scale across the picture, all of it reflecting the sun; the plane rough and without its
   textures, whose own sparkle would hide the pattern. */
static void check_glints(SmokeWindow *smoke) {
    static const uint8_t water[4] = { 255u, 255u, 255u, 255u };
    BTBHGPUTextureReport texture_report;
    memset(&texture_report, 0, sizeof(texture_report));
    BTBHGPUTexture *mask = btbh_gpu_window_texture_create_rgba8_ex(smoke->window, water, 1u, 1u, 0u,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, BTBH_GPU_TEXTURE_WRAP_REPEAT, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR,
        &texture_report);
    assert(mask != NULL);
    BTBHGPUTexture *map = uniform_flow(smoke->window, 200u, 128u, 0u, 255u);
    const Options options = { .name = "glints", .shadows = SHADOWS_NONE, .surface = SURFACE_PIXEL_WATER };
    const float across = 32.0f;
    const float eye[3] = { 0.0f, 200.0f, 0.2f };
    const float centre[3] = { 0.0f, 0.0f, 0.0f };
    const float rcp = 1.0f / (PLANE_HALF * 0.98f);
    const float orthographic[16] = {
        rcp, 0.0f, 0.0f, 0.0f,
        0.0f, rcp, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f / (150.0f - 250.0f), 0.0f,
        0.0f, 0.0f, 150.0f / (150.0f - 250.0f), 1.0f,
    };
    static Scene scene;
    static float glints[TEXELS];
    double worst = 0.0;
    for (uint32_t flowing = 0u; flowing < 2u; ++flowing) {
        for (uint32_t moment = 0u; moment < 4u; ++moment) {
            BTBHGPUSceneWaterFlow flow = plane_flow(map, 1.0f, 2.0f, 0.5f);
            flow.time = 0.4f * (float)moment;
            uint8_t *pictures[2];
            for (uint32_t sun = 0u; sun < 2u; ++sun) {
                build_scene(smoke, &options, flowing != 0u ? &flow : NULL, 0.0f, 0.0f, &scene);
                scene.batch_count = scene.plane_batch + 1u; /* (without the box in the water) */
                scene.camera = look_at(eye, centre, 1.0f, 1.0f, orthographic);
                scene.lighting.directional_x = 0.0f;
                scene.lighting.directional_y = -1.0f;
                scene.lighting.directional_z = 0.0f;
                BTBHGPUSceneGeometryBatch *plane = &scene.batches[scene.plane_batch];
                plane->albedo_texture = NULL;
                plane->normal_texture = NULL;
                plane->roughness = 1.0f;
                plane->orm_texture = mask;
                plane->surface_time = 7.3f + 11.9f * (float)moment;
                plane->surface_parameters0[0] = 2.0f * PLANE_HALF * 0.98f / across;
                plane->surface_parameters0[1] = sun != 0u ? 1.0f : 1.0e-5f;
                plane->surface_parameters0[2] = 900.0f;
                pictures[sun] = render(smoke, &scene);
            }
            double mean = 0.0;
            for (uint32_t index = 0u; index < TEXELS; ++index) {
                glints[index] = (float)pictures[1][index * 4u + 1u] - (float)pictures[0][index * 4u + 1u];
                mean += glints[index];
            }
            mean /= TEXELS;
            if (moment == 0u) {
                dump(options.name, flowing != 0u ? "flow" : "still", pictures[1]);
            }
            const double texels_per_unit = (double)TARGET_SIZE / across;
            const double repeats = picture_repeats(glints, (uint32_t)(5.0 * texels_per_unit),
                (uint32_t)(16.0 * texels_per_unit));
            printf("PIXEL_WATER's glints%s, moment %u: %.1f levels on average, %.2f like themselves elsewhere\n",
                flowing != 0u ? " in a flow" : "", moment, mean, repeats);
            assert(mean > 4.0); /* (the sun is there) */
            worst = SDL_max(worst, repeats);
            free(pictures[0]);
            free(pictures[1]);
        }
    }
    printf("PIXEL_WATER's glints: at most %.2f like themselves elsewhere (the grid before 0.51.2: 0.80)\n", worst);
    assert(worst < 0.6);
    btbh_gpu_texture_destroy(map);
    btbh_gpu_texture_destroy(mask);
}

static void expect_refused(SmokeWindow *smoke, Scene *scene, const char *what, const char *needle) {
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = render_with(smoke, scene, &report);
    printf("refused %-40s %d: %s\n", what, (int)result, report.message);
    assert(result == BTBH_GPU_INVALID_ARGUMENT);
    char named[64];
    (void)snprintf(named, sizeof(named), "batch %u: water_flow: ", scene->plane_batch);
    assert(strstr(report.message, named) != NULL);
    assert(strstr(report.message, needle) != NULL);
}

static void check_refusals(SmokeWindow *smoke, SmokeWindow *other) {
    static Scene scene;
    const Options *lit = &gallery[2];
    BTBHGPUTexture *map = uniform_flow(smoke->window, 200u, 128u, 0u, 255u);
    BTBHGPUTexture *srgb = flow_texture(smoke->window, (const uint8_t[4]){ 200u, 128u, 0u, 255u },
        (const uint8_t[4]){ 200u, 128u, 0u, 255u }, FLOW_SIZE, BTBH_GPU_TEXTURE_COLOR_SPACE_SRGB);
    BTBHGPUTexture *foreign = uniform_flow(other->window, 200u, 128u, 0u, 255u);
    uint32_t refused = 0u;
    BTBHGPUSceneWaterFlow flow;
#define REFUSE(what, needle, change)                                     \
    do {                                                                 \
        flow = plane_flow(map, 1.0f, 2.0f, 0.5f);                        \
        change;                                                          \
        build_scene(smoke, lit, &flow, 0.0f, 0.0f, &scene);              \
        expect_refused(smoke, &scene, what, needle);                     \
        refused += 1u;                                                   \
    } while (0)
    REFUSE("the map NULL", "flow (the flow map) is NULL", flow.flow = NULL);
    REFUSE("an sRGB map", "sRGB", flow.flow = srgb);
    REFUSE("a 2D array as the map", "2D array", flow.flow = smoke->maps);
    REFUSE("another window's map", "another window", flow.flow = foreign);
    REFUSE("world_to_uv NaN", "world_to_uv must be finite", flow.world_to_uv[2] = NAN);
    REFUSE("texture_per_world infinite", "texture_per_world must be finite", flow.texture_per_world[1] = INFINITY);
    REFUSE("speed_scale NaN", "speed_scale must be finite", flow.speed_scale = NAN);
    REFUSE("period 0", "period must be finite and above 0", flow.period = 0.0f);
    REFUSE("period -1", "period must be finite and above 0", flow.period = -1.0f);
    REFUSE("strength infinite", "strength must be finite", flow.strength = -INFINITY);
    REFUSE("foam NaN", "foam must be finite", flow.foam = NAN);
    REFUSE("time infinite", "time must be finite", flow.time = INFINITY);
    REFUSE("flags 1", "flags must be 0", flow.flags = 1u);
    REFUSE("reserved[1] 1", "reserved must be 0", flow.reserved[1] = 1u);
#undef REFUSE
    /* What a batch with a flow may not be. */
    flow = plane_flow(map, 1.0f, 2.0f, 0.5f);
    build_scene(smoke, lit, &flow, 0.0f, 0.0f, &scene);
    scene.batches[scene.plane_batch].world_detail = &smoke->detail;
    expect_refused(smoke, &scene, "beside a world-detail texture", "world_detail with a texture");
    build_scene(smoke, lit, &flow, 0.0f, 0.0f, &scene);
    scene.batches[scene.plane_batch].world_detail_table = &smoke->table;
    expect_refused(smoke, &scene, "beside a table with map_layers", "world_detail_table with map_layers");
    build_scene(smoke, lit, &flow, 0.0f, 0.0f, &scene);
    BTBHGPUSceneGeometryBatch *plane = &scene.batches[scene.plane_batch];
    plane->surface_variant = BTBH_GPU_SCENE_SURFACE_REFRACT;
    plane->transparency_enabled = 1u;
    plane->surface_parameters0[0] = 12.0f;
    expect_refused(smoke, &scene, "on a refracting batch", "REFRACT");
    refused += 3u;
    /* The bits whose files have no _flow twin, on the lit plane of a window without a cover (COVER_0 and COVER_1
       refused whether or not the batch would take a cover), and the height fade's. The gallery's ice, cover and fade
       scenes refuse theirs too. */
    static const struct {
        const char *what;
        uint8_t bit;
        const char *needle;
    } bits[3] = {
        { "with COVER_0 (no cover set)", (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0, "a cover bit (flags2 COVER_0" },
        { "with COVER_1 (no cover set)", (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_1, "a cover bit (flags2 COVER_0" },
        { "with HEIGHT_FADE", (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE, "the height fade's bit" },
    };
    for (uint32_t bit = 0u; bit < 3u; ++bit) {
        build_scene(smoke, lit, &flow, 0.0f, 0.0f, &scene);
        scene.batches[scene.plane_batch].flags2 |= bits[bit].bit;
        expect_refused(smoke, &scene, bits[bit].what, bits[bit].needle);
        refused += 1u;
    }
    /* The looks only the fast unlit shader's files draw (decision 15), on the see-through unlit plane (which leaves
       that shader for a flow): the soft fade's bit (with a fade distance) and IN_VOLUMES. */
    const Options *unlit_see_through = &gallery[6];
    assert(unlit_see_through->surface == SURFACE_UNLIT_SEE_THROUGH);
    build_scene(smoke, unlit_see_through, &flow, 0.0f, 0.0f, &scene);
    scene.batches[scene.plane_batch].flags2 |= (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE;
    scene.batches[scene.plane_batch].surface_parameters0[0] = 0.5f;
    expect_refused(smoke, &scene, "unlit see-through with SOFT_FADE", "the soft fade's bit (flags2 SOFT_FADE)");
    build_scene(smoke, unlit_see_through, &flow, 0.0f, 0.0f, &scene);
    scene.batches[scene.plane_batch].flags2 |= (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES;
    expect_refused(smoke, &scene, "unlit see-through with IN_VOLUMES", "flags2 IN_VOLUMES");
    refused += 2u;
    /* A detail without a texture, or a table without maps, beside a flow: drawn. */
    build_scene(smoke, lit, &flow, 0.0f, 0.0f, &scene);
    BTBHGPUSceneWorldDetail bare_detail = smoke->detail;
    bare_detail.albedo_texture = NULL;
    bare_detail.normal_texture = NULL;
    bare_detail.orm_texture = NULL;
    BTBHGPUSceneWorldDetailTable bare_table = smoke->table;
    bare_table.map_layers = NULL;
    scene.batches[scene.plane_batch].world_detail = &bare_detail;
    scene.batches[scene.plane_batch].world_detail_table = &bare_table;
    free(render(smoke, &scene));
    printf("refusals: %u, each naming the batch and water_flow; a detail without textures and a table without maps "
        "beside a flow draw\n", refused);
    btbh_gpu_texture_destroy(map);
    btbh_gpu_texture_destroy(srgb);
    btbh_gpu_texture_destroy(foreign);
}

typedef struct ShaderCopy {
    char from[1100];
    char to[1100];
    uint32_t copied;
} ShaderCopy;

static SDL_EnumerationResult SDLCALL copy_shader_file(void *userdata, const char *dirname, const char *fname) {
    ShaderCopy *copy = (ShaderCopy *)userdata;
    (void)dirname;
    char from[2300];
    char to[2300];
    (void)snprintf(from, sizeof(from), "%s/%s", copy->from, fname);
    (void)snprintf(to, sizeof(to), "%s/%s", copy->to, fname);
    SDL_PathInfo info;
    if (SDL_GetPathInfo(from, &info) && info.type == SDL_PATHTYPE_FILE) {
        assert(SDL_CopyFile(from, to));
        copy->copied += 1u;
    }
    return SDL_ENUM_CONTINUE;
}

/* Deletes a file of the copy (`userdata`, its folder). */
static SDL_EnumerationResult SDLCALL remove_copied_file(void *userdata, const char *dirname, const char *fname) {
    (void)dirname;
    char path[2300];
    (void)snprintf(path, sizeof(path), "%s/%s", (const char *)userdata, fname);
    assert(SDL_RemovePath(path));
    return SDL_ENUM_CONTINUE;
}

/* The six _flow twins (RFC 0035's decision 10). */
static const char *const flow_twins[6] = {
    "production_model_flow.frag",
    "production_model_rc_flow.frag",
    "production_model_2d_shadows_flow.frag",
    "production_model_rc_2d_shadows_flow.frag",
    "production_model_unshadowed_flow.frag",
    "production_model_rc_unshadowed_flow.frag",
};

static BTBHGPUResult prewarm_scene(const SmokeWindow *smoke, const Scene *scene, BTBHGPUSceneReport *report) {
    memset(report, 0, sizeof(*report));
    const ShaderSet *set = &smoke->shaders;
    return btbh_gpu_window_scene_prewarm_render_to_target(
        smoke->window, smoke->target,
        set->paths[0], set->paths[1], set->paths[2], set->paths[3],
        set->paths[4], set->paths[5], set->paths[6], set->paths[7],
        set->paths[8], set->paths[9], set->paths[10],
        SMOKE_SHADER_FORMAT, TARGET_SIZE, TARGET_SIZE,
        &scene->lighting, &scene->post, scene->batches, scene->batch_count, report);
}

/* The twins in a copy of the shaders. A prewarm of a flowing batch in `warm` makes its twin's pipeline: with the twins
   then removed from the copy, `warm` still draws the flow, byte for byte as `smoke` (the shaders' own window). `fresh`,
   which never made one, fails a flowing batch's present naming the twin its frame picks (the sun's shadow, the omni's,
   none, the cascades), and draws it without a flow, in a lean frame (which ignores the flow) and through a lean
   prewarm. */
static void check_twins(SmokeWindow *smoke, SmokeWindow *warm, SmokeWindow *fresh) {
    static Scene scene;
    ShaderCopy copy;
    memset(&copy, 0, sizeof(copy));
    (void)snprintf(copy.from, sizeof(copy.from), "%s", BTBH_GPU_SMOKE_SHADER_DIR);
    (void)snprintf(copy.to, sizeof(copy.to), "%s/../flow_twins", BTBH_GPU_SMOKE_SHADER_DIR);
    (void)SDL_CreateDirectory(copy.to);
    assert(SDL_EnumerateDirectory(copy.from, copy_shader_file, &copy));
    assert(copy.copied > 11u);
    shader_set_in(&warm->shaders, copy.to);
    shader_set_in(&fresh->shaders, copy.to);
    BTBHGPUTexture *maps[3] = {
        uniform_flow(smoke->window, 200u, 90u, 120u, 255u),
        uniform_flow(warm->window, 200u, 90u, 120u, 255u),
        uniform_flow(fresh->window, 200u, 90u, 120u, 255u),
    };
    BTBHGPUSceneWaterFlow flows[3];
    for (uint32_t which = 0u; which < 3u; ++which) {
        flows[which] = plane_flow(maps[which], 1.5f, 2.0f, 0.6f);
        flows[which].foam = 0.7f;
    }
    const Options *sun = &gallery[0];

    /* The prewarm, then the twins removed. */
    build_scene(warm, sun, &flows[1], 0.0f, 0.0f, &scene);
    BTBHGPUSceneReport report;
    const BTBHGPUResult prewarmed = prewarm_scene(warm, &scene, &report);
    if (prewarmed != BTBH_GPU_OK) {
        fprintf(stderr, "prewarm: %s\n", report.message);
    }
    assert(prewarmed == BTBH_GPU_OK);
    const uint32_t created = report.prewarm_created_count;
    assert(created > 0u);
    for (uint32_t twin = 0u; twin < 6u; ++twin) {
        char path[1200];
        (void)snprintf(path, sizeof(path), "%s/%s%s", copy.to, flow_twins[twin], SMOKE_SHADER_EXTENSION);
        assert(SDL_RemovePath(path));
    }
    uint8_t *warmed = render(warm, &scene);
    build_scene(smoke, sun, &flows[0], 0.0f, 0.0f, &scene);
    uint8_t *own = render(smoke, &scene);
    const Difference against_own = compare_pictures(own, warmed);
    if (against_own.any != 0u) {
        fprintf(stderr, "prewarmed: %u px differ from the shaders' own window (largest %d)\n", against_own.any,
            against_own.largest);
    }
    assert(against_own.any == 0u);
    free(own);
    free(warmed);
    printf("twins: a prewarm of a flowing batch made %u pipelines; with the twins removed its window draws the flow "
        "byte for byte as the shaders' own window\n", created);

    /* Without them. */
    static const struct {
        uint32_t scene;
        const char *twin;
    } picks[4] = {
        { 0u, "production_model_2d_shadows_flow.frag" },
        { 1u, "production_model_flow.frag" },
        { 2u, "production_model_unshadowed_flow.frag" },
        { 3u, "production_model_rc_2d_shadows_flow.frag" },
    };
    for (uint32_t pick = 0u; pick < 4u; ++pick) {
        const Options *options = &gallery[picks[pick].scene];
        build_scene(fresh, options, &flows[2], 0.0f, 0.0f, &scene);
        const BTBHGPUResult result = render_with(fresh, &scene, &report);
        printf("twins: %s without %s: %d \"%s\"\n", options->name, picks[pick].twin, (int)result, report.message);
        assert(result == BTBH_GPU_INVALID_ARGUMENT);
        assert(strstr(report.message, "A flowing batch's fragment shader (a water_flow's _flow twin)") != NULL);
        assert(strstr(report.message, "is missing (build the shaders from 0.43.0 or later)") != NULL);
        char path[1200];
        (void)snprintf(path, sizeof(path), "%s/%s%s", copy.to, picks[pick].twin, SMOKE_SHADER_EXTENSION);
        assert(smoke_message_names(report.message, sizeof(report.message), path));
        build_scene(fresh, options, NULL, 0.0f, 0.0f, &scene);
        assert(render_with(fresh, &scene, &report) == BTBH_GPU_OK);
    }
    build_scene(fresh, sun, &flows[2], 0.0f, 0.0f, &scene);
    scene.post.flags |= BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS;
    assert(prewarm_scene(fresh, &scene, &report) == BTBH_GPU_OK);
    assert(render_with(fresh, &scene, &report) == BTBH_GPU_OK);
    printf("twins: without them a flowing batch fails the present naming its twin (4 picks); without a flow, in a lean "
        "frame and through a lean prewarm it draws\n");
    for (uint32_t which = 0u; which < 3u; ++which) {
        btbh_gpu_texture_destroy(maps[which]);
    }
    shader_set_in(&warm->shaders, BTBH_GPU_SMOKE_SHADER_DIR);
    shader_set_in(&fresh->shaders, BTBH_GPU_SMOKE_SHADER_DIR);
    /* The copy (28 MB) deleted: its files, then its folder. */
    assert(SDL_EnumerateDirectory(copy.to, remove_copied_file, copy.to));
    assert(SDL_RemovePath(copy.to));
    SDL_PathInfo info;
    assert(!SDL_GetPathInfo(copy.to, &info));
}

/* ------------------------------------------------------------------- through btbh_gpu_window_scene_present_views */

static BTBHGPUSceneViewReport view_reports[1];

/* The scene through present_views (one view, the whole frame, at the window's size), the window's frame copied out and
   read back. */
static uint8_t *present_view(SmokeWindow *smoke, const Scene *scene) {
    BTBHGPUSceneView view;
    memset(&view, 0, sizeof(view));
    memcpy(view.view_projection, scene->camera.view_projection, sizeof(view.view_projection));
    memcpy(view.right, scene->camera.right, sizeof(view.right));
    memcpy(view.up, scene->camera.up, sizeof(view.up));
    memcpy(view.position, scene->camera.position, sizeof(view.position));
    view.lighting = &scene->lighting;
    BTBHGPUSceneReport report;
    memset(&report, 0, sizeof(report));
    const ShaderSet *set = &smoke->shaders;
    const BTBHGPUResult result = btbh_gpu_window_scene_present_views(
        smoke->window,
        set->paths[0], set->paths[1], set->paths[2], set->paths[3],
        set->paths[4], set->paths[5], set->paths[6], set->paths[7],
        set->paths[8], set->paths[9], set->paths[10],
        SMOKE_SHADER_FORMAT, smoke->copied->width, smoke->copied->height,
        &view, 1u, &scene->lighting, &scene->post,
        &scene->instances[0][0], scene->instance_count, scene->instance_count,
        scene->batches, NULL, NULL, scene->batch_count,
        24u, 26u, 34u, 255u, view_reports, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "%s (present_views): %s\n", scene->name, report.message);
    }
    assert(result == BTBH_GPU_OK);
    BTBHGPUTextureReport texture_report;
    assert(btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->copied, &texture_report) == BTBH_GPU_OK);
    return read_texture(smoke->window, smoke->copied);
}

/* Through present_views: the sun's plane and the lifted, prepassed one; a flow that moves nothing (a 0, speed 0) byte
   for byte as none, a moving one drawn. */
static void check_views(SmokeWindow *smoke) {
    static Scene scene;
    BTBHGPUTexture *idle = uniform_flow(smoke->window, 255u, 30u, 255u, 0u);
    BTBHGPUTexture *full = uniform_flow(smoke->window, 255u, 0u, 0u, 255u);
    BTBHGPUTexture *east = uniform_flow(smoke->window, 255u, 128u, 0u, 255u);
    const size_t bytes = (size_t)smoke->copied->width * smoke->copied->height * 4u;
    static const char *const names[2] = { "sun", "lifted-prepassed" };
    for (uint32_t pick = 0u; pick < 2u; ++pick) {
        const Options *options = NULL;
        for (uint32_t index = 0u; index < GALLERY_COUNT; ++index) {
            if (strcmp(gallery[index].name, names[pick]) == 0) {
                options = &gallery[index];
            }
        }
        assert(options != NULL);
        build_scene(smoke, options, NULL, 0.0f, 0.0f, &scene);
        uint8_t *none = present_view(smoke, &scene);
        BTBHGPUSceneWaterFlow flows[3];
        flows[0] = plane_flow(idle, 1.5f, 2.0f, 0.7f);
        flows[0].foam = 1.0f;
        flows[1] = plane_flow(full, 0.0f, 2.0f, 0.7f);
        flows[1].foam = 1.0f;
        flows[2] = plane_flow(east, 1.5f, 2.0f, 1.0f);
        uint8_t *pictures[3];
        for (uint32_t which = 0u; which < 3u; ++which) {
            build_scene(smoke, options, &flows[which], 0.0f, 0.0f, &scene);
            pictures[which] = present_view(smoke, &scene);
        }
        size_t moved = 0u;
        for (size_t index = 0u; index < bytes; ++index) {
            moved += pictures[2][index] != none[index] ? 1u : 0u;
        }
        printf("present_views %-16s a 0 and speed 0 %s as none; a moving flow changes %zu of %zu bytes\n",
            options->name, memcmp(pictures[0], none, bytes) == 0 && memcmp(pictures[1], none, bytes) == 0
                ? "byte for byte" : "NOT", moved, bytes);
        assert(memcmp(pictures[0], none, bytes) == 0);
        assert(memcmp(pictures[1], none, bytes) == 0);
        assert(moved > bytes / 10u);
        for (uint32_t which = 0u; which < 3u; ++which) {
            free(pictures[which]);
        }
        free(none);
    }
    btbh_gpu_texture_destroy(idle);
    btbh_gpu_texture_destroy(full);
    btbh_gpu_texture_destroy(east);
}

/* ------------------------------------------------------------------------- BTBH_SMOKE_BENCH=1 or =flow: the cost */

#define BENCH_ROUNDS 10
#define BENCH_WARM_FRAMES 3
#define BENCH_FRAMES 20
#define BENCH_LAYERS 8u

typedef struct BenchConfig {
    const char *name;
    SmokeWindow *smoke;
    bool water;
    const BTBHGPUSceneWaterFlow *flow;
    double times[BENCH_ROUNDS];
    uint32_t sample_count;
} BenchConfig;

static int compare_doubles(const void *left, const void *right) {
    const double a = *(const double *)left;
    const double b = *(const double *)right;
    return a < b ? -1 : (a > b ? 1 : 0);
}

/* One turn: BENCH_WARM_FRAMES frames, a wait, then BENCH_FRAMES frames back to back and one wait. Eight coplanar
   layers of a 120-unit plane seen from above fill the target; each shades every pixel (LESS_EQUAL). */
static void bench_turn(BenchConfig *config, BTBHGPUTexture *target, BTBHGPUCustomMesh *plane, BTBHGPUTexture *albedo,
    BTBHGPUTexture *normal) {
    SmokeWindow *smoke = config->smoke;
    const float aspect = (float)target->width / (float)target->height;
    const float eye[3] = { 0.0f, 9.0f, 3.0f };
    const float centre[3] = { 0.0f, 0.0f, 0.0f };
    const SmokeCamera camera = look_at(eye, centre, 0.9f, aspect, NULL);
    static const float white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    float instances[1][FLOATS];
    instance_at(instances[0], 0.0f, 0.0f, 0.0f, 10.0f, white);
    BTBHGPUSceneGeometryBatch batches[BENCH_LAYERS];
    for (uint32_t layer = 0u; layer < BENCH_LAYERS; ++layer) {
        batches[layer] = base_batch();
        batches[layer].custom_mesh = plane;
        batches[layer].albedo_texture = albedo;
        batches[layer].normal_texture = normal;
        batches[layer].flags = BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW;
        batches[layer].depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL;
        batches[layer].uv_scale_x = 10.0f;
        batches[layer].uv_scale_y = 10.0f;
        if (config->water) {
            batches[layer].surface_variant = BTBH_GPU_SCENE_SURFACE_WATER;
            batches[layer].surface_time = 1.3f;
        }
        batches[layer].water_flow = config->flow;
    }
    const BTBHGPUSceneLighting lighting = scene_lighting(SHADOWS_SUN);
    const BTBHGPUScenePost post = scene_post();
    SDL_GPUDevice *device = smoke->window->device->gpu;
    uint64_t started = 0u;
    for (int frame = 0; frame < BENCH_WARM_FRAMES + BENCH_FRAMES; ++frame) {
        if (frame == BENCH_WARM_FRAMES) {
            (void)SDL_WaitForGPUIdle(device);
            started = SDL_GetTicksNS();
        }
        BTBHGPUSceneReport report;
        const ShaderSet *set = &smoke->shaders;
        const BTBHGPUResult rendered = btbh_gpu_window_scene_render_to_target(
            smoke->window, target,
            set->paths[0], set->paths[1], set->paths[2], set->paths[3],
            set->paths[4], set->paths[5], set->paths[6], set->paths[7],
            set->paths[8], set->paths[9], set->paths[10],
            SMOKE_SHADER_FORMAT, target->width, target->height,
            camera.view_projection, camera.right, camera.up, camera.position,
            &lighting, &post, &instances[0][0], 1u, 1u,
            batches, NULL, NULL, BENCH_LAYERS,
            12u, 14u, 20u, 255u, &report);
        if (rendered != BTBH_GPU_OK) {
            fprintf(stderr, "bench: %s\n", report.message);
        }
        assert(rendered == BTBH_GPU_OK);
    }
    (void)SDL_WaitForGPUIdle(device);
    if (config->sample_count < BENCH_ROUNDS) {
        config->times[config->sample_count++] = (double)(SDL_GetTicksNS() - started) / 1.0e6 / BENCH_FRAMES;
    }
}

/* A 256 x 256 flow map of swirls: velocities all round, foam in streaks, a 1 but at the edges. */
static BTBHGPUTexture *bench_flow_texture(BTBHGPUWindow *window) {
    const uint32_t size = 256u;
    uint8_t *pixels = malloc((size_t)size * size * 4u);
    assert(pixels != NULL);
    for (uint32_t y = 0u; y < size; ++y) {
        for (uint32_t x = 0u; x < size; ++x) {
            const float u = (float)x / (float)size * 6.2831853f;
            const float v = (float)y / (float)size * 6.2831853f;
            uint8_t *texel = &pixels[((size_t)y * size + x) * 4u];
            texel[0] = (uint8_t)lroundf(127.5f + 120.0f * sinf(3.0f * v));
            texel[1] = (uint8_t)lroundf(127.5f + 120.0f * cosf(2.0f * u));
            texel[2] = (uint8_t)lroundf(127.5f + 127.0f * sinf(5.0f * u + 3.0f * v));
            texel[3] = (x < 4u || y < 4u) ? 0u : 255u;
        }
    }
    BTBHGPUTexture *texture = texture_from(window, pixels, size, BTBH_GPU_TEXTURE_FILTER_LINEAR,
        BTBH_GPU_TEXTURE_WRAP_CLAMP, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR);
    free(pixels);
    return texture;
}

static void bench_flow(SmokeWindow *smoke, SmokeWindow *baseline) {
    const char *device_name = SDL_GetStringProperty(
        SDL_GetGPUDeviceProperties(smoke->window->device->gpu), SDL_PROP_GPU_DEVICE_NAME_STRING, "unknown");
    BTBHGPUTexture *map = bench_flow_texture(smoke->window);
    BTBHGPUSceneWaterFlow flow = plane_flow(map, 1.2f, 2.0f, 0.37f);
    /* The plane is 120 units wide at scale 10: the map spans it. */
    flow.world_to_uv[0] = 1.0f / 120.0f;
    flow.world_to_uv[1] = 1.0f / 120.0f;
    flow.texture_per_world[0] = TEXTURE_PER_WORLD / 10.0f;
    flow.texture_per_world[1] = TEXTURE_PER_WORLD / 10.0f;
    flow.foam = 0.6f;
    flow.strength = 0.5f;
    static const uint32_t sizes[2][2] = { { 1920u, 1080u }, { 960u, 600u } };
    for (uint32_t size = 0u; size < 2u; ++size) {
        BTBHGPUTextureReport texture_report;
        BTBHGPUTexture *target = btbh_gpu_window_render_target_create(smoke->window, sizes[size][0], sizes[size][1],
            BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
        assert(target != NULL);
        BTBHGPUTexture *baseline_target = NULL;
        if (baseline != NULL) {
            baseline_target = btbh_gpu_window_render_target_create(baseline->window, sizes[size][0], sizes[size][1],
                BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
            assert(baseline_target != NULL);
        }
        BenchConfig configs[6];
        memset(configs, 0, sizeof(configs));
        configs[0] = (BenchConfig){ .name = "lit, no flow", .smoke = smoke };
        configs[1] = (BenchConfig){ .name = "lit, a flow", .smoke = smoke, .flow = &flow };
        configs[2] = (BenchConfig){ .name = "SURFACE_WATER, no flow", .smoke = smoke, .water = true };
        configs[3] = (BenchConfig){ .name = "SURFACE_WATER, a flow", .smoke = smoke, .water = true, .flow = &flow };
        configs[4] = (BenchConfig){ .name = "lit, baseline shaders", .smoke = baseline };
        configs[5] = (BenchConfig){ .name = "SURFACE_WATER, baseline", .smoke = baseline, .water = true };
        const uint32_t config_count = baseline != NULL ? 6u : 4u;
        for (int round = 0; round < BENCH_ROUNDS; ++round) {
            for (uint32_t index = 0u; index < config_count; ++index) {
                SmokeWindow *owner = configs[index].smoke;
                bench_turn(&configs[index], index >= 4u ? baseline_target : target, owner->plane, owner->albedo,
                    owner->normal);
            }
        }
        printf("bench on %s, %ux%u, the sun's soft shadow, %u coplanar screen-filling layers (LESS_EQUAL), %d turns of "
            "%d frames:\n", device_name, sizes[size][0], sizes[size][1], BENCH_LAYERS, BENCH_ROUNDS, BENCH_FRAMES);
        double fastest[6];
        for (uint32_t index = 0u; index < config_count; ++index) {
            BenchConfig *config = &configs[index];
            qsort(config->times, config->sample_count, sizeof(config->times[0]), compare_doubles);
            fastest[index] = config->times[0];
            printf("  %-26s fastest %7.3f ms, median %7.3f ms a frame\n", config->name, config->times[0],
                config->times[config->sample_count / 2u]);
        }
        printf("  per screen of water (the difference over %u): lit %+.3f ms, SURFACE_WATER %+.3f ms",
            BENCH_LAYERS, (fastest[1] - fastest[0]) / BENCH_LAYERS, (fastest[3] - fastest[2]) / BENCH_LAYERS);
        if (config_count == 6u) {
            printf("; without a flow against the baseline shaders: lit %+.3f ms, SURFACE_WATER %+.3f ms",
                (fastest[0] - fastest[4]) / BENCH_LAYERS, (fastest[2] - fastest[5]) / BENCH_LAYERS);
        }
        printf("\n");
        (void)fflush(stdout);
        btbh_gpu_texture_destroy(target);
        if (baseline_target != NULL) {
            btbh_gpu_texture_destroy(baseline_target);
        }
    }
    btbh_gpu_texture_destroy(map);
}

/* ------------------------------------------------------------------------------------------------ main */

static bool shaders_present(const char *directory) {
    ShaderSet set;
    shader_set_in(&set, directory);
    for (int index = 0; index < 11; ++index) {
        FILE *file = fopen(set.paths[index], "rb");
        if (file == NULL) {
            fprintf(stderr, "skipped: no shader %s\n", set.paths[index]);
            return false;
        }
        fclose(file);
    }
    return true;
}

/* Fills `smoke` in place (its table points at its own entries). */
static void open_smoke_window(SmokeWindow *smoke, BTBHGPUDevice *device, const char *title,
    const char *shader_directory) {
    memset(smoke, 0, sizeof(*smoke));
    const BTBHGPUWindowDescriptor descriptor = {
        .title = title,
        .width = 320,
        .height = 180,
        .hidden = 1,
        .high_pixel_density = 0,
    };
    BTBHGPUWindowReport window_report;
    memset(&window_report, 0, sizeof(window_report));
    smoke->window = btbh_gpu_window_create(&descriptor, &window_report);
    assert(smoke->window != NULL);
    assert(btbh_gpu_window_claim(device, smoke->window, &window_report) == BTBH_GPU_OK);
    shader_set_in(&smoke->shaders, shader_directory);
    BTBHGPUTextureReport texture_report;
    memset(&texture_report, 0, sizeof(texture_report));
    smoke->target = btbh_gpu_window_render_target_create(smoke->window, TARGET_SIZE, TARGET_SIZE,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(smoke->target != NULL);
    smoke->albedo = noise_texture(smoke->window, 11u, 110u, 140u, BTBH_GPU_TEXTURE_COLOR_SPACE_SRGB);
    smoke->normal = normal_texture(smoke->window, 12u);
    smoke->shore = shore_texture(smoke->window);
    smoke->detail_albedo = noise_texture(smoke->window, 21u, 150u, 100u, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR);
    smoke->detail_normal = noise_texture(smoke->window, 22u, 100u, 56u, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR);
    smoke->detail_orm = noise_texture(smoke->window, 23u, 150u, 100u, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR);
    memset(&smoke->detail, 0, sizeof(smoke->detail));
    smoke->detail.albedo_texture = smoke->detail_albedo;
    smoke->detail.normal_texture = smoke->detail_normal;
    smoke->detail.orm_texture = smoke->detail_orm;
    smoke->detail.level_tile[0] = smoke->detail.level_tile[1] = 0.7f;
    smoke->detail.wall_tile[0] = smoke->detail.wall_tile[1] = 0.6f;
    {
        uint8_t *layers[4];
        for (uint32_t layer = 0u; layer < 4u; ++layer) {
            layers[layer] = malloc(64u * 64u * 4u);
            assert(layers[layer] != NULL);
            uint32_t state = 100u + layer;
            for (size_t i = 0u; i < 64u * 64u * 4u; ++i) {
                layers[layer][i] = (i % 4u) == 3u ? 255u :
                    (uint8_t)((layer % 2u == 0u ? 100u : 60u) + smoke_random(&state) % 56u);
            }
        }
        smoke->maps = btbh_gpu_window_texture_array_create_rgba8_ex(smoke->window, (const uint8_t *const *)layers, 64u,
            64u, 4u, 1u, BTBH_GPU_TEXTURE_FILTER_TRILINEAR, BTBH_GPU_TEXTURE_WRAP_REPEAT,
            BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR, &texture_report);
        for (uint32_t layer = 0u; layer < 4u; ++layer) {
            free(layers[layer]);
        }
        assert(smoke->maps != NULL);
        for (uint32_t entry = 0u; entry < 2u; ++entry) {
            BTBHGPUSceneWorldDetailTableEntry *e = &smoke->entries[entry];
            memset(e, 0, sizeof(*e));
            e->level_tile[0] = e->level_tile[1] = 0.6f + 0.3f * (float)entry;
            e->wall_tile[0] = e->wall_tile[1] = 0.5f + 0.25f * (float)entry;
            e->normal_layer = (uint8_t)(2u * entry);
            e->orm_layer = (uint8_t)(2u * entry + 1u);
        }
        smoke->table.map_layers = smoke->maps;
        smoke->table.entries = smoke->entries;
        smoke->table.entry_count = 2u;
        smoke->table.seed_component = 4u;
    }
    MeshData data = plane_data();
    smoke->plane = create_mesh(smoke->window, &data);
    mesh_data_free(&data);
    const float centre[3] = { 0.8f, 0.3f, -0.6f };
    const float half[3] = { 0.5f, 0.6f, 0.5f };
    data = box_data(centre, half);
    smoke->box = create_mesh(smoke->window, &data);
    mesh_data_free(&data);
    /* Gentle swells over the plane (u = x / 12 + 1/2), 0.35 world units at most. */
    {
        enum { HEIGHTS = 16 };
        float heights[HEIGHTS * HEIGHTS];
        for (uint32_t row = 0u; row < HEIGHTS; ++row) {
            for (uint32_t column = 0u; column < HEIGHTS; ++column) {
                heights[row * HEIGHTS + column] = 0.5f + 0.5f * sinf(0.9f * (float)column) * cosf(0.7f * (float)row);
            }
        }
        smoke->heights = btbh_gpu_window_heightfield_create(smoke->window, heights, HEIGHTS, HEIGHTS,
            &texture_report);
        assert(smoke->heights != NULL);
        memset(&smoke->lift, 0, sizeof(smoke->lift));
        smoke->lift.heightfield = smoke->heights;
        smoke->lift.world_to_uv[0] = 1.0f / (2.0f * PLANE_HALF);
        smoke->lift.world_to_uv[1] = 1.0f / (2.0f * PLANE_HALF);
        smoke->lift.world_to_uv[2] = 0.5f;
        smoke->lift.world_to_uv[3] = 0.5f;
        smoke->lift.height_scale = 0.35f;
    }
    smoke->copied = btbh_gpu_window_render_target_create(smoke->window, (uint32_t)descriptor.width,
        (uint32_t)descriptor.height, BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(smoke->copied != NULL);
}

static void close_smoke_window(SmokeWindow *smoke) {
    btbh_gpu_texture_destroy(smoke->copied);
    btbh_gpu_texture_destroy(smoke->heights);
    btbh_gpu_custom_mesh_destroy(smoke->plane);
    btbh_gpu_custom_mesh_destroy(smoke->box);
    btbh_gpu_texture_destroy(smoke->maps);
    btbh_gpu_texture_destroy(smoke->detail_orm);
    btbh_gpu_texture_destroy(smoke->detail_normal);
    btbh_gpu_texture_destroy(smoke->detail_albedo);
    btbh_gpu_texture_destroy(smoke->shore);
    btbh_gpu_texture_destroy(smoke->normal);
    btbh_gpu_texture_destroy(smoke->albedo);
    btbh_gpu_texture_destroy(smoke->target);
    btbh_gpu_window_destroy(smoke->window);
    memset(smoke, 0, sizeof(*smoke));
}

int main(void) {
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    if (!shaders_present(BTBH_GPU_SMOKE_SHADER_DIR)) {
        return SMOKE_SKIP;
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
    static SmokeWindow smoke;
    open_smoke_window(&smoke, device, "BTBH water flow smoke", BTBH_GPU_SMOKE_SHADER_DIR);
    const char *baseline_dir = SDL_getenv("BTBH_WATER_FLOW_BASELINE_SHADER_DIR");
    const bool with_baseline = baseline_dir != NULL && baseline_dir[0] != '\0' && shaders_present(baseline_dir);
    static SmokeWindow baseline;
    if (with_baseline) {
        open_smoke_window(&baseline, device, "BTBH water flow smoke (baseline shaders)", baseline_dir);
        printf("baseline shaders: %s\n", baseline_dir);
    } else {
        printf("baseline shaders: none (BTBH_WATER_FLOW_BASELINE_SHADER_DIR compares the frames without a flow)\n");
    }
    /* BTBH_SMOKE_BENCH=flow: the bench alone (a timed run holds the machine's lock only while it measures). */
    const char *bench = SDL_getenv("BTBH_SMOKE_BENCH");
    const bool bench_only = bench != NULL && strcmp(bench, "flow") == 0;
    if (!bench_only) {
        check_gallery(&smoke, with_baseline ? &baseline : NULL);
        check_lean(&smoke);
        check_moving(&smoke);
        check_foam(&smoke);
        check_mask_wrap(&smoke);
        check_glints(&smoke);
        static SmokeWindow other;
        open_smoke_window(&other, device, "BTBH water flow smoke (another window)", BTBH_GPU_SMOKE_SHADER_DIR);
        check_refusals(&smoke, &other);
        close_smoke_window(&other);
        check_views(&smoke);
        static SmokeWindow warm;
        static SmokeWindow fresh;
        open_smoke_window(&warm, device, "BTBH water flow smoke (prewarmed)", BTBH_GPU_SMOKE_SHADER_DIR);
        open_smoke_window(&fresh, device, "BTBH water flow smoke (no twins)", BTBH_GPU_SMOKE_SHADER_DIR);
        check_twins(&smoke, &warm, &fresh);
        close_smoke_window(&fresh);
        close_smoke_window(&warm);
    }
    if (bench_only || (bench != NULL && strcmp(bench, "1") == 0)) {
        bench_flow(&smoke, with_baseline ? &baseline : NULL);
    }
    if (with_baseline) {
        close_smoke_window(&baseline);
    }
    close_smoke_window(&smoke);
    btbh_gpu_device_destroy(device);
    puts("btbh_gpu_water_flow_smoke: passed");
    return 0;
}
