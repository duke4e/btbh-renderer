/* RFC 0016 (0.20.0): the depth prepass (BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS). Hidden windows, a debug device; each
 * frame is copied out of its window and read back.
 *
 * The scene: a city block of kit pieces (Be The Bullet Hell v2's building kit, roughly): walls (a slab with a grid of
 * window frames and sills over its face, the frames reaching into the slab: overdraw inside one mesh) on a world-detail
 * table, over a persistent instance buffer, two floors; their glass 0.0005 in front of the slab, and lit panes 0.002 in
 * front of the glass (transient instances); street plates and bollards lifted by a heightfield (production_model_lift
 * and _detail_table_lift), signs that face the camera (billboards), every cull mode, the cover's bit on some walls with
 * a snow layer on. Those are flagged. Unflagged: the ground (drawn first or last), coplanar LESS_EQUAL decals over a
 * flagged street plate and over the ground, a stencil writer and a box that skips its mark, an alpha-cut box, a
 * dissolving box, a skinned model, a transparent box, a refracting box and a soft particle.
 *
 * Three windows present the same frames (so that FSR 3's, the cascades' and the shadow maps' histories keep step): one
 * without the bit, one without it but with the flaggable batches at LESS_EQUAL (the reference), one with the bit. The
 * flagged frame must be the reference to the byte: the colour, and through the post chains what reads the depth (SSAO,
 * HBAO with contact AO, SSR with surface reflectivity, fog, the distance pass of the soft particle and the refraction, the
 * radiance cascades) and FSR 3 (which reads the depth and the motion vectors). A hole (a pixel where the opaque pass's
 * depth for a flagged surface came out farther than the prepass's) would show what lies behind, where the reference
 * shows the surface; z-fighting between the two passes would show the same way. Against the plain frame the flagged one
 * differs only at exact depth ties, where a flagged surface shows over one drawn before it (as the reference's
 * LESS_EQUAL does): the kit's frames meet their slabs, and the walls the ground, along lines where two surfaces round to
 * the same depth now and then. Those pixels are counted and printed (at most TIE_LIMIT a frame). Byte for byte at:
 * - five post chains (plain; SSAO, SSR, fog, bloom and FXAA; HBAO contact, SMAA, CAS and vignette; the cascades;
 *   lit volumes with height fog and two distortion sources, with bloom), each submitted and with the opaque sort (FRONT_TO_BACK_LESS_EQUAL, so that the reference's batches move as the
 *   flagged ones do), the ground first and last;
 * - FSR 3 from half the size over five frames (the jitter, a history) and FSR 1 from three quarters;
 * - two views split down the middle, each with its own camera, visibility (a flagged batch hidden in one, another in
 *   the other) and, in one frame, the second view's own sun map; and one view through present_views;
 * - a render into a target, and a target view with a rect (the prepass's draws scissored).
 * The reports: primitive_draw_count as without the bit, draw_call_count that plus the prepass's draws (each view's
 * visible flagged geometries), equal without the bit; the telemetry's prepass_run_draw_count above 0 with runs, 0
 * without (BTBH_GPU_SCENE_RUNS=0, the same bytes).
 *
 * Exact ties (check_ties): two flagged copies of a surface show the second; an unflagged surface under a flagged copy
 * drawn after it shows the flagged one; a flagged surface keeps a LESS copy drawn after it out, and a coplanar
 * LESS_EQUAL decal drawn after it shows (the last two as without the bit). Each against a render of the surface that
 * should show, alone.
 *
 * The stencil (check_stencil): a stencil writer drawn before a flagged wall that hides it marks nothing (the frame is
 * the one without the writer), where without the bit it marks its shape: the opaque pass tests against the prepass's
 * depth (RFC 0016 decision 7).
 *
 * The hole finder (check_hole_finder): BTBH_DEBUG_PREPASS=1 turns only the sky magenta in the city (no hole) and changes
 * nothing without a prepass. A flagged plate with an instance alpha below 0, which the scene shader would discard, is
 * kept (the opaque pass's cut-off for it is -FLT_MAX): no magenta, drawn as the unflagged plate with alpha 0.
 *
 * The finders against a mismatch (check_finders): BTBH_DEBUG_PREPASS=2 (the erosion finder: prepassed batches drawn
 * with depth writes) is the normal frame to the byte, the ground first and last. With the prepass's view moved by a
 * fraction of a pixel (btbh_gpu_scene_set_prepass_test_offset, test-only: the two passes disagree as on a driver that
 * doesn't hold the position invariant), BTBH_DEBUG_PREPASS=1 shows holes magenta inside the city, and the
 * BTBH_DEBUG_PREPASS=2 frame differs from the normal one where a farther surface drawn later shows through a flagged
 * piece's edge (erosion).
 *
 * BTBH_GPU_SCENE_PREPASS=0 (check_switch): with the bits on, the frames, the reports and the telemetry are the plain
 * window's, byte for byte, and no prepass pipeline is made.
 *
 * Refusals (check_refusals): every batch the prepass can't draw fails the present with BTBH_GPU_INVALID_ARGUMENT naming
 * the batch and "flags2 DEPTH_PREPASS" (transparent, refracting, LESS_EQUAL, a stencil writer, alpha_cutoff, DISSOLVE,
 * SHATTER, a skinned model, dug_by), with BTBH_GPU_SCENE_PREPASS=0 too, and leaves no frame waiting; the next present
 * draws. Since 0.21.0 the prewarm of the same batches passes (the bit dropped; 0.20.0 refused it too).
 *
 * Prewarm (check_prewarm): in fresh windows, with the lazy creation log on: a present of the flagged scene without a
 * prewarm makes the prepass's pipelines (vs=production_model*.vert fs=production_shadow_fast.frag, one for each vertex
 * shader and cull mode the flagged batches use: 6) and the flagged batches' opaque ones, LESS_EQUAL without depth writes
 * (7); after btbh_gpu_window_scene_prewarm with the same batches (and
 * _prewarm_views for the split) a present makes no shader and no pipeline, and a second prewarm makes nothing.
 *
 * 0.21.0's prewarm options:
 * - check_prewarm_dropped: a prewarm (and _prewarm_render_to_target) of a scene with the bit on every batch the prepass
 *   can't draw passes and prewarms them unflagged: a prewarm of the scene without those bits then makes nothing, and so
 *   does its present (or render); the flagged present is still refused.
 * - check_prewarm_both: BTBH_GPU_SCENE_PREWARM_PREPASS_BOTH_VARIANTS in the post's prewarm_flags makes, beside the
 *   prepass's pipelines, exactly what a prewarm of the unflagged scene adds after the flagged one; after one prewarm of
 *   the flagged scene with it (and through _prewarm_render_to_target), presents (renders) of the flagged scene, the
 *   unflagged one and one drawing the walls both ways make no shader and no pipeline. An unknown prewarm bit is
 *   refused.
 * - check_presents_ignore_prewarm_flags: a present (plain, and with the SSAO and SSR) and a render into a target with
 *   every prewarm bit set are the frames without, to the byte.
 *
 * BTBH_GPU_SCENE_RUNS=verify (CTest's btbh_gpu_scene_prepass_smoke_runs_verify): the prepass's runs are checked as the
 * other passes' (btbh_gpu_smoke_runs_verify.h). BTBH_PREPASS_SMOKE_COST_LOG=1 (CTest's
 * btbh_gpu_scene_prepass_smoke_cost_log): only the cost log's check: the core's BTBH_GPU_COST lines, redirected to a
 * file, carry prepass_ms on split frames and prepass_tris and prepass_draws, and a frame without a flagged batch
 * carries none of them. Since 0.21.0 also the split frames' ssr group: ssr_ms beside ssao_ms with the SSAO and SSR
 * (full and half resolution, one view and two), with the contact HBAO and SSR (full and half resolution) and with
 * KEEP_HBAO's contact HBAO under the additive cascades and SSR; none without SSR; the pass frames' ao and ssr steps on
 * every pass line. Since 0.29.0 every time on every frame and pass frame line is a number at least 0 (and at most the
 * line's gpu_ms, but a pass frame's floor_ms), or n/a on a pass frame's line (a step or prepass_ms the GPU couldn't time:
 * as many as there are, on a quiet GPU or a shared one); a negative, NaN, infinite or unreadable time fails, after the
 * lines are counted (printed: the pass frames' lines, those with a time n/a, those with an impossible one), and the log
 * stays beside the smoke.
 *
 * BTBH_PREPASS_SMOKE_DUMP=<dir> writes the frames. It needs a GPU and the production shaders; with no device it is
 * skipped (77). */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_internal.h"
#include "btbh_gpu_package_internal.h"
#include "btbh_gpu_smoke_runs_verify.h"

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

#if !defined(BTBH_GPU_SCENE_HAS_DEPTH_PREPASS)
#error "BTBH_GPU_SCENE_HAS_DEPTH_PREPASS"
#endif

#define SMOKE_SKIP 77
#define WIDTH 320u
#define HEIGHT 180u
#define TARGET_SIZE 192u
#define FLOATS 24u
#define PIECES 4u
#define LOTS 16u
#define FLOORS 2u
#define CITY_INSTANCES (PIECES * (LOTS / PIECES) * FLOORS)
#define STREET_PLATES 8u
#define MAX_INSTANCES 160u
#define MAX_BATCHES 96u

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
static char canvas_paths[3][1024];

static bool load_shader_paths(void) {
    static const char *const canvas_names[3] = {
        "production_canvas.vert", "production_canvas.frag", "production_canvas_textured.frag"
    };
    for (int index = 0; index < 3; ++index) {
        (void)snprintf(canvas_paths[index], sizeof(canvas_paths[index]), "%s/%s%s", BTBH_GPU_SMOKE_SHADER_DIR,
            canvas_names[index], SMOKE_SHADER_EXTENSION);
    }
    for (int index = 0; index < 11; ++index) {
        (void)snprintf(shader_paths[index], sizeof(shader_paths[index]), "%s/%s%s", BTBH_GPU_SMOKE_SHADER_DIR,
            shader_names[index], SMOKE_SHADER_EXTENSION);
        SDL_IOStream *file = SDL_IOFromFile(shader_paths[index], "rb");
        if (file == NULL) {
            fprintf(stderr, "skipped: no shader %s\n", shader_paths[index]);
            return false;
        }
        SDL_CloseIO(file);
    }
    return true;
}

#define SHADER_ARGUMENTS \
    shader_paths[0], shader_paths[1], shader_paths[2], shader_paths[3], shader_paths[4], shader_paths[5], \
    shader_paths[6], shader_paths[7], shader_paths[8], shader_paths[9], shader_paths[10], SMOKE_SHADER_FORMAT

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

#define CAMERA_NEAR 0.1f
#define CAMERA_FAR 40.0f
#define CAMERA_FOV 0.9f

/* extent > 0: an orthographic light (half extent `extent`); else a perspective camera. */
static SmokeCamera look_at(const float eye[3], const float centre[3], float aspect, float near_plane, float far_plane,
    float extent) {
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
    float projection[16];
    if (extent > 0.0f) {
        const float rcp = 1.0f / extent;
        const float range = 1.0f / (near_plane - far_plane);
        const float orthographic[16] = {
            rcp, 0.0f, 0.0f, 0.0f,
            0.0f, rcp, 0.0f, 0.0f,
            0.0f, 0.0f, range, 0.0f,
            0.0f, 0.0f, range * near_plane, 1.0f,
        };
        memcpy(projection, orthographic, sizeof(projection));
    } else {
        const float h = 1.0f / tanf(0.5f * CAMERA_FOV);
        const float r = far_plane / (near_plane - far_plane);
        const float perspective[16] = {
            h / aspect, 0.0f, 0.0f, 0.0f,
            0.0f, h, 0.0f, 0.0f,
            0.0f, 0.0f, r, -1.0f,
            0.0f, 0.0f, r * near_plane, 0.0f,
        };
        memcpy(projection, perspective, sizeof(projection));
    }
    multiply(projection, view, camera.view_projection);
    memcpy(camera.right, side, sizeof(side));
    memcpy(camera.up, up, sizeof(up));
    memcpy(camera.position, eye, sizeof(camera.position));
    return camera;
}

/* The city's camera: v2's, looking down at about 45 degrees, turned by `angle` round the block. */
static SmokeCamera city_camera(float angle, float aspect) {
    const float eye[3] = { 4.6f * sinf(angle), 4.2f, 4.6f * cosf(angle) };
    const float centre[3] = { 0.0f, 0.2f, 0.3f };
    return look_at(eye, centre, aspect, CAMERA_NEAR, CAMERA_FAR, 0.0f);
}

static uint32_t smoke_random(uint32_t *state) {
    *state = *state * 1664525u + 1013904223u;
    return *state >> 8u;
}

/* An axis-aligned box (centre, half sizes): 24 vertices and 36 indices, its outsides front faces; joints.x (the
   table's entry) is `entry`, the vertex colour a shade of `shade`. */
static void add_box(float *vertices, uint32_t *vertex_count, uint32_t *indices, uint32_t *index_count,
    const float centre[3], const float half[3], float entry, float shade) {
    static const float faces[6][3] = {
        { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 },
    };
    for (uint32_t face = 0u; face < 6u; ++face) {
        const float *n = faces[face];
        const float u[3] = { n[1], n[2], n[0] };
        float v[3];
        cross3(n, u, v);
        const uint32_t base = *vertex_count;
        for (uint32_t corner = 0u; corner < 4u; ++corner) {
            const float su = (corner == 1u || corner == 2u) ? 1.0f : -1.0f;
            const float sv = corner >= 2u ? 1.0f : -1.0f;
            float *vertex = &vertices[(size_t)(*vertex_count) * FLOATS];
            memset(vertex, 0, FLOATS * sizeof(float));
            for (int axis = 0; axis < 3; ++axis) {
                vertex[axis] = centre[axis] + half[axis] * (n[axis] + su * u[axis] + sv * v[axis]);
                vertex[3 + axis] = n[axis];
                vertex[8 + axis] = u[axis];
            }
            vertex[6] = 0.5f * su + 0.5f;
            vertex[7] = 0.5f * sv + 0.5f;
            vertex[11] = 1.0f;
            vertex[12] = shade;
            vertex[13] = shade;
            vertex[14] = 0.9f * shade + 0.1f;
            vertex[15] = 1.0f;
            vertex[16] = entry;
            vertex[20] = 1.0f;
            *vertex_count += 1u;
        }
        const uint32_t wound[6] = { base, base + 2u, base + 1u, base, base + 3u, base + 2u };
        memcpy(&indices[*index_count], wound, sizeof(wound));
        *index_count += 6u;
    }
}

/* A kit piece's three meshes. The wall: a slab (x +-0.4, y 0..1, z +-0.3) and, on its +z face, a grid of windows, each a
   frame of four bars reaching 0.02 into the slab and 0.03 out of it, and a sill under it; entries 0 and 1 for the slab
   and the frames, 255 (no detail) for the sills. The glass: a pane in each window, 0.0005 in front of the slab. The lit
   panes: every other window's, 0.002 in front of the glass. Piece p has 2 + p % 2 columns and 2 + p / 2 rows. */
#define PIECE_MAX_BOXES 64u
typedef struct MeshData {
    float vertices[PIECE_MAX_BOXES * 24u * FLOATS];
    uint32_t indices[PIECE_MAX_BOXES * 36u];
    uint32_t vertex_count;
    uint32_t index_count;
} MeshData;

typedef enum PiecePart { PART_WALL = 0, PART_GLASS = 1, PART_LIT = 2 } PiecePart;

static void piece_data(uint32_t piece, PiecePart part, MeshData *data) {
    memset(data, 0, sizeof(*data));
    const uint32_t columns = 2u + piece % 2u;
    const uint32_t rows = 2u + piece / 2u;
    if (part == PART_WALL) {
        const float centre[3] = { 0.0f, 0.5f, 0.0f };
        const float half[3] = { 0.4f, 0.5f, 0.3f };
        add_box(data->vertices, &data->vertex_count, data->indices, &data->index_count, centre, half, 0.0f, 0.8f);
    }
    const float cell_width = 0.7f / (float)columns;
    const float cell_height = 0.84f / (float)rows;
    for (uint32_t row = 0u; row < rows; ++row) {
        for (uint32_t column = 0u; column < columns; ++column) {
            const float x = -0.35f + cell_width * ((float)column + 0.5f);
            const float y = 0.1f + cell_height * ((float)row + 0.5f);
            const float pane_half[2] = { 0.36f * cell_width, 0.34f * cell_height };
            if (part == PART_GLASS || (part == PART_LIT && (row + column) % 2u == 0u)) {
                const float z = part == PART_GLASS ? 0.3005f : 0.3025f;
                const float centre[3] = { x, y, z };
                const float half[3] = { pane_half[0], pane_half[1], 0.0002f };
                add_box(data->vertices, &data->vertex_count, data->indices, &data->index_count, centre, half, 0.0f,
                    1.0f);
                continue;
            }
            if (part != PART_WALL) {
                continue;
            }
            const float bar = 0.025f;
            const float bars[4][4] = {
                { x, y + pane_half[1] + bar, pane_half[0] + 2.0f * bar, bar },
                { x, y - pane_half[1] - bar, pane_half[0] + 2.0f * bar, bar },
                { x - pane_half[0] - bar, y, bar, pane_half[1] },
                { x + pane_half[0] + bar, y, bar, pane_half[1] },
            };
            for (uint32_t index = 0u; index < 4u; ++index) {
                const float centre[3] = { bars[index][0], bars[index][1], 0.305f };
                const float half[3] = { bars[index][2], bars[index][3], 0.025f };
                add_box(data->vertices, &data->vertex_count, data->indices, &data->index_count, centre, half,
                    (float)((row + column + index) % 2u), 0.6f);
            }
            const float sill_centre[3] = { x, y - pane_half[1] - 3.0f * bar, 0.33f };
            const float sill_half[3] = { pane_half[0] + 3.0f * bar, 0.4f * bar, 0.05f };
            add_box(data->vertices, &data->vertex_count, data->indices, &data->index_count, sill_centre, sill_half,
                255.0f, 0.5f);
        }
    }
    assert(data->vertex_count <= PIECE_MAX_BOXES * 24u);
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

static uint8_t *noise_pixels(uint32_t size, uint32_t seed, uint8_t low, uint8_t span) {
    uint8_t *pixels = malloc((size_t)size * size * 4u);
    assert(pixels != NULL);
    uint32_t state = seed;
    for (size_t i = 0u; i < (size_t)size * size * 4u; ++i) {
        pixels[i] = (i % 4u) == 3u ? 255u : (uint8_t)(low + smoke_random(&state) % span);
    }
    return pixels;
}

static BTBHGPUTexture *noise_texture(BTBHGPUWindow *window, uint32_t seed, uint8_t low, uint8_t span,
    BTBHGPUTextureColorSpace color_space) {
    uint8_t *pixels = noise_pixels(64u, seed, low, span);
    BTBHGPUTextureReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUTexture *texture = btbh_gpu_window_texture_create_rgba8_ex(window, pixels, 64u, 64u, 1u,
        BTBH_GPU_TEXTURE_FILTER_TRILINEAR, BTBH_GPU_TEXTURE_WRAP_REPEAT, color_space, &report);
    free(pixels);
    assert(texture != NULL);
    return texture;
}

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

static uint32_t differing_pixels(const uint8_t *a, const uint8_t *b, uint32_t count) {
    uint32_t differing = 0u;
    for (uint32_t index = 0u; index < count; ++index) {
        differing += memcmp(a + index * 4u, b + index * 4u, 4u) != 0 ? 1u : 0u;
    }
    return differing;
}

/* The largest difference between two pixels' channels. */
static int level_difference(const uint8_t *a, const uint8_t *b) {
    int largest = 0;
    for (uint32_t channel = 0u; channel < 4u; ++channel) {
        const int difference = abs((int)a[channel] - (int)b[channel]);
        largest = difference > largest ? difference : largest;
    }
    return largest;
}

/* The output pass's dither of a flat colour, in levels. */
#define DITHER 2

static uint32_t pixels_not(const uint8_t *pixels, uint32_t count, const uint8_t *other) {
    return differing_pixels(pixels, other, count);
}

static void dump(const char *name, const uint8_t *pixels, uint32_t width, uint32_t height) {
    const char *directory = SDL_getenv("BTBH_PREPASS_SMOKE_DUMP");
    if (directory == NULL) {
        return;
    }
    char path[1200];
    (void)snprintf(path, sizeof(path), "%s/prepass-%s.png", directory, name);
    (void)btbh_gpu_write_png_rgba8(path, width, height, pixels);
}

static void set_env(const char *name, const char *value) {
    if (value == NULL) {
        (void)SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), name);
    } else {
        (void)SDL_SetEnvironmentVariable(SDL_GetEnvironment(), name, value, true);
    }
}

/* Started with BTBH_GPU_SCENE_RUNS=verify: runs on is that mode. */
static bool runs_verify;

static void set_runs(bool enabled) {
    set_env("BTBH_GPU_SCENE_RUNS", enabled ? (runs_verify ? "verify" : NULL) : "0");
}

/* ------------------------------------------------------------------------------------------------- the windows */

typedef struct SmokeWindow {
    BTBHGPUWindow *window;
    bool volumes_set;                 /* CHAIN_VOLUMES' setting is the window's */
    BTBHGPUTexture *frame;            /* the window's frame, copied out */
    BTBHGPUTexture *target;           /* the renders into a target */
    BTBHGPUTexture *albedo;
    BTBHGPUTexture *normal;
    BTBHGPUTexture *orm;
    BTBHGPUTexture *maps;
    BTBHGPUSceneWorldDetailTableEntry entries[2];
    BTBHGPUSceneWorldDetailTable table;
    BTBHGPUTexture *heightfield;
    BTBHGPUSceneHeightLift lift;
    BTBHGPUCustomMesh *pieces[PIECES][3];
    BTBHGPUCustomMesh *cube;
    BTBHGPUCustomMesh *plate;         /* an upward quad at y = 0, 1 x 1 */
    BTBHGPUInstanceBuffer *city;      /* the walls' instances, piece after piece */
    BTBHGPUModel *skinned;
    BTBHGPUAnimationLibrary *animation;
} SmokeWindow;

/* Instance `index` of the city (both floors of 16 lots on a 4 x 4 grid, piece after piece). */
static void city_instance(uint32_t index, float out[FLOATS]) {
    const uint32_t piece = index / ((LOTS / PIECES) * FLOORS);
    const uint32_t within = index % ((LOTS / PIECES) * FLOORS);
    const uint32_t lot = piece + PIECES * (within / FLOORS);
    const uint32_t floor_index = within % FLOORS;
    const float x = -1.35f + 0.9f * (float)(lot % 4u);
    const float z = -1.35f + 0.9f * (float)(lot / 4u);
    const float scale = 0.42f;
    const float yaw = 1.5707964f * (float)((lot * 3u + floor_index) % 4u);
    memset(out, 0, FLOATS * sizeof(float));
    out[0] = scale * cosf(yaw);
    out[2] = -scale * sinf(yaw);
    out[5] = scale;
    out[8] = scale * sinf(yaw);
    out[10] = scale * cosf(yaw);
    out[12] = x;
    out[13] = scale * (float)floor_index;
    out[14] = z;
    out[15] = 1.0f;
    out[16] = 0.85f + 0.05f * (float)(lot % 3u);
    out[17] = 0.85f;
    out[18] = 0.8f + 0.06f * (float)(lot % 4u);
    out[19] = 1.0f;
    out[23] = (float)(lot * 7u + floor_index);
}

/* (Filled in place: the table points at the window's own entries.) */
static void open_window(SmokeWindow *out, BTBHGPUDevice *device, const char *title) {
    SmokeWindow smoke;
    memset(&smoke, 0, sizeof(smoke));
    const BTBHGPUWindowDescriptor descriptor = {
        .title = title,
        .width = WIDTH,
        .height = HEIGHT,
        .hidden = 1,
        .high_pixel_density = 0,
    };
    BTBHGPUWindowReport window_report;
    memset(&window_report, 0, sizeof(window_report));
    smoke.window = btbh_gpu_window_create(&descriptor, &window_report);
    assert(smoke.window != NULL);
    assert(btbh_gpu_window_claim(device, smoke.window, &window_report) == BTBH_GPU_OK);
    BTBHGPUTextureReport texture_report;
    memset(&texture_report, 0, sizeof(texture_report));
    smoke.frame = btbh_gpu_window_render_target_create(smoke.window, WIDTH, HEIGHT, BTBH_GPU_TEXTURE_FILTER_LINEAR,
        &texture_report);
    assert(smoke.frame != NULL);
    smoke.target = btbh_gpu_window_render_target_create(smoke.window, TARGET_SIZE, TARGET_SIZE,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(smoke.target != NULL);
    smoke.albedo = noise_texture(smoke.window, 11u, 150u, 100u, BTBH_GPU_TEXTURE_COLOR_SPACE_SRGB);
    smoke.normal = noise_texture(smoke.window, 12u, 110u, 36u, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR);
    smoke.orm = noise_texture(smoke.window, 13u, 120u, 120u, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR);
    {
        uint8_t *layers[4];
        for (uint32_t layer = 0u; layer < 4u; ++layer) {
            layers[layer] = noise_pixels(64u, 100u + layer, layer % 2u == 0u ? 100u : 60u, 56u);
        }
        smoke.maps = btbh_gpu_window_texture_array_create_rgba8_ex(smoke.window, (const uint8_t *const *)layers, 64u,
            64u, 4u, 1u, BTBH_GPU_TEXTURE_FILTER_TRILINEAR, BTBH_GPU_TEXTURE_WRAP_REPEAT,
            BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR, &texture_report);
        for (uint32_t layer = 0u; layer < 4u; ++layer) {
            free(layers[layer]);
        }
        assert(smoke.maps != NULL);
        for (uint32_t entry = 0u; entry < 2u; ++entry) {
            BTBHGPUSceneWorldDetailTableEntry *e = &smoke.entries[entry];
            memset(e, 0, sizeof(*e));
            e->level_tile[0] = e->level_tile[1] = 0.6f + 0.3f * (float)entry;
            e->wall_tile[0] = e->wall_tile[1] = 0.5f + 0.25f * (float)entry;
            e->normal_layer = (uint8_t)(2u * entry);
            e->orm_layer = (uint8_t)(2u * entry + 1u);
        }
        smoke.table.map_layers = smoke.maps;
        smoke.table.entries = smoke.entries;
        smoke.table.entry_count = 2u;
        smoke.table.seed_component = 3u;
    }
    {
        float heights[16u * 16u];
        for (uint32_t z = 0u; z < 16u; ++z) {
            for (uint32_t x = 0u; x < 16u; ++x) {
                heights[z * 16u + x] = 0.12f * sinf(0.9f * (float)x) * cosf(0.7f * (float)z) + 0.12f;
            }
        }
        smoke.heightfield = btbh_gpu_window_heightfield_create(smoke.window, heights, 16u, 16u, &texture_report);
        assert(smoke.heightfield != NULL);
        smoke.lift.heightfield = smoke.heightfield;
        smoke.lift.world_to_uv[0] = 1.0f / 8.0f;
        smoke.lift.world_to_uv[1] = 1.0f / 8.0f;
        smoke.lift.world_to_uv[2] = 0.5f;
        smoke.lift.world_to_uv[3] = 0.5f;
        smoke.lift.height_scale = 1.0f;
        smoke.lift.height_offset = 0.01f;
    }
    static MeshData data;
    for (uint32_t piece = 0u; piece < PIECES; ++piece) {
        for (uint32_t part = 0u; part < 3u; ++part) {
            piece_data(piece, (PiecePart)part, &data);
            smoke.pieces[piece][part] = create_mesh(smoke.window, &data);
        }
    }
    {
        memset(&data, 0, sizeof(data));
        const float centre[3] = { 0.0f, 0.0f, 0.0f };
        const float half[3] = { 0.5f, 0.5f, 0.5f };
        add_box(data.vertices, &data.vertex_count, data.indices, &data.index_count, centre, half, 0.0f, 1.0f);
        smoke.cube = create_mesh(smoke.window, &data);
        /* The plate: the cube's top face at y = 0, subdivided 4 x 4 (so that the lift bends it). */
        MeshData plate;
        memset(&plate, 0, sizeof(plate));
        for (uint32_t z = 0u; z <= 4u; ++z) {
            for (uint32_t x = 0u; x <= 4u; ++x) {
                float *v = &plate.vertices[(size_t)plate.vertex_count * FLOATS];
                memset(v, 0, FLOATS * sizeof(float));
                v[0] = -0.5f + 0.25f * (float)x;
                v[2] = -0.5f + 0.25f * (float)z;
                v[4] = 1.0f;
                v[6] = 0.25f * (float)x;
                v[7] = 0.25f * (float)z;
                v[8] = 1.0f;
                v[11] = 1.0f;
                v[12] = v[13] = v[14] = v[15] = 1.0f;
                v[20] = 1.0f;
                plate.vertex_count += 1u;
            }
        }
        for (uint32_t z = 0u; z < 4u; ++z) {
            for (uint32_t x = 0u; x < 4u; ++x) {
                const uint32_t a = z * 5u + x;
                /* (Wound as add_box winds the cube's top: its front faces up.) */
                const uint32_t quad[6] = { a, a + 1u, a + 5u, a + 1u, a + 6u, a + 5u };
                memcpy(&plate.indices[plate.index_count], quad, sizeof(quad));
                plate.index_count += 6u;
            }
        }
        smoke.plate = create_mesh(smoke.window, &plate);
    }
    BTBHGPUInstanceBufferReport buffer_report;
    memset(&buffer_report, 0, sizeof(buffer_report));
    smoke.city = btbh_gpu_window_instance_buffer_create(smoke.window, CITY_INSTANCES, FLOATS * (uint32_t)sizeof(float),
        &buffer_report);
    assert(smoke.city != NULL);
    {
        float instances[CITY_INSTANCES][FLOATS];
        for (uint32_t index = 0u; index < CITY_INSTANCES; ++index) {
            city_instance(index, instances[index]);
        }
        assert(btbh_gpu_instance_buffer_upload(smoke.city, 0u, instances, (uint32_t)sizeof(instances),
            &buffer_report) == BTBH_GPU_OK);
    }
    BTBHGPUModelReport model_report;
    memset(&model_report, 0, sizeof(model_report));
    smoke.skinned = btbh_gpu_window_model_load(smoke.window, BTBH_GPU_SMOKE_FIXTURE_DIR "/skinned-quad.gltf",
        &model_report);
    assert(smoke.skinned != NULL);
    BTBHGPUAnimationLibraryReport animation_report;
    memset(&animation_report, 0, sizeof(animation_report));
    smoke.animation = btbh_gpu_animation_library_load(BTBH_GPU_SMOKE_FIXTURE_DIR "/skinned-quad.gltf",
        &animation_report);
    assert(smoke.animation != NULL);
    /* A snow layer on (the covered walls draw with the cover variant, at LESS_EQUAL when flagged). */
    BTBHGPUSceneCover cover;
    memset(&cover, 0, sizeof(cover));
    cover.layers[0].color[0] = 0.92f;
    cover.layers[0].color[1] = 0.94f;
    cover.layers[0].color[2] = 0.97f;
    cover.layers[0].amount = 0.7f;
    cover.layers[0].noise_scale = 3.0f;
    cover.layers[0].bump = 0.4f;
    cover.layers[0].pattern = (uint8_t)BTBH_GPU_SCENE_COVER_SNOW;
    BTBHGPUSceneReport cover_report;
    assert(btbh_gpu_window_scene_set_cover(smoke.window, &cover, &cover_report) == BTBH_GPU_OK);
    *out = smoke;
    out->table.entries = out->entries;
}

static void close_window(SmokeWindow *smoke) {
    for (uint32_t piece = 0u; piece < PIECES; ++piece) {
        for (uint32_t part = 0u; part < 3u; ++part) {
            btbh_gpu_custom_mesh_destroy(smoke->pieces[piece][part]);
        }
    }
    btbh_gpu_custom_mesh_destroy(smoke->cube);
    btbh_gpu_custom_mesh_destroy(smoke->plate);
    btbh_gpu_instance_buffer_destroy(smoke->city);
    btbh_gpu_model_destroy(smoke->skinned);
    btbh_gpu_animation_library_destroy(smoke->animation);
    btbh_gpu_texture_destroy(smoke->heightfield);
    btbh_gpu_texture_destroy(smoke->maps);
    btbh_gpu_texture_destroy(smoke->orm);
    btbh_gpu_texture_destroy(smoke->normal);
    btbh_gpu_texture_destroy(smoke->albedo);
    btbh_gpu_texture_destroy(smoke->target);
    btbh_gpu_texture_destroy(smoke->frame);
    btbh_gpu_window_destroy(smoke->window);
    memset(smoke, 0, sizeof(*smoke));
}

/* ------------------------------------------------------------------------------------------------- the scene */

enum {
    CHAIN_PLAIN = 0,
    CHAIN_SSAO_SSR = 1,     /* SSAO, SSR with surface reflectivity and facing hits, fog, bloom, FXAA */
    CHAIN_HBAO = 2,         /* HBAO with contact AO, SMAA high, CAS, vignette */
    CHAIN_CASCADES = 3,     /* the radiance cascades (Low), SSAO */
    CHAIN_VOLUMES = 4,      /* lit volumes (height fog and a global medium, Low) and two distortion sources, bloom */
    CHAIN_COUNT = 5
};

typedef struct Scene {
    float instances[MAX_INSTANCES][FLOATS];
    uint32_t instance_count;
    BTBHGPUSceneGeometryBatch batches[MAX_BATCHES];
    bool flaggable[MAX_BATCHES];
    uint32_t batch_count;
    /* A few batches by name, for the views' visibility and the refusals. */
    uint32_t wall_batch;
    uint32_t billboard_batch;
    uint32_t street_batch;
    uint32_t transparent_batch;
    uint32_t refract_batch;
    uint32_t stencil_batch;
    uint32_t alpha_cut_batch;
    uint32_t dissolve_batch;
    uint32_t skinned_batch;
    uint32_t decal_batch;
    BTBHGPUSceneLighting lighting;
    BTBHGPUScenePost post;
} Scene;

typedef struct SceneOptions {
    uint32_t chain;
    bool sorted;
    bool ground_first;
    bool prepass;             /* the bit on every flaggable batch */
    bool less_equal;          /* the reference: no bit, every flaggable batch at LESS_EQUAL */
    bool neighbours;          /* the walls' second halves never flagged: each is the unflagged neighbour of its first
                                 half, identical but for its instances */
    uint8_t upscale_mode;
    float render_scale;       /* of the window's size */
    uint8_t prewarm_flags;    /* the post's (0.21.0: the prewarms' options, which presents ignore) */
} SceneOptions;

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
    batch.roughness = 0.6f;
    batch.occlusion = 1.0f;
    batch.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS;
    batch.cull_mode = BTBH_GPU_SCENE_CULL_BACK;
    batch.stencil_pass = BTBH_GPU_SCENE_STENCIL_REPLACE;
    batch.spot_shadow_visible = 1u;
    return batch;
}

static uint32_t add_instance(Scene *scene, float x, float y, float z, float sx, float sy, float sz, float yaw,
    const float colour[4]) {
    assert(scene->instance_count < MAX_INSTANCES);
    const uint32_t index = scene->instance_count++;
    float *out = scene->instances[index];
    memset(out, 0, FLOATS * sizeof(float));
    out[0] = sx * cosf(yaw);
    out[2] = -sx * sinf(yaw);
    out[5] = sy;
    out[8] = sz * sinf(yaw);
    out[10] = sz * cosf(yaw);
    out[12] = x;
    out[13] = y;
    out[14] = z;
    out[15] = 1.0f;
    memcpy(&out[16], colour, 4u * sizeof(float));
    out[23] = (float)index;
    return index;
}

static uint32_t add_batch(Scene *scene, BTBHGPUSceneGeometryBatch batch, bool flaggable) {
    assert(scene->batch_count < MAX_BATCHES);
    const uint32_t index = scene->batch_count++;
    scene->batches[index] = batch;
    scene->flaggable[index] = flaggable;
    return index;
}

static BTBHGPUSceneLighting scene_lighting(void) {
    BTBHGPUSceneLighting lighting;
    memset(&lighting, 0, sizeof(lighting));
    lighting.ambient_red = 0.8f;
    lighting.ambient_green = 0.85f;
    lighting.ambient_blue = 1.0f;
    lighting.ambient_energy = 0.4f;
    float sun[3] = { 4.0f, 10.0f, 3.0f };
    lighting.directional_energy = 1.6f;
    lighting.directional_red = 1.0f;
    lighting.directional_green = 0.95f;
    lighting.directional_blue = 0.9f;
    const float centre[3] = { 0.0f, 0.0f, 0.0f };
    const SmokeCamera light = look_at(sun, centre, 1.0f, 1.0f, 30.0f, 3.5f);
    memcpy(lighting.directional_shadow_view_projection, light.view_projection,
        sizeof(lighting.directional_shadow_view_projection));
    normalize3(sun);
    lighting.directional_x = -sun[0];
    lighting.directional_y = -sun[1];
    lighting.directional_z = -sun[2];
    lighting.directional_shadow_enabled = 1u;
    lighting.directional_shadow_softness = 1.0f;
    lighting.directional_shadow_filter = BTBH_GPU_SCENE_SHADOW_FILTER_SOFT;
    lighting.spot_range = 8.0f;
    lighting.spot_falloff = 1.0f;
    lighting.spot_inner_cutoff = 1.0f;
    lighting.lamp_count = 2u;
    lighting.lamp_core_radius = 0.2f;
    for (uint32_t lamp = 0u; lamp < 2u; ++lamp) {
        lighting.lamp_position_reach[lamp][0] = -1.0f + 2.0f * (float)lamp;
        lighting.lamp_position_reach[lamp][1] = 0.8f;
        lighting.lamp_position_reach[lamp][2] = 1.9f;
        lighting.lamp_position_reach[lamp][3] = 2.5f;
        lighting.lamp_color_energy[lamp][0] = 1.0f;
        lighting.lamp_color_energy[lamp][1] = 0.8f;
        lighting.lamp_color_energy[lamp][2] = 0.6f;
        lighting.lamp_color_energy[lamp][3] = 0.6f;
    }
    return lighting;
}

static const BTBHGPUSceneRadianceEmitter *cascades_emitter(void) {
    static BTBHGPUSceneRadianceEmitter emitter;
    memset(&emitter, 0, sizeof(emitter));
    emitter.stable_id = 1u;
    emitter.position_x = 0.4f;
    emitter.position_y = 0.6f;
    emitter.position_z = 1.6f;
    emitter.radius = 0.6f;
    emitter.height = 0.5f;
    emitter.red = 1.0f;
    emitter.green = 0.6f;
    emitter.blue = 0.3f;
    emitter.energy = 4.0f;
    emitter.direction_z = 1.0f;
    emitter.inner_cutoff = -1.0f;
    emitter.outer_cutoff = -2.0f;
    emitter.shape = BTBH_GPU_SCENE_RADIANCE_EMITTER_DISK;
    emitter.light_class = BTBH_GPU_SCENE_RADIANCE_EMITTER_CLASS_TRANSIENT;
    return &emitter;
}

static BTBHGPUScenePost scene_post(const SceneOptions *options) {
    BTBHGPUScenePost post;
    memset(&post, 0, sizeof(post));
    post.tonemap_white = 1.0f;
    post.exposure = 1.0f;
    post.contrast = 1.0f;
    post.saturation = 1.0f;
    post.blur_curve = 1.0f;
    post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_ACES;
    post.upscale_mode = options->upscale_mode;
    /* (FRONT_TO_BACK_LESS_EQUAL: the reference's LESS_EQUAL batches move as the flagged frame's LESS ones do.) */
    post.opaque_sort = options->sorted ? (uint8_t)BTBH_GPU_SCENE_OPAQUE_SORT_FRONT_TO_BACK_LESS_EQUAL : 0u;
    post.temporal_camera_near = CAMERA_NEAR;
    post.temporal_camera_far = CAMERA_FAR;
    post.temporal_vertical_fov = CAMERA_FOV;
    post.temporal_frame_seconds = 1.0f / 60.0f;
    post.temporal_meters_per_unit = 1.0f;
    post.temporal_reactive_scale = 0.3f;
    post.prewarm_flags = options->prewarm_flags;
    switch (options->chain) {
        case CHAIN_SSAO_SSR:
            post.ssao_enabled = 1u;
            post.ssr_intensity = 0.6f;
            post.ssr_max_roughness = 0.9f;
            post.ssr_max_distance = 12.0f;
            post.ssr_thickness = 0.5f;
            post.flags = BTBH_GPU_SCENE_POST_SSR_SURFACE_REFLECTIVITY | BTBH_GPU_SCENE_POST_SSR_FACING_HITS;
            post.fog_enabled = 1u;
            post.fog_color[0] = 0.5f;
            post.fog_color[1] = 0.55f;
            post.fog_color[2] = 0.6f;
            post.fog_density = 0.08f;
            post.fog_start_distance = 3.0f;
            post.fog_maximum_opacity = 0.7f;
            post.bloom_enabled = 1u;
            post.bloom_intensity = 0.6f;
            post.bloom_threshold = 0.8f;
            post.bloom_soft_knee = 0.5f;
            post.bloom_scatter = 0.7f;
            post.anti_aliasing = options->upscale_mode == BTBH_GPU_SCENE_UPSCALE_FSR3 ? 0u : 3u;
            break;
        case CHAIN_HBAO:
            post.ssao_enabled = 2u;
            post.ssao_radius = 0.6f;
            post.ssao_intensity = 1.0f;
            post.ssao_power = 1.5f;
            post.ssao_bias = 0.05f;
            post.ssao_contact = 1u;
            post.vignette_enabled = 1u;
            post.vignette_intensity = 0.4f;
            post.vignette_smoothness = 0.5f;
            post.cas_enabled = 1u;
            post.cas_sharpness = 0.5f;
            post.anti_aliasing = 2u;
            break;
        case CHAIN_VOLUMES:
            post.flags = BTBH_GPU_SCENE_POST_DISTORTION;
            post.bloom_enabled = 1u;
            post.bloom_intensity = 0.5f;
            post.bloom_threshold = 0.8f;
            post.bloom_soft_knee = 0.5f;
            post.bloom_scatter = 0.7f;
            break;
        case CHAIN_CASCADES:
            post.ssao_enabled = 1u;
            post.radiance_cascades.tier = BTBH_GPU_SCENE_RC_LOW;
            post.radiance_cascades.indirect_intensity = 1.0f;
            post.radiance_cascades.hero_omni_emitter_index = -1;
            post.radiance_cascades.additive = 1u;
            post.radiance_cascades.emitter_count = 1u;
            post.radiance_cascades.emitters = cascades_emitter();
            break;
        default:
            break;
    }
    return post;
}

/* The ground: a slab whose top is y = 0 (unflagged: drawn last it hides nothing, as v2 draws it). */
static void add_ground(const SmokeWindow *smoke, Scene *scene) {
    static const float grey[4] = { 0.5f, 0.5f, 0.48f, 1.0f };
    BTBHGPUSceneGeometryBatch batch = base_batch();
    batch.custom_mesh = smoke->cube;
    batch.roughness = 0.45f;
    batch.albedo_texture = smoke->albedo;
    batch.detail_parameters[2] = 2.0f;
    batch.detail_parameters[3] = 4.0f;
    batch.first_instance = add_instance(scene, 0.0f, -0.25f, 0.0f, 14.0f, 0.5f, 14.0f, 0.0f, grey);
    (void)add_batch(scene, batch, false);
}

static void build_scene(const SmokeWindow *smoke, const SceneOptions *options, Scene *scene) {
    memset(scene, 0, sizeof(*scene));
    scene->lighting = scene_lighting();
    scene->post = scene_post(options);
    static const float white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    static const float red[4] = { 0.9f, 0.25f, 0.2f, 1.0f };
    static const float teal[4] = { 0.2f, 0.7f, 0.65f, 1.0f };
    static const float sky[4] = { 0.6f, 0.75f, 0.95f, 0.5f };
    static const float gold[4] = { 0.95f, 0.8f, 0.3f, 1.0f };
    if (options->ground_first) {
        add_ground(smoke, scene);
    }
    /* The walls: piece after piece over the city's buffer, each piece's instances in two batches (its runs). */
    BTBHGPUSceneGeometryBatch wall = base_batch();
    wall.albedo_texture = smoke->albedo;
    wall.normal_texture = smoke->normal;
    wall.orm_texture = smoke->orm;
    wall.roughness = 0.8f;
    wall.detail_parameters[3] = 7.0f;
    wall.world_detail_table = &smoke->table;
    wall.instance_buffer = smoke->city;
    const uint32_t per_piece = (LOTS / PIECES) * FLOORS;
    for (uint32_t piece = 0u; piece < PIECES; ++piece) {
        for (uint32_t half = 0u; half < 2u; ++half) {
            BTBHGPUSceneGeometryBatch batch = wall;
            batch.custom_mesh = smoke->pieces[piece][PART_WALL];
            batch.first_instance = piece * per_piece + half * (per_piece / 2u);
            batch.instance_count = per_piece / 2u;
            if (piece % 2u == 1u) {
                batch.flags2 = (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_COVER_0;
            }
            const uint32_t index = add_batch(scene, batch, !(options->neighbours && half == 1u));
            if (piece == 0u && half == 0u) {
                scene->wall_batch = index;
            }
        }
    }
    /* Their glass and lit panes: the same transforms as transient instances. */
    const uint32_t glass_first = scene->instance_count;
    for (uint32_t index = 0u; index < CITY_INSTANCES; ++index) {
        assert(scene->instance_count < MAX_INSTANCES);
        city_instance(index, scene->instances[scene->instance_count++]);
    }
    BTBHGPUSceneGeometryBatch glass = base_batch();
    glass.albedo_red = 150u;
    glass.albedo_green = 180u;
    glass.albedo_blue = 210u;
    glass.roughness = 0.08f;
    glass.metalness = 0.2f;
    glass.cull_mode = BTBH_GPU_SCENE_CULL_NONE;
    glass.detail_parameters[1] = 0.5f;
    glass.detail_parameters[2] = 3.0f;
    glass.detail_parameters[3] = 5.0f;
    BTBHGPUSceneGeometryBatch lit = base_batch();
    lit.emission_red = 255u;
    lit.emission_green = 220u;
    lit.emission_blue = 160u;
    lit.emission_energy = 2.5f;
    lit.cull_mode = BTBH_GPU_SCENE_CULL_NONE;
    for (uint32_t piece = 0u; piece < PIECES; ++piece) {
        BTBHGPUSceneGeometryBatch batch = glass;
        batch.custom_mesh = smoke->pieces[piece][PART_GLASS];
        batch.first_instance = glass_first + piece * per_piece;
        batch.instance_count = per_piece;
        (void)add_batch(scene, batch, true);
        batch = lit;
        batch.custom_mesh = smoke->pieces[piece][PART_LIT];
        batch.first_instance = glass_first + piece * per_piece;
        batch.instance_count = per_piece;
        if (piece + 1u == PIECES) {
            /* (The last lit panes differ from their glass only in the material and the cull mode, which parts the
               prepass's run.) */
            batch.cull_mode = BTBH_GPU_SCENE_CULL_BACK;
        }
        (void)add_batch(scene, batch, true);
    }
    /* The street in front: lifted plates (production_model_lift.vert), half of them with the table
       (production_model_detail_table_lift.vert), and lifted bollards drawn with CULL_FRONT (their insides). */
    BTBHGPUSceneGeometryBatch street = base_batch();
    street.custom_mesh = smoke->plate;
    street.height_lift = &smoke->lift;
    street.spot_shadow_visible = 0u;
    street.flags = BTBH_GPU_SCENE_BATCH_NO_SUN_SHADOW;
    street.roughness = 0.5f;
    street.albedo_texture = smoke->albedo;
    const uint32_t street_first = scene->instance_count;
    for (uint32_t index = 0u; index < STREET_PLATES; ++index) {
        (void)add_instance(scene, -1.75f + 0.5f * (float)index, 0.0f, 2.05f, 0.5f, 1.0f, 0.5f, 0.0f, white);
    }
    BTBHGPUSceneGeometryBatch batch = street;
    batch.first_instance = street_first;
    batch.instance_count = STREET_PLATES / 2u;
    scene->street_batch = add_batch(scene, batch, true);
    batch = street;
    batch.first_instance = street_first + STREET_PLATES / 2u;
    batch.instance_count = STREET_PLATES / 2u;
    batch.world_detail_table = &smoke->table;
    (void)add_batch(scene, batch, true);
    batch = street;
    batch.custom_mesh = smoke->cube;
    batch.cull_mode = BTBH_GPU_SCENE_CULL_FRONT;
    batch.albedo_texture = NULL;
    batch.first_instance = add_instance(scene, -1.2f, 0.1f, 1.7f, 0.08f, 0.2f, 0.08f, 0.0f, gold);
    (void)add_instance(scene, 0.4f, 0.1f, 1.7f, 0.08f, 0.2f, 0.08f, 0.0f, gold);
    (void)add_instance(scene, 1.3f, 0.1f, 1.75f, 0.08f, 0.2f, 0.08f, 0.0f, gold);
    batch.instance_count = 3u;
    (void)add_batch(scene, batch, true);
    /* Signs over two lots, facing the camera about y (billboards: each view's camera turns them). */
    batch = base_batch();
    batch.custom_mesh = smoke->cube;
    batch.billboard_mode = BTBH_GPU_SCENE_BILLBOARD_Y_AXIS;
    batch.emission_red = 80u;
    batch.emission_green = 200u;
    batch.emission_blue = 255u;
    batch.emission_energy = 1.2f;
    batch.first_instance = add_instance(scene, -0.9f, 1.25f, -0.45f, 0.5f, 0.25f, 0.05f, 0.0f, teal);
    (void)add_instance(scene, 0.9f, 1.3f, 0.45f, 0.4f, 0.2f, 0.05f, 0.0f, red);
    batch.instance_count = 2u;
    scene->billboard_batch = add_batch(scene, batch, true);
    /* A third sign facing the camera whole: it differs from the two before only in its billboard mode (and colour), which
       the prepass's run key must part (BTBH_GPU_SCENE_RUNS=verify checks it). */
    batch.billboard_mode = BTBH_GPU_SCENE_BILLBOARD_FRONT;
    batch.emission_red = 255u;
    batch.emission_green = 120u;
    batch.first_instance = add_instance(scene, 0.0f, 1.35f, -1.3f, 0.35f, 0.2f, 0.05f, 0.0f, gold);
    batch.instance_count = 1u;
    (void)add_batch(scene, batch, true);

    /* Unflagged. A stencil writer (the kaiju's mark) among the buildings, and a box drawn where it isn't. */
    batch = base_batch();
    batch.custom_mesh = smoke->cube;
    batch.stencil_reference = 1u;
    batch.stencil_mask = 0xffu;
    batch.first_instance = add_instance(scene, 0.0f, 0.35f, 0.9f, 0.3f, 0.7f, 0.3f, 0.3f, red);
    scene->stencil_batch = add_batch(scene, batch, false);
    batch = base_batch();
    batch.custom_mesh = smoke->cube;
    batch.stencil_compare = BTBH_GPU_SCENE_DEPTH_NOT_EQUAL;
    batch.stencil_pass = BTBH_GPU_SCENE_STENCIL_KEEP;
    batch.stencil_reference = 1u;
    batch.stencil_mask = 0xffu;
    batch.depth_compare = BTBH_GPU_SCENE_DEPTH_ALWAYS;
    batch.first_instance = add_instance(scene, 0.15f, 0.5f, 1.25f, 0.18f, 0.18f, 0.18f, 0.0f, gold);
    (void)add_batch(scene, batch, false);
    /* An alpha-cut box, a dissolving one (custom x its time, z its duration), a skinned model. */
    batch = base_batch();
    batch.custom_mesh = smoke->cube;
    batch.alpha_cutoff = 0.5f;
    batch.albedo_texture = smoke->albedo;
    batch.first_instance = add_instance(scene, -1.6f, 0.2f, 1.2f, 0.25f, 0.4f, 0.25f, 0.4f, white);
    scene->alpha_cut_batch = add_batch(scene, batch, false);
    batch = base_batch();
    batch.custom_mesh = smoke->cube;
    batch.surface_variant = BTBH_GPU_SCENE_SURFACE_DISSOLVE;
    batch.first_instance = add_instance(scene, 1.65f, 0.25f, 1.15f, 0.25f, 0.5f, 0.25f, 0.0f, teal);
    scene->instances[batch.first_instance][20] = 0.4f;
    scene->instances[batch.first_instance][21] = 3.0f;
    scene->instances[batch.first_instance][22] = 2.0f;
    scene->dissolve_batch = add_batch(scene, batch, false);
    batch = base_batch();
    batch.kind = BTBH_GPU_SCENE_GEOMETRY_MODEL;
    batch.custom_mesh = NULL;
    batch.model = smoke->skinned;
    batch.animation_library = smoke->animation;
    batch.animation_time = 0.25f;
    batch.cull_mode = BTBH_GPU_SCENE_CULL_NONE;
    batch.first_instance = add_instance(scene, -0.6f, 0.4f, 1.4f, 0.4f, 0.4f, 0.4f, 0.0f, white);
    scene->skinned_batch = add_batch(scene, batch, false);
    if (!options->ground_first) {
        add_ground(smoke, scene);
    }
    /* Coplanar LESS_EQUAL decals drawn after what they lie on: over a flagged street plate (the same mesh, instance and
       lift) and over the ground. */
    batch = scene->batches[scene->street_batch];
    batch.albedo_texture = NULL;
    batch.albedo_red = 200u;
    batch.albedo_green = 60u;
    batch.albedo_blue = 40u;
    batch.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL;
    batch.flags |= BTBH_GPU_SCENE_BATCH_KEEP_ORDER;
    batch.first_instance += 1u;
    batch.instance_count = 2u;
    scene->decal_batch = add_batch(scene, batch, false);
    batch = base_batch();
    batch.custom_mesh = smoke->plate;
    batch.albedo_red = 40u;
    batch.albedo_green = 90u;
    batch.albedo_blue = 200u;
    batch.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL;
    batch.flags = BTBH_GPU_SCENE_BATCH_KEEP_ORDER;
    batch.first_instance = add_instance(scene, 1.9f, 0.0f, 1.0f, 0.6f, 1.0f, 0.6f, 0.4f, white);
    (void)add_batch(scene, batch, false);
    /* Transparent, refracting, a soft particle. */
    batch = base_batch();
    batch.custom_mesh = smoke->cube;
    batch.transparency_enabled = 1u;
    batch.albedo_alpha = 140u;
    batch.first_instance = add_instance(scene, 0.8f, 0.6f, 1.5f, 0.3f, 0.3f, 0.3f, 0.2f, sky);
    scene->transparent_batch = add_batch(scene, batch, false);
    batch = base_batch();
    batch.custom_mesh = smoke->cube;
    batch.transparency_enabled = 1u;
    batch.surface_variant = BTBH_GPU_SCENE_SURFACE_REFRACT;
    batch.surface_parameters0[0] = 0.04f;
    batch.surface_parameters0[1] = 1.0f;
    batch.first_instance = add_instance(scene, -0.2f, 0.45f, 1.85f, 0.28f, 0.28f, 0.28f, 0.6f, white);
    scene->refract_batch = add_batch(scene, batch, false);
    batch = base_batch();
    batch.custom_mesh = smoke->plate;
    batch.transparency_enabled = 1u;
    batch.unlit_enabled = 1u;
    batch.surface_variant = BTBH_GPU_SCENE_SURFACE_SOFT_PARTICLE;
    batch.surface_parameters0[0] = 0.5f;
    batch.cull_mode = BTBH_GPU_SCENE_CULL_NONE;
    batch.albedo_alpha = 160u;
    batch.first_instance = add_instance(scene, 0.0f, 0.15f, 0.6f, 1.2f, 1.0f, 0.4f, 0.0f, sky);
    (void)add_batch(scene, batch, false);
    for (uint32_t index = 0u; index < scene->batch_count; ++index) {
        if (scene->flaggable[index] && options->prepass) {
            scene->batches[index].flags2 |= (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS;
        }
        if (scene->flaggable[index] && options->less_equal) {
            scene->batches[index].depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL;
        }
    }
}

/* The prepass's draws a frame should make: each visible flagged batch's geometries in each view that lets it in. */
static uint32_t expected_prepass_draws(const Scene *scene, const uint8_t *scene_visibility,
    const uint8_t *const *view_visibility, uint32_t view_count) {
    uint32_t draws = 0u;
    for (uint32_t view = 0u; view < view_count; ++view) {
        for (uint32_t index = 0u; index < scene->batch_count; ++index) {
            const BTBHGPUSceneGeometryBatch *batch = &scene->batches[index];
            if ((batch->flags2 & BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS) == 0u ||
                (scene_visibility != NULL && scene_visibility[index] == 0u) ||
                (view_visibility != NULL && view_visibility[view] != NULL && view_visibility[view][index] == 0u)) {
                continue;
            }
            draws += batch->kind == BTBH_GPU_SCENE_GEOMETRY_MODEL ? batch->model->primitive_count : 1u;
        }
    }
    return draws;
}

/* ------------------------------------------------------------------------------------------------- presenting */

typedef struct Frame {
    SceneOptions options;
    uint32_t view_count;          /* 0: through btbh_gpu_window_scene_present_instances_with_visibility */
    float angle[2];
    float clip[2][3];
    const uint8_t *visibility[2];
    const BTBHGPUSceneLighting *view_lighting[2];
    const uint8_t *scene_visibility;
    uint8_t temporal_reset;
} Frame;

typedef struct Result {
    uint8_t *pixels;
    BTBHGPUSceneReport report;
    BTBHGPUSceneViewReport view_reports[2];
    BTBHGPUSceneTelemetryReport telemetry;
    uint32_t expected_prepass;
} Result;

static uint32_t render_width(const Frame *frame) {
    return (uint32_t)((float)WIDTH * (frame->options.render_scale > 0.0f ? frame->options.render_scale : 1.0f));
}

static uint32_t render_height(const Frame *frame) {
    return (uint32_t)((float)HEIGHT * (frame->options.render_scale > 0.0f ? frame->options.render_scale : 1.0f));
}

/* CHAIN_VOLUMES: the window's volumes (set or cleared as the frame's chain asks; no history, so that the windows keep
   step) and, before each of its frames, two distortion sources over the street. */
static void frame_volumes(SmokeWindow *smoke, bool on) {
    BTBHGPUSceneReport report;
    if (on != smoke->volumes_set) {
        BTBHGPUSceneVolumes volumes;
        memset(&volumes, 0, sizeof(volumes));
        if (on) {
            volumes.quality = BTBH_GPU_SCENE_VOLUME_QUALITY_LOW;
            volumes.flags = BTBH_GPU_SCENE_VOLUMES_NO_TEMPORAL;
            volumes.near_distance = 1.0f;
            volumes.far_distance = 16.0f;
            volumes.slice_curve = 0.5f;
            volumes.global_albedo[0] = 0.85f;
            volumes.global_albedo[1] = 0.88f;
            volumes.global_albedo[2] = 0.95f;
            volumes.global_density = 0.04f;
            volumes.global_phase_g = 0.2f;
            volumes.height_density = 0.3f;
            volumes.height_base = 0.2f;
            volumes.height_falloff = 2.0f;
        }
        const BTBHGPUResult status = btbh_gpu_window_scene_set_volumes(smoke->window, &volumes, &report);
        if (status != BTBH_GPU_OK) {
            fprintf(stderr, "volumes: %s\n", report.message);
        }
        assert(status == BTBH_GPU_OK);
        smoke->volumes_set = on;
    }
    if (on) {
        BTBHGPUSceneDistortionSource sources[2];
        memset(sources, 0, sizeof(sources));
        for (uint32_t index = 0u; index < 2u; ++index) {
            sources[index].shape = BTBH_GPU_SCENE_DISTORTION_DISC;
            sources[index].radius = 0.6f;
            sources[index].strength = 6.0f;
            sources[index].position[0] = index == 0u ? -0.8f : 0.9f;
            sources[index].position[1] = 0.5f;
            sources[index].position[2] = index == 0u ? 1.2f : 0.3f;
        }
        assert(btbh_gpu_window_scene_set_distortion(smoke->window, sources, 2u, 0.5f, &report) == BTBH_GPU_OK);
    }
}

static BTBHGPUResult present_frame(SmokeWindow *smoke, const Frame *frame, Result *result) {
    static Scene scene;
    build_scene(smoke, &frame->options, &scene);
    frame_volumes(smoke, frame->options.chain == CHAIN_VOLUMES);
    memset(result, 0, sizeof(*result));
    const float aspect = (float)WIDTH / (float)HEIGHT;
    BTBHGPUResult status;
    if (frame->view_count == 0u) {
        const SmokeCamera camera = city_camera(frame->angle[0], aspect);
        scene.post.temporal_reset = frame->temporal_reset;
        status = btbh_gpu_window_scene_present_instances_with_visibility(smoke->window, SHADER_ARGUMENTS,
            render_width(frame), render_height(frame), camera.view_projection, camera.right, camera.up,
            camera.position, &scene.lighting, &scene.post, &scene.instances[0][0], scene.instance_count,
            scene.instance_count, scene.batches, frame->scene_visibility, NULL, scene.batch_count, 23u, 41u, 67u,
            255u, &result->report);
        result->expected_prepass = expected_prepass_draws(&scene, frame->scene_visibility, NULL, 1u);
    } else {
        BTBHGPUSceneView views[2];
        memset(views, 0, sizeof(views));
        for (uint32_t index = 0u; index < frame->view_count; ++index) {
            const SmokeCamera camera = city_camera(frame->angle[index], aspect);
            memcpy(views[index].view_projection, camera.view_projection, sizeof(views[index].view_projection));
            memcpy(views[index].right, camera.right, sizeof(views[index].right));
            memcpy(views[index].up, camera.up, sizeof(views[index].up));
            memcpy(views[index].position, camera.position, sizeof(views[index].position));
            memcpy(views[index].clip, frame->clip[index], sizeof(views[index].clip));
            views[index].visibility = frame->visibility[index];
            views[index].lighting = frame->view_lighting[index];
        }
        scene.post.temporal_reset = frame->temporal_reset;
        status = btbh_gpu_window_scene_present_views(smoke->window, SHADER_ARGUMENTS, render_width(frame),
            render_height(frame), views, frame->view_count, &scene.lighting, &scene.post, &scene.instances[0][0],
            scene.instance_count, scene.instance_count, scene.batches, frame->scene_visibility, NULL,
            scene.batch_count, 23u, 41u, 67u, 255u, result->view_reports, &result->report);
        result->expected_prepass =
            expected_prepass_draws(&scene, frame->scene_visibility, frame->visibility, frame->view_count);
    }
    if (status == BTBH_GPU_OK) {
        assert(btbh_gpu_window_scene_read_telemetry(smoke->window, &result->telemetry) != 0u);
    }
    return status;
}

/* Presents `frame`, which must succeed, and reads it back (the window's frame at its size). */
static void frame_pixels(SmokeWindow *smoke, const Frame *frame, Result *result) {
    const BTBHGPUResult status = present_frame(smoke, frame, result);
    if (status != BTBH_GPU_OK) {
        fprintf(stderr, "present: %s\n", result->report.message);
    }
    assert(status == BTBH_GPU_OK);
    BTBHGPUTextureReport copied;
    const BTBHGPUResult copy_result = btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->frame, &copied);
    if (copy_result != BTBH_GPU_OK) {
        fprintf(stderr, "copy: %s\n", copied.message);
    }
    assert(copy_result == BTBH_GPU_OK);
    result->pixels = read_texture(smoke->window, smoke->frame);
}

/* The three windows present the same frames, so that their histories (FSR 3's, the cascades', the shadow maps') keep
   step: `plain` without the bit, `equal` without it but with the flaggable batches at LESS_EQUAL (the reference: what
   the prepass must draw to the byte), `flagged` with the bit. */
typedef struct Trio {
    SmokeWindow *plain;
    SmokeWindow *equal;
    SmokeWindow *flagged;
} Trio;

typedef struct TrioResult {
    Result plain;
    Result equal;
    Result flagged;
    uint32_t ties;   /* the pixels where the flagged frame differs from the plain one: exact depth ties */
} TrioResult;

/* (Fewer than this many tie pixels a frame: 0.5 % of it. Measured on NVIDIA: printed by each check.) */
#define TIE_LIMIT (WIDTH * HEIGHT / 200u)

static void free_result(Result *result) {
    free(result->pixels);
    result->pixels = NULL;
}

static void free_trio(TrioResult *result) {
    free_result(&result->plain);
    free_result(&result->equal);
    free_result(&result->flagged);
}

/* Presents `frame` in the three windows and holds the flagged frame to the reference, to the byte: no hole and no
   z-fighting (a flagged surface whose opaque depth came out farther than its prepass depth would show what lies
   behind, where the reference shows it), and the final depth the same (every reader of it). Against the plain frame
   it differs only at exact depth ties, where the reference does too; they are counted. The same meshes are drawn in
   the three, and the flagged frame's draw_call_count adds the prepass's draws (each view's visible flagged
   geometries); the others' equal their primitive_draw_count. prepass_expected false: BTBH_GPU_SCENE_PREPASS=0, the
   flagged frame must be the plain one. */
static void present_trio(const Trio *trio, const char *what, Frame frame, bool prepass_expected, TrioResult *result) {
    frame.options.prepass = false;
    frame.options.less_equal = false;
    frame_pixels(trio->plain, &frame, &result->plain);
    frame.options.less_equal = true;
    frame_pixels(trio->equal, &frame, &result->equal);
    frame.options.less_equal = false;
    frame.options.prepass = true;
    frame_pixels(trio->flagged, &frame, &result->flagged);
    const Result *reference = prepass_expected ? &result->equal : &result->plain;
    const uint32_t differing = differing_pixels(reference->pixels, result->flagged.pixels, WIDTH * HEIGHT);
    result->ties = differing_pixels(result->plain.pixels, result->flagged.pixels, WIDTH * HEIGHT);
    if (differing != 0u || result->ties > TIE_LIMIT) {
        fprintf(stderr, "%s: %u pixels differ from the reference with the prepass (%u from the plain frame)\n", what,
            differing, result->ties);
        char name[160];
        (void)snprintf(name, sizeof(name), "%s-reference", what);
        dump(name, reference->pixels, WIDTH, HEIGHT);
        (void)snprintf(name, sizeof(name), "%s-plain", what);
        dump(name, result->plain.pixels, WIDTH, HEIGHT);
        (void)snprintf(name, sizeof(name), "%s-prepass", what);
        dump(name, result->flagged.pixels, WIDTH, HEIGHT);
    }
    assert(differing == 0u);
    assert(result->ties <= TIE_LIMIT);
    assert(!prepass_expected || result->ties == differing_pixels(result->plain.pixels, result->equal.pixels,
        WIDTH * HEIGHT));
    for (uint32_t side = 0u; side < 2u; ++side) {
        const Result *other = side == 0u ? &result->plain : &result->equal;
        assert(other->report.primitive_draw_count == result->flagged.report.primitive_draw_count);
        assert(other->report.draw_call_count == other->report.primitive_draw_count);
        assert(other->report.upscale_mode == result->flagged.report.upscale_mode);
        assert(other->telemetry.prepass_run_draw_count == 0u);
    }
    const uint32_t prepass_draws = result->flagged.report.draw_call_count - result->flagged.report.primitive_draw_count;
    const uint32_t expected = prepass_expected ? result->flagged.expected_prepass : 0u;
    if (prepass_draws != expected) {
        fprintf(stderr, "%s: %u prepass draws, expected %u\n", what, prepass_draws, expected);
    }
    assert(prepass_draws == expected);
    assert(!prepass_expected || prepass_draws > 0u);
}

/* ------------------------------------------------------------------------------------------------- the checks */

static Frame frame_default(void) {
    Frame frame;
    memset(&frame, 0, sizeof(frame));
    frame.options.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
    return frame;
}

/* Four post chains, each submitted and sorted, the ground first and last. */
static void check_post_chains(const Trio *trio) {
    uint32_t compared = 0u;
    uint32_t run_draws = 0u;
    uint32_t ties = 0u;
    uint32_t most_ties = 0u;
    for (uint32_t chain = 0u; chain < CHAIN_COUNT; ++chain) {
        for (uint32_t variant = 0u; variant < 4u; ++variant) {
            Frame frame = frame_default();
            frame.options.chain = chain;
            frame.options.sorted = (variant & 1u) != 0u;
            frame.options.ground_first = (variant & 2u) != 0u;
            frame.angle[0] = 0.35f + 0.2f * (float)variant;
            char what[64];
            (void)snprintf(what, sizeof(what), "chain%u-%s-%s", chain, frame.options.sorted ? "sorted" : "submitted",
                frame.options.ground_first ? "groundfirst" : "groundlast");
            TrioResult result;
            present_trio(trio, what, frame, true, &result);
            if (chain == CHAIN_CASCADES) {
                assert(result.flagged.report.radiance_cascades.active_tier != BTBH_GPU_SCENE_RC_OFF);
            }
            if (chain == CHAIN_VOLUMES) {
                /* (The volumes and the distortion ran: their passes read the depth the prepass left.) */
                BTBHGPUSceneVolumeReport volume_report;
                assert(btbh_gpu_window_scene_volume_report(trio->flagged->window, &volume_report) == BTBH_GPU_OK);
                assert(volume_report.quality == BTBH_GPU_SCENE_VOLUME_QUALITY_LOW);
                assert(result.flagged.report.distortion_sources_drawn > 0u);
            }
            run_draws += result.flagged.telemetry.prepass_run_draw_count;
            ties += result.ties;
            most_ties = result.ties > most_ties ? result.ties : most_ties;
            if (variant == 0u) {
                dump(what, result.flagged.pixels, WIDTH, HEIGHT);
            }
            free_trio(&result);
            compared += 1u;
        }
    }
    printf("post chains (the fifth with volumes and distortion): %u frames byte for byte as the LESS_EQUAL reference with "
        "the prepass; against the plain frames %u tie pixels (at most %u in a frame); %u prepass draws continued a run\n",
        compared, ties, most_ties, run_draws);
    assert(run_draws > 0u);
    /* Without runs: the same bytes, and no prepass run. */
    set_runs(false);
    Frame frame = frame_default();
    frame.options.chain = CHAIN_SSAO_SSR;
    frame.angle[0] = 0.5f;
    TrioResult result;
    present_trio(trio, "noruns", frame, true, &result);
    assert(result.flagged.telemetry.prepass_run_draw_count == 0u);
    free_trio(&result);
    set_runs(true);
    printf("runs off: byte for byte, no prepass run\n");
}

/* FSR 3 from half the size (the jitter in both passes, a history), five frames as the camera turns and a cut; FSR 1
   from three quarters. */
static void check_upscalers(const Trio *trio) {
    bool fsr3 = false;
    uint32_t ties = 0u;
    for (uint32_t index = 0u; index < 6u; ++index) {
        Frame frame = frame_default();
        frame.options.chain = index == 5u ? CHAIN_PLAIN : CHAIN_SSAO_SSR;
        frame.options.upscale_mode = index == 5u ? BTBH_GPU_SCENE_UPSCALE_FSR1 : BTBH_GPU_SCENE_UPSCALE_FSR3;
        frame.options.render_scale = index == 5u ? 0.75f : 0.5f;
        frame.angle[0] = 0.4f + 0.03f * (float)index;
        frame.temporal_reset = index == 4u ? 1u : 0u;
        char what[64];
        (void)snprintf(what, sizeof(what), "%s-%u", index == 5u ? "fsr1" : "fsr3", index);
        TrioResult result;
        present_trio(trio, what, frame, true, &result);
        if (index < 5u) {
            fsr3 = result.flagged.report.upscale_mode == BTBH_GPU_SCENE_UPSCALE_FSR3;
        }
        ties += result.ties;
        if (index == 3u) {
            dump(what, result.flagged.pixels, WIDTH, HEIGHT);
        }
        free_trio(&result);
    }
    printf("upscalers: FSR 3 (%s) over five frames and FSR 1, byte for byte as the reference (%u tie pixels against "
        "the plain frames)\n", fsr3 ? "ran" : "unavailable: FSR 1", ties);
#if !defined(__APPLE__)
    assert(fsr3);
#endif
}

/* Two views split down the middle, each with its own camera and visibility (a flagged batch hidden in each), once
   with the second view's own sun; and one view through present_views. */
static void check_views(const Trio *trio) {
    static uint8_t visibility[2][MAX_BATCHES];
    static Scene probe;
    SceneOptions options;
    memset(&options, 0, sizeof(options));
    build_scene(trio->plain, &options, &probe);
    memset(visibility, 1, sizeof(visibility));
    visibility[0][probe.billboard_batch] = 0u;
    visibility[1][probe.street_batch] = 0u;
    visibility[1][probe.decal_batch] = 0u;
    BTBHGPUSceneLighting own = scene_lighting();
    {
        float sun[3] = { -6.0f, 9.0f, 4.0f };
        const float centre[3] = { 0.0f, 0.0f, 0.0f };
        const SmokeCamera light = look_at(sun, centre, 1.0f, 1.0f, 30.0f, 3.5f);
        memcpy(own.directional_shadow_view_projection, light.view_projection,
            sizeof(own.directional_shadow_view_projection));
        normalize3(sun);
        own.directional_x = -sun[0];
        own.directional_y = -sun[1];
        own.directional_z = -sun[2];
    }
    uint32_t ties = 0u;
    for (uint32_t variant = 0u; variant < 3u; ++variant) {
        Frame frame = frame_default();
        frame.options.chain = variant == 1u ? CHAIN_HBAO : CHAIN_SSAO_SSR;
        frame.options.sorted = variant == 2u;
        frame.view_count = variant == 2u ? 1u : 2u;
        frame.angle[0] = 0.3f;
        frame.angle[1] = 1.3f;
        if (frame.view_count == 2u) {
            const float right[3] = { 1.0f, 0.0f, -0.5f * (float)WIDTH };
            const float left[3] = { -1.0f, 0.0f, 0.5f * (float)WIDTH };
            memcpy(frame.clip[0], right, sizeof(right));
            memcpy(frame.clip[1], left, sizeof(left));
            frame.visibility[0] = visibility[0];
            frame.visibility[1] = visibility[1];
            frame.view_lighting[1] = variant == 1u ? &own : NULL;
        }
        char what[64];
        (void)snprintf(what, sizeof(what), "views-%u", variant);
        TrioResult result;
        present_trio(trio, what, frame, true, &result);
        for (uint32_t view = 0u; view < frame.view_count; ++view) {
            assert(result.plain.view_reports[view].primitive_draw_count ==
                result.flagged.view_reports[view].primitive_draw_count);
            assert(result.plain.view_reports[view].instance_count == result.flagged.view_reports[view].instance_count);
        }
        if (frame.view_count == 2u) {
            assert(result.flagged.report.primitive_draw_count ==
                result.flagged.view_reports[0].primitive_draw_count +
                    result.flagged.view_reports[1].primitive_draw_count);
        }
        if (variant == 1u) {
            assert(result.flagged.view_reports[1].sun_map == 1u);
            dump(what, result.flagged.pixels, WIDTH, HEIGHT);
        }
        ties += result.ties;
        free_trio(&result);
    }
    printf("views: two split views (their own visibility, a second view's own sun) and one, byte for byte as the "
        "reference (%u tie pixels against the plain frames)\n", ties);
}

/* A render into a target and a target view with a rect. */
static void check_targets(const Trio *trio) {
    SmokeWindow *const windows[3] = { trio->plain, trio->equal, trio->flagged };
    for (uint32_t variant = 0u; variant < 2u; ++variant) {
        uint8_t *pixels[3];
        BTBHGPUSceneReport reports[3];
        for (uint32_t side = 0u; side < 3u; ++side) {
            SmokeWindow *smoke = windows[side];
            static Scene scene;
            SceneOptions options;
            memset(&options, 0, sizeof(options));
            options.chain = CHAIN_SSAO_SSR;
            options.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
            options.less_equal = side == 1u;
            options.prepass = side == 2u;
            build_scene(smoke, &options, &scene);
            const SmokeCamera camera = city_camera(0.6f, 1.0f);
            BTBHGPUSceneTargetView view;
            memset(&view, 0, sizeof(view));
            view.view_id = 1u;
            view.scissor_x = 24u;
            view.scissor_y = 40u;
            view.scissor_width = 120u;
            view.scissor_height = 100u;
            const BTBHGPUResult status = btbh_gpu_window_scene_render_to_target_view(smoke->window, smoke->target,
                SHADER_ARGUMENTS, TARGET_SIZE, TARGET_SIZE, camera.view_projection, camera.right, camera.up,
                camera.position, &scene.lighting, &scene.post, &scene.instances[0][0], scene.instance_count,
                scene.instance_count, scene.batches, NULL, NULL, scene.batch_count, 23u, 41u, 67u, 255u,
                variant == 0u ? NULL : &view, &reports[side]);
            if (status != BTBH_GPU_OK) {
                fprintf(stderr, "render to target: %s\n", reports[side].message);
            }
            assert(status == BTBH_GPU_OK);
            pixels[side] = read_texture(smoke->window, smoke->target);
        }
        const uint32_t differing = differing_pixels(pixels[1], pixels[2], TARGET_SIZE * TARGET_SIZE);
        const uint32_t ties = differing_pixels(pixels[0], pixels[2], TARGET_SIZE * TARGET_SIZE);
        if (differing != 0u) {
            fprintf(stderr, "target %u: %u pixels differ from the reference\n", variant, differing);
            dump(variant == 0u ? "target-reference" : "targetview-reference", pixels[1], TARGET_SIZE, TARGET_SIZE);
            dump(variant == 0u ? "target-prepass" : "targetview-prepass", pixels[2], TARGET_SIZE, TARGET_SIZE);
        }
        assert(differing == 0u);
        assert(ties <= TARGET_SIZE * TARGET_SIZE / 200u);
        assert(reports[0].draw_call_count == reports[0].primitive_draw_count);
        assert(reports[2].primitive_draw_count == reports[0].primitive_draw_count);
        assert(reports[2].draw_call_count > reports[2].primitive_draw_count);
        printf("target%s: byte for byte as the reference (%u tie pixels against the plain render)\n",
            variant == 0u ? "" : " view with a rect", ties);
        if (variant == 1u) {
            dump("targetview", pixels[2], TARGET_SIZE, TARGET_SIZE);
        }
        for (uint32_t side = 0u; side < 3u; ++side) {
            free(pixels[side]);
        }
    }
    for (uint32_t side = 0u; side < 3u; ++side) {
        (void)btbh_gpu_window_scene_release_target_view(windows[side]->window, 1u);
    }
}

/* BTBH_GPU_SCENE_PREPASS=0: the flagged window draws as the plain one, to the byte, with no prepass. */
static void check_switch(const Trio *trio) {
    set_env("BTBH_GPU_SCENE_PREPASS", "0");
    for (uint32_t variant = 0u; variant < 2u; ++variant) {
        Frame frame = frame_default();
        frame.options.chain = variant == 0u ? CHAIN_SSAO_SSR : CHAIN_HBAO;
        frame.options.sorted = variant == 1u;
        frame.angle[0] = 0.45f;
        TrioResult result;
        present_trio(trio, variant == 0u ? "switch-0" : "switch-1", frame, false, &result);
        assert(result.ties == 0u);
        assert(result.flagged.report.draw_call_count == result.flagged.report.primitive_draw_count);
        assert(result.flagged.telemetry.prepass_run_draw_count == 0u);
        assert(result.plain.telemetry.geometry_run_draw_count == result.flagged.telemetry.geometry_run_draw_count);
        free_trio(&result);
    }
    set_env("BTBH_GPU_SCENE_PREPASS", NULL);
    printf("BTBH_GPU_SCENE_PREPASS=0: the flagged frames are the plain ones, byte for byte, with no prepass\n");
}

/* The runs of a flagged batch and its unflagged neighbour, identical but for the bit (each wall piece's two halves, the
   first flagged), with the cascades on (their material source), the sun's shadows and the opaque sort off. The bit
   is no part of the shared run key: in the shadow pass and the cascades' source the two continue one run, as in the
   plain frame. The opaque pass parts them while the prepass runs (the flagged half draws from its own pipeline) and
   not with BTBH_GPU_SCENE_PREPASS=0, where the frame's runs, draws and pixels are the plain frame's. */
static void check_neighbours(const Trio *trio) {
    for (uint32_t switched = 0u; switched < 2u; ++switched) {
        set_env("BTBH_GPU_SCENE_PREPASS", switched == 1u ? "0" : NULL);
        uint32_t parted = 0u;
        uint32_t shadow_runs = 0u;
        for (uint32_t step = 0u; step < 2u; ++step) {
            /* (Two frames: the sun's maps update every other frame, so one of them draws the shadow pass.) */
            Frame frame = frame_default();
            frame.options.chain = CHAIN_CASCADES;
            frame.options.neighbours = true;
            frame.angle[0] = 0.4f + 0.05f * (float)step;
            TrioResult result;
            present_trio(trio, switched == 1u ? "neighbours-switch" : "neighbours", frame, switched == 0u, &result);
            const BTBHGPUSceneTelemetryReport *plain = &result.plain.telemetry;
            const BTBHGPUSceneTelemetryReport *flagged = &result.flagged.telemetry;
            printf("neighbours%s, frame %u: run draws geometry %u/%u, shadow %u/%u, cascade source %u/%u (plain/flagged)"
                "\n", switched == 1u ? " with BTBH_GPU_SCENE_PREPASS=0" : "", step, plain->geometry_run_draw_count,
                flagged->geometry_run_draw_count, plain->shadow_run_draw_count, flagged->shadow_run_draw_count,
                plain->rc_source_run_draw_count, flagged->rc_source_run_draw_count);
            assert(result.flagged.report.radiance_cascades.active_tier != BTBH_GPU_SCENE_RC_OFF);
            assert(plain->rc_source_run_draw_count > 0u);
            assert(flagged->shadow_run_draw_count == plain->shadow_run_draw_count);
            assert(flagged->rc_source_run_draw_count == plain->rc_source_run_draw_count);
            assert(flagged->shadow_pipeline_bind_count == plain->shadow_pipeline_bind_count);
            if (switched == 1u) {
                assert(result.ties == 0u);
                assert(flagged->geometry_run_draw_count == plain->geometry_run_draw_count);
                assert(flagged->geometry_pipeline_bind_count == plain->geometry_pipeline_bind_count);
                assert(result.flagged.report.draw_call_count == result.plain.report.draw_call_count);
                assert(result.flagged.report.primitive_draw_count == result.plain.report.primitive_draw_count);
                assert(flagged->prepass_run_draw_count == 0u);
            } else {
                assert(flagged->geometry_run_draw_count < plain->geometry_run_draw_count);
                parted += plain->geometry_run_draw_count - flagged->geometry_run_draw_count;
            }
            shadow_runs += plain->shadow_run_draw_count;
            free_trio(&result);
        }
        assert(shadow_runs > 0u);
        if (switched == 0u) {
            assert(parted > 0u);
        }
    }
    set_env("BTBH_GPU_SCENE_PREPASS", NULL);
    printf("neighbours: a flagged batch and its unflagged twin share the shadow and cascade-source runs; the opaque pass "
        "parts them only while the prepass runs (with BTBH_GPU_SCENE_PREPASS=0 runs, draws and pixels are the plain "
        "frame's)\n");
}

/* Exact ties. Each pair against a render of the surface that should show, alone. */
static void check_ties(SmokeWindow *smoke) {
    static const float colours[4][4] = {
        { 0.9f, 0.2f, 0.2f, 1.0f }, { 0.2f, 0.8f, 0.3f, 1.0f }, { 0.2f, 0.3f, 0.9f, 1.0f }, { 0.9f, 0.8f, 0.2f, 1.0f },
    };
    const float eye[3] = { 0.0f, 3.0f, 2.2f };
    const float centre[3] = { 0.0f, 0.0f, 0.0f };
    const SmokeCamera camera = look_at(eye, centre, (float)WIDTH / (float)HEIGHT, CAMERA_NEAR, CAMERA_FAR, 0.0f);
    BTBHGPUSceneLighting lighting = scene_lighting();
    lighting.directional_shadow_enabled = 0u;
    SceneOptions options;
    memset(&options, 0, sizeof(options));
    options.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
    BTBHGPUScenePost post = scene_post(&options);
    /* first: the first surface's colour, flag and compare; second: the second's (a copy of the first's geometry). */
    typedef struct Tie {
        const char *name;
        uint32_t first_colour;
        bool first_flagged;
        uint32_t second_colour;
        bool second_flagged;
        BTBHGPUSceneDepthCompare second_compare;
        bool second_shows_with_prepass;
    } Tie;
    static const Tie ties[4] = {
        { "two flagged copies", 0u, true, 1u, true, BTBH_GPU_SCENE_DEPTH_LESS, true },
        { "unflagged, then flagged", 2u, false, 3u, true, BTBH_GPU_SCENE_DEPTH_LESS, true },
        { "flagged, then unflagged LESS", 0u, true, 2u, false, BTBH_GPU_SCENE_DEPTH_LESS, false },
        { "flagged, then a LESS_EQUAL decal", 1u, true, 3u, false, BTBH_GPU_SCENE_DEPTH_LESS_EQUAL, true },
    };
    for (uint32_t tie = 0u; tie < 4u; ++tie) {
        uint8_t *renders[4];
        for (uint32_t render = 0u; render < 4u; ++render) {
            /* 0: the pair without the prepass, 1: with it, 2: the first alone, 3: the second alone. */
            float instances[2][FLOATS];
            BTBHGPUSceneGeometryBatch batches[3];
            uint32_t batch_count = 0u;
            memset(instances, 0, sizeof(instances));
            for (uint32_t index = 0u; index < 2u; ++index) {
                instances[index][0] = 3.0f;
                instances[index][5] = 1.0f;
                instances[index][10] = 3.0f;
                instances[index][13] = 0.3f;
                instances[index][15] = 1.0f;
                memcpy(&instances[index][16], colours[index == 0u ? ties[tie].first_colour : ties[tie].second_colour],
                    4u * sizeof(float));
            }
            for (uint32_t surface = 0u; surface < 2u; ++surface) {
                if ((render == 2u && surface == 1u) || (render == 3u && surface == 0u)) {
                    continue;
                }
                BTBHGPUSceneGeometryBatch batch = base_batch();
                batch.custom_mesh = smoke->plate;
                batch.first_instance = surface;
                batch.depth_compare = surface == 1u ? ties[tie].second_compare : BTBH_GPU_SCENE_DEPTH_LESS;
                const bool flagged = surface == 0u ? ties[tie].first_flagged : ties[tie].second_flagged;
                if (render == 1u && flagged) {
                    batch.flags2 = (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS;
                }
                batches[batch_count++] = batch;
            }
            BTBHGPUSceneReport report;
            const BTBHGPUResult status = btbh_gpu_window_scene_present_instances(smoke->window, SHADER_ARGUMENTS,
                WIDTH, HEIGHT, camera.view_projection, camera.right, camera.up, camera.position, &lighting, &post,
                &instances[0][0], 2u, 2u, batches, batch_count, 23u, 41u, 67u, 255u, &report);
            if (status != BTBH_GPU_OK) {
                fprintf(stderr, "tie: %s\n", report.message);
            }
            assert(status == BTBH_GPU_OK);
            BTBHGPUTextureReport copied;
            assert(btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->frame, &copied) == BTBH_GPU_OK);
            renders[render] = read_texture(smoke->window, smoke->frame);
        }
        const uint32_t pixel_count = WIDTH * HEIGHT;
        const uint32_t covered = pixels_not(renders[2], pixel_count, renders[3]);
        if (covered <= pixel_count / 20u) {
            fprintf(stderr, "tie, %s: the surfaces cover %u pixels\n", ties[tie].name, covered);
        }
        assert(covered > pixel_count / 20u);
        /* Without the prepass the first shows (but the LESS_EQUAL decal: the second). */
        const uint32_t without = differing_pixels(renders[0],
            ties[tie].second_compare == BTBH_GPU_SCENE_DEPTH_LESS_EQUAL ? renders[3] : renders[2], pixel_count);
        const uint32_t with = differing_pixels(renders[1], ties[tie].second_shows_with_prepass ? renders[3] : renders[2],
            pixel_count);
        printf("tie, %s: without the prepass %u pixels off the expected surface, with it %u (of %u that differ)\n",
            ties[tie].name, without, with, covered);
        assert(without == 0u && with == 0u);
        for (uint32_t render = 0u; render < 4u; ++render) {
            free(renders[render]);
        }
    }
}

/* The stencil (RFC 0016 decision 7), and the proof that the opaque pass tests against the prepass's depth: a stencil
   writer hidden behind a wall, drawn before it, then a box drawn over both with depth ALWAYS where the stencil isn't
   marked. Without the bit the writer marks its shape (the box is cut there); with the wall flagged the writer fails
   against the wall's prepassed depth and marks nothing, so the frame is the one without the writer. (A frame whose
   opaque pass cleared the depth again would be the first.) */
static void check_stencil(SmokeWindow *smoke) {
    static const float colours[3][4] = {
        { 0.9f, 0.2f, 0.2f, 1.0f }, { 0.6f, 0.6f, 0.62f, 1.0f }, { 0.2f, 0.4f, 0.9f, 1.0f },
    };
    const float eye[3] = { 0.0f, 3.0f, 2.2f };
    const float centre[3] = { 0.0f, 0.3f, 0.0f };
    const SmokeCamera camera = look_at(eye, centre, (float)WIDTH / (float)HEIGHT, CAMERA_NEAR, CAMERA_FAR, 0.0f);
    BTBHGPUSceneLighting lighting = scene_lighting();
    lighting.directional_shadow_enabled = 0u;
    SceneOptions options;
    memset(&options, 0, sizeof(options));
    options.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
    const BTBHGPUScenePost post = scene_post(&options);
    uint8_t *renders[3];
    for (uint32_t render = 0u; render < 3u; ++render) {
        /* 0: unflagged, 1: the wall flagged, 2: unflagged without the writer. */
        float instances[3][FLOATS];
        memset(instances, 0, sizeof(instances));
        const float places[3][6] = {
            { 0.0f, 0.2f, -0.6f, 0.4f, 0.4f, 0.4f },     /* the writer, behind the wall */
            { 0.0f, 0.75f, 0.0f, 2.5f, 1.5f, 0.2f },     /* the wall */
            { 0.0f, 0.6f, 0.6f, 1.2f, 1.2f, 0.1f },      /* the box over both */
        };
        for (uint32_t index = 0u; index < 3u; ++index) {
            instances[index][0] = places[index][3];
            instances[index][5] = places[index][4];
            instances[index][10] = places[index][5];
            instances[index][12] = places[index][0];
            instances[index][13] = places[index][1];
            instances[index][14] = places[index][2];
            instances[index][15] = 1.0f;
            memcpy(&instances[index][16], colours[index], 4u * sizeof(float));
        }
        BTBHGPUSceneGeometryBatch batches[3];
        uint32_t batch_count = 0u;
        if (render != 2u) {
            BTBHGPUSceneGeometryBatch writer = base_batch();
            writer.custom_mesh = smoke->cube;
            writer.first_instance = 0u;
            writer.stencil_reference = 1u;
            writer.stencil_mask = 0xffu;
            batches[batch_count++] = writer;
        }
        BTBHGPUSceneGeometryBatch wall = base_batch();
        wall.custom_mesh = smoke->cube;
        wall.first_instance = 1u;
        if (render == 1u) {
            wall.flags2 = (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS;
        }
        batches[batch_count++] = wall;
        BTBHGPUSceneGeometryBatch skipper = base_batch();
        skipper.custom_mesh = smoke->cube;
        skipper.first_instance = 2u;
        skipper.depth_compare = BTBH_GPU_SCENE_DEPTH_ALWAYS;
        skipper.stencil_compare = BTBH_GPU_SCENE_DEPTH_NOT_EQUAL;
        skipper.stencil_pass = BTBH_GPU_SCENE_STENCIL_KEEP;
        skipper.stencil_reference = 1u;
        skipper.stencil_mask = 0xffu;
        batches[batch_count++] = skipper;
        BTBHGPUSceneReport report;
        const BTBHGPUResult status = btbh_gpu_window_scene_present_instances(smoke->window, SHADER_ARGUMENTS, WIDTH,
            HEIGHT, camera.view_projection, camera.right, camera.up, camera.position, &lighting, &post,
            &instances[0][0], 3u, 3u, batches, batch_count, 23u, 41u, 67u, 255u, &report);
        if (status != BTBH_GPU_OK) {
            fprintf(stderr, "stencil: %s\n", report.message);
        }
        assert(status == BTBH_GPU_OK);
        assert(report.draw_call_count - report.primitive_draw_count == (render == 1u ? 1u : 0u));
        BTBHGPUTextureReport copied;
        assert(btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->frame, &copied) == BTBH_GPU_OK);
        renders[render] = read_texture(smoke->window, smoke->frame);
    }
    const uint32_t marked = differing_pixels(renders[0], renders[2], WIDTH * HEIGHT);
    const uint32_t flagged = differing_pixels(renders[1], renders[2], WIDTH * HEIGHT);
    printf("stencil: the hidden writer marks %u pixels without the bit; with the wall prepassed %u (the frame without "
        "the writer)\n", marked, flagged);
    if (flagged != 0u) {
        dump("stencil-plain", renders[0], WIDTH, HEIGHT);
        dump("stencil-prepass", renders[1], WIDTH, HEIGHT);
        dump("stencil-nowriter", renders[2], WIDTH, HEIGHT);
    }
    assert(marked > 40u);
    assert(flagged == 0u);
    for (uint32_t render = 0u; render < 3u; ++render) {
        free(renders[render]);
    }
}

/* RFC 0016's hole finder, BTBH_DEBUG_PREPASS=1, in the flagged window (the plain chain: nothing that spreads a pixel):
   - the city with the prepass draws as without the variable but where nothing covers a pixel (the sky past the
     ground's edge), which turns magenta: no magenta inside a surface (no hole), and nothing else changes;
   - without a prepass (BTBH_GPU_SCENE_PREPASS=0) the variable changes nothing;
   - a flagged plate whose instance alpha is below 0, which the scene shader discards unflagged (the ground shows
     through), is kept flagged: no magenta, drawn as the unflagged plate with alpha 0. (check_finders makes real holes.) */
static void check_hole_finder(SmokeWindow *smoke) {
    const uint32_t pixel_count = WIDTH * HEIGHT;
    for (uint32_t switched = 0u; switched < 2u; ++switched) {
        set_env("BTBH_GPU_SCENE_PREPASS", switched == 1u ? "0" : NULL);
        Frame frame;
        memset(&frame, 0, sizeof(frame));
        frame.options.chain = CHAIN_PLAIN;
        frame.options.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
        frame.options.prepass = true;
        frame.angle[0] = 0.5f;
        Result normal;
        Result debug;
        frame_pixels(smoke, &frame, &normal);
        set_env("BTBH_DEBUG_PREPASS", "1");
        frame_pixels(smoke, &frame, &debug);
        set_env("BTBH_DEBUG_PREPASS", NULL);
        if (switched == 1u) {
            assert(differing_pixels(normal.pixels, debug.pixels, pixel_count) == 0u);
            free_result(&normal);
            free_result(&debug);
            continue;
        }
        /* The top-left pixel lies past the ground's edge: the clear colour, and magenta in the debug frame. (The output
           pass dithers a flat colour by a level or so: a pixel within DITHER of the clear colour is the sky.) */
        const uint8_t *background = normal.pixels;
        const uint8_t *magenta = debug.pixels;
        assert(memcmp(background, magenta, 4u) != 0);
        assert(magenta[0] > 200u && magenta[1] < 60u && magenta[2] > 200u);
        uint32_t sky = 0u;
        uint32_t other = 0u;
        for (uint32_t index = 0u; index < pixel_count; ++index) {
            const uint8_t *was = normal.pixels + index * 4u;
            const uint8_t *now = debug.pixels + index * 4u;
            if (level_difference(was, background) <= DITHER) {
                const bool turned = level_difference(now, magenta) <= DITHER + 1;
                sky += turned ? 1u : 0u;
                other += turned ? 0u : 1u;
            } else {
                other += memcmp(now, was, 4u) == 0 ? 0u : 1u;
            }
        }
        printf("hole finder: the city with the prepass, %u pixels magenta (the sky past the ground), %u others changed\n",
            sky, other);
        if (other != 0u) {
            dump("holefinder-normal", normal.pixels, WIDTH, HEIGHT);
            dump("holefinder-debug", debug.pixels, WIDTH, HEIGHT);
        }
        assert(sky > 0u && other == 0u);
        free_result(&normal);
        free_result(&debug);
    }
    set_env("BTBH_GPU_SCENE_PREPASS", NULL);
    /* A plate whose instance alpha is -1, below the scene shader's cut-off 0. Unflagged, the shader discards it and the
       ground shows through. Flagged, the prepass has drawn its depth, so the opaque pass keeps its fragments (it pushes
       the cut-off as -FLT_MAX): no hole and no magenta; the plate draws, as the unflagged plate with alpha 0 does. */
    const float eye[3] = { 0.0f, 3.0f, 2.2f };
    const float centre[3] = { 0.0f, 0.0f, 0.0f };
    const SmokeCamera camera = look_at(eye, centre, (float)WIDTH / (float)HEIGHT, CAMERA_NEAR, CAMERA_FAR, 0.0f);
    BTBHGPUSceneLighting lighting = scene_lighting();
    lighting.directional_shadow_enabled = 0u;
    SceneOptions options;
    memset(&options, 0, sizeof(options));
    options.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
    const BTBHGPUScenePost post = scene_post(&options);
    uint32_t magenta_counts[4];
    uint8_t *plate_pixels[4] = { NULL, NULL, NULL, NULL };
    for (uint32_t render = 0u; render < 4u; ++render) {
        /* 0: the plate unflagged (the ground shows through it), 1: flagged, 2: flagged with the hole finder, 3: the
           plate unflagged with alpha 0 (drawn). */
        float instances[2][FLOATS];
        memset(instances, 0, sizeof(instances));
        instances[0][0] = 12.0f;
        instances[0][5] = 0.5f;
        instances[0][10] = 12.0f;
        instances[0][13] = -0.25f;
        instances[1][0] = 2.0f;
        instances[1][5] = 1.0f;
        instances[1][10] = 2.0f;
        instances[1][13] = 0.3f;
        for (uint32_t index = 0u; index < 2u; ++index) {
            instances[index][15] = 1.0f;
            instances[index][16] = 0.6f;
            instances[index][17] = 0.6f;
            instances[index][18] = 0.55f;
            instances[index][19] = 1.0f;
        }
        /* (The plate red, the ground grey: the plate shows where it draws.) */
        instances[1][17] = 0.25f;
        instances[1][18] = 0.2f;
        instances[1][19] = render == 3u ? 0.0f : -1.0f;
        BTBHGPUSceneGeometryBatch batches[2];
        batches[0] = base_batch();
        batches[0].custom_mesh = smoke->plate;
        batches[0].first_instance = 1u;
        if (render == 1u || render == 2u) {
            batches[0].flags2 = (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS;
        }
        batches[1] = base_batch();
        batches[1].custom_mesh = smoke->cube;
        batches[1].first_instance = 0u;
        set_env("BTBH_DEBUG_PREPASS", render == 2u ? "1" : NULL);
        BTBHGPUSceneReport report;
        assert(btbh_gpu_window_scene_present_instances(smoke->window, SHADER_ARGUMENTS, WIDTH, HEIGHT,
            camera.view_projection, camera.right, camera.up, camera.position, &lighting, &post, &instances[0][0], 2u,
            2u, batches, 2u, 23u, 41u, 67u, 255u, &report) == BTBH_GPU_OK);
        set_env("BTBH_DEBUG_PREPASS", NULL);
        BTBHGPUTextureReport copied;
        assert(btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->frame, &copied) == BTBH_GPU_OK);
        uint8_t *pixels = read_texture(smoke->window, smoke->frame);
        magenta_counts[render] = 0u;
        for (uint32_t index = 0u; index < pixel_count; ++index) {
            const uint8_t *pixel = pixels + index * 4u;
            magenta_counts[render] += pixel[0] > 200u && pixel[1] < 60u && pixel[2] > 200u ? 1u : 0u;
        }
        plate_pixels[render] = pixels;
    }
    const uint32_t against_zero = differing_pixels(plate_pixels[1], plate_pixels[3], pixel_count);
    const uint32_t against_discarded = differing_pixels(plate_pixels[1], plate_pixels[0], pixel_count);
    printf("negative alpha: a flagged plate with instance alpha -1 shows %u magenta pixels with the hole finder; it "
        "draws as the unflagged plate with alpha 0 (%u pixels differ), where the unflagged plate with alpha -1 is "
        "discarded (%u pixels differ: the ground through it)\n", magenta_counts[2], against_zero, against_discarded);
    if (against_zero != 0u || magenta_counts[2] != 0u) {
        dump("negative-alpha-flagged", plate_pixels[1], WIDTH, HEIGHT);
        dump("negative-alpha-finder", plate_pixels[2], WIDTH, HEIGHT);
        dump("negative-alpha-zero", plate_pixels[3], WIDTH, HEIGHT);
    }
    assert(magenta_counts[0] == 0u && magenta_counts[1] == 0u && magenta_counts[2] == 0u && magenta_counts[3] == 0u);
    assert(against_zero == 0u);
    assert(against_discarded > pixel_count / 20u);
    for (uint32_t render = 0u; render < 4u; ++render) {
        free(plate_pixels[render]);
    }
}

/* The two finders, in the flagged window (the plain chain; one window, so each pair is presented back to back, which
   the plain chain draws the same, checked first):
   - BTBH_DEBUG_PREPASS=2 draws the prepassed batches in the opaque pass with depth writes (the ordinary LESS_EQUAL
     pipelines). Where the passes agree that writes the depth already there: the frame is the normal one to the byte,
     the ground first and last (ties included: both LESS_EQUAL);
   - with the prepass's view moved by MISMATCH_PIXELS (the test-only offset: the passes disagree, as a driver that
     doesn't hold the position invariant would make them), BTBH_DEBUG_PREPASS=1 shows magenta inside the city (holes:
     the prepass covers pixels the opaque pass doesn't, or its depth came out nearer), and the BTBH_DEBUG_PREPASS=2 frame
     differs from the normal one (erosion: the opaque pass shades an edge pixel the prepass didn't cover, keeps no
     depth there without writes, and the ground drawn after it shows through; with writes the edge stays). */
#define MISMATCH_PIXELS 0.6f

static void check_finders(SmokeWindow *smoke) {
    const uint32_t pixel_count = WIDTH * HEIGHT;
    for (uint32_t ground_first = 0u; ground_first < 2u; ++ground_first) {
        Frame frame = frame_default();
        frame.options.chain = CHAIN_PLAIN;
        frame.options.prepass = true;
        frame.options.ground_first = ground_first == 1u;
        frame.angle[0] = 0.5f;
        Result first;
        Result erosion;
        Result again;
        frame_pixels(smoke, &frame, &first);
        set_env("BTBH_DEBUG_PREPASS", "2");
        frame_pixels(smoke, &frame, &erosion);
        set_env("BTBH_DEBUG_PREPASS", NULL);
        frame_pixels(smoke, &frame, &again);
        assert(differing_pixels(first.pixels, again.pixels, pixel_count) == 0u);
        const uint32_t differing = differing_pixels(first.pixels, erosion.pixels, pixel_count);
        printf("erosion finder, the ground %s: the BTBH_DEBUG_PREPASS=2 frame differs from the normal one in %u pixels\n",
            ground_first == 1u ? "first" : "last", differing);
        if (differing != 0u) {
            dump("erosion-normal", first.pixels, WIDTH, HEIGHT);
            dump("erosion-finder", erosion.pixels, WIDTH, HEIGHT);
        }
        assert(differing == 0u);
        assert(erosion.report.draw_call_count == first.report.draw_call_count);
        free_result(&first);
        free_result(&erosion);
        free_result(&again);
    }
    /* The mismatch. The sky (past the ground's edge) is magenta in the hole finder's frame either way: what counts is
       magenta where the normal frame without the mismatch isn't sky. */
    Frame frame = frame_default();
    frame.options.chain = CHAIN_PLAIN;
    frame.options.prepass = true;
    frame.angle[0] = 0.5f;
    Result clean;
    frame_pixels(smoke, &frame, &clean);
    const uint8_t *background = clean.pixels;
    btbh_gpu_scene_set_prepass_test_offset(2.0f * MISMATCH_PIXELS / (float)WIDTH);
    Result normal;
    Result holes;
    Result erosion;
    frame_pixels(smoke, &frame, &normal);
    set_env("BTBH_DEBUG_PREPASS", "1");
    frame_pixels(smoke, &frame, &holes);
    set_env("BTBH_DEBUG_PREPASS", "2");
    frame_pixels(smoke, &frame, &erosion);
    set_env("BTBH_DEBUG_PREPASS", NULL);
    btbh_gpu_scene_set_prepass_test_offset(0.0f);
    uint32_t magenta_inside = 0u;
    for (uint32_t index = 0u; index < pixel_count; ++index) {
        const uint8_t *pixel = holes.pixels + index * 4u;
        const bool magenta = pixel[0] > 200u && pixel[1] < 60u && pixel[2] > 200u;
        magenta_inside += magenta && level_difference(clean.pixels + index * 4u, background) > DITHER ? 1u : 0u;
    }
    const uint32_t eroded = differing_pixels(normal.pixels, erosion.pixels, pixel_count);
    const uint32_t against_clean = differing_pixels(normal.pixels, clean.pixels, pixel_count);
    printf("finders against a mismatch of %.1f pixels: the hole finder shows %u magenta pixels inside the city, the "
        "erosion finder's frame differs from the normal one in %u pixels (the normal frame from the clean one in %u)\n",
        (double)MISMATCH_PIXELS, magenta_inside, eroded, against_clean);
    dump("mismatch-normal", normal.pixels, WIDTH, HEIGHT);
    dump("mismatch-holes", holes.pixels, WIDTH, HEIGHT);
    dump("mismatch-erosion", erosion.pixels, WIDTH, HEIGHT);
    assert(magenta_inside > 0u);
    assert(eroded > 0u);
    /* (The offset is off again: the next frame is the clean one.) */
    Result after;
    frame_pixels(smoke, &frame, &after);
    assert(differing_pixels(after.pixels, clean.pixels, pixel_count) == 0u);
    free_result(&after);
    free_result(&clean);
    free_result(&normal);
    free_result(&holes);
    free_result(&erosion);
}

typedef struct RefusalCase {
    const char *name;
    void (*apply)(BTBHGPUSceneGeometryBatch *batch, const Scene *scene, uint32_t *index);
} RefusalCase;

static void refuse_transparent(BTBHGPUSceneGeometryBatch *batches, const Scene *scene, uint32_t *index) {
    *index = scene->transparent_batch;
    (void)batches;
}
static void refuse_refract(BTBHGPUSceneGeometryBatch *batches, const Scene *scene, uint32_t *index) {
    *index = scene->refract_batch;
    (void)batches;
}
static void refuse_less_equal(BTBHGPUSceneGeometryBatch *batches, const Scene *scene, uint32_t *index) {
    *index = scene->decal_batch;
    (void)batches;
}
static void refuse_stencil(BTBHGPUSceneGeometryBatch *batches, const Scene *scene, uint32_t *index) {
    *index = scene->stencil_batch;
    (void)batches;
}
static void refuse_alpha_cut(BTBHGPUSceneGeometryBatch *batches, const Scene *scene, uint32_t *index) {
    *index = scene->alpha_cut_batch;
    (void)batches;
}
static void refuse_dissolve(BTBHGPUSceneGeometryBatch *batches, const Scene *scene, uint32_t *index) {
    *index = scene->dissolve_batch;
    (void)batches;
}
static void refuse_shatter(BTBHGPUSceneGeometryBatch *batches, const Scene *scene, uint32_t *index) {
    *index = scene->dissolve_batch;
    batches[*index].surface_variant = BTBH_GPU_SCENE_SURFACE_SHATTER;
}
static void refuse_skinned(BTBHGPUSceneGeometryBatch *batches, const Scene *scene, uint32_t *index) {
    *index = scene->skinned_batch;
    (void)batches;
}
static void refuse_dug(BTBHGPUSceneGeometryBatch *batches, const Scene *scene, uint32_t *index) {
    /* (A stand-in the refusal comes before: nothing reads a terrain through it.) */
    static const int stand_in = 0;
    *index = scene->wall_batch;
    batches[*index].dug_by = (const BTBHGPUSdfTerrain *)(const void *)&stand_in;
}

/* Each batch the prepass can't draw, flagged, fails the present naming it; the next present draws. Since 0.21.0 the
   prewarm takes it, prewarming it without the bit (check_prewarm_dropped has what that makes); 0.20.0 refused it there
   too. */
static void check_refusals(SmokeWindow *smoke) {
    static const RefusalCase cases[] = {
        { "transparent", refuse_transparent },
        { "refracting", refuse_refract },
        { "LESS_EQUAL", refuse_less_equal },
        { "a stencil writer", refuse_stencil },
        { "alpha_cutoff", refuse_alpha_cut },
        { "DISSOLVE", refuse_dissolve },
        { "SHATTER", refuse_shatter },
        { "a skinned model", refuse_skinned },
        { "dug_by", refuse_dug },
    };
    static Scene scene;
    uint32_t refused = 0u;
    uint32_t prewarmed = 0u;
    for (uint32_t switched = 0u; switched < 2u; ++switched) {
        set_env("BTBH_GPU_SCENE_PREPASS", switched == 1u ? "0" : NULL);
        for (uint32_t index = 0u; index < sizeof(cases) / sizeof(cases[0]); ++index) {
            SceneOptions options;
            memset(&options, 0, sizeof(options));
            options.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
            options.prepass = true;
            build_scene(smoke, &options, &scene);
            uint32_t batch_index = UINT32_MAX;
            cases[index].apply(scene.batches, &scene, &batch_index);
            scene.batches[batch_index].flags2 |= (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS;
            const SmokeCamera camera = city_camera(0.4f, (float)WIDTH / (float)HEIGHT);
            BTBHGPUSceneReport report;
            BTBHGPUResult status = btbh_gpu_window_scene_present_instances(smoke->window, SHADER_ARGUMENTS, WIDTH,
                HEIGHT, camera.view_projection, camera.right, camera.up, camera.position, &scene.lighting,
                &scene.post, &scene.instances[0][0], scene.instance_count, scene.instance_count, scene.batches,
                scene.batch_count, 23u, 41u, 67u, 255u, &report);
            char named[64];
            (void)snprintf(named, sizeof(named), "GPU scene batch %u: flags2 DEPTH_PREPASS", batch_index);
            if (status != BTBH_GPU_INVALID_ARGUMENT || strstr(report.message, named) == NULL) {
                fprintf(stderr, "refusal (%s): %d %s\n", cases[index].name, (int)status, report.message);
            }
            assert(status == BTBH_GPU_INVALID_ARGUMENT);
            assert(strstr(report.message, named) != NULL);
            assert(report.draw_call_count == 0u);
            if (switched == 0u && index == 0u) {
                printf("refused: %s\n", report.message);
            }
            refused += 1u;
            /* (Not with dug_by's stand-in, which isn't a terrain: a prewarm that goes on reads it.) */
            if (cases[index].apply != refuse_dug) {
                status = btbh_gpu_window_scene_prewarm(smoke->window, SHADER_ARGUMENTS, WIDTH, HEIGHT, &scene.lighting,
                    &scene.post, scene.batches, scene.batch_count, &report);
                if (status != BTBH_GPU_OK) {
                    fprintf(stderr, "prewarm (%s): %d %s\n", cases[index].name, (int)status, report.message);
                }
                assert(status == BTBH_GPU_OK);
                prewarmed += 1u;
            }
            /* No frame is left waiting: the next present draws (without the bit there, and undug). */
            scene.batches[batch_index].flags2 &= (uint8_t)~BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS;
            scene.batches[batch_index].dug_by = NULL;
            status = btbh_gpu_window_scene_present_instances(smoke->window, SHADER_ARGUMENTS, WIDTH, HEIGHT,
                camera.view_projection, camera.right, camera.up, camera.position, &scene.lighting, &scene.post,
                &scene.instances[0][0], scene.instance_count, scene.instance_count, scene.batches, scene.batch_count,
                23u, 41u, 67u, 255u, &report);
            if (status != BTBH_GPU_OK) {
                fprintf(stderr, "after the refusal (%s): %s\n", cases[index].name, report.message);
            }
            assert(status == BTBH_GPU_OK);
            BTBHGPUTextureReport copied;
            assert(btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->frame, &copied) == BTBH_GPU_OK);
        }
    }
    set_env("BTBH_GPU_SCENE_PREPASS", NULL);
    printf("refusals: %u presents refused, naming the batch (with BTBH_GPU_SCENE_PREPASS=0 too); each next present "
        "drew; %u prewarms of the same batches passed (the bit dropped)\n", refused, prewarmed);
    assert(prewarmed == refused - 2u);
}

/* The lazy creation log's entries since the last report: graphics pipelines (those of the prepass, a scene vertex shader
   with production_shadow_fast.frag and no colour target, apart; and the scene's opaque ones with depth LESS_EQUAL) and
   shaders. entries: all of them, to tell that none was dropped (the window keeps BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY
   between reports). The counts are the same on every backend: the prepass's pipelines have no colour target on Metal
   too (its render pass binds none). The log names a pipeline's shaders from a table of the shaders made by handle;
   until 0.20.0 a Metal shader made at a released one's address (SDL's Metal backend frees a shader at its release)
   kept the old file's name there, and the Mac's run counted opaque pipelines as the prepass's
   (btbh_gpu_lazy_creation_smoke checks the table). */
typedef struct Creations {
    uint32_t entries;
    uint32_t pipelines;
    uint32_t prepass_pipelines;
    uint32_t less_equal_pipelines;   /* LESS_EQUAL without depth writes: the prepassed batches' opaque ones */
    uint32_t written_less_equal;     /* LESS_EQUAL with depth writes (an unflagged overlay's) */
    uint32_t shaders;
} Creations;

static Creations read_creations(BTBHGPUWindow *window) {
    Creations creations;
    memset(&creations, 0, sizeof(creations));
    static BTBHGPULazyCreationEntry entries[BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY];
    uint32_t count = 0u;
    do {
        assert(btbh_gpu_window_lazy_creation_report(window, entries, BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY, &count) ==
            BTBH_GPU_OK);
        creations.entries += count;
        for (uint32_t index = 0u; index < count; ++index) {
            if (entries[index].kind == BTBH_GPU_LAZY_CREATION_GRAPHICS_PIPELINE) {
                creations.pipelines += 1u;
                if (strstr(entries[index].name, "vs=production_model") != NULL &&
                    strstr(entries[index].name, "fs=production_shadow_fast.frag") != NULL) {
                    creations.prepass_pipelines += 1u;
                    assert(strstr(entries[index].name, "colors=") == NULL);
                    assert(entries[index].prewarm_covers == 1u);
                } else if (strstr(entries[index].name, "vs=production_model") != NULL &&
                    strstr(entries[index].name, " depth=le cull") != NULL) {
                    creations.less_equal_pipelines += 1u;
                    assert(entries[index].prewarm_covers == 1u);
                } else if (strstr(entries[index].name, " depth=le+w") != NULL) {
                    creations.written_less_equal += 1u;
                }
            } else if (entries[index].kind == BTBH_GPU_LAZY_CREATION_SHADER) {
                creations.shaders += 1u;
            }
        }
    } while (count == BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY);
    return creations;
}

static BTBHGPUSceneView split_view(float angle, bool second) {
    BTBHGPUSceneView view;
    memset(&view, 0, sizeof(view));
    const SmokeCamera camera = city_camera(angle, (float)WIDTH / (float)HEIGHT);
    memcpy(view.view_projection, camera.view_projection, sizeof(view.view_projection));
    memcpy(view.right, camera.right, sizeof(view.right));
    memcpy(view.up, camera.up, sizeof(view.up));
    memcpy(view.position, camera.position, sizeof(view.position));
    const float right[3] = { 1.0f, 0.0f, -0.5f * (float)WIDTH };
    const float left[3] = { -1.0f, 0.0f, 0.5f * (float)WIDTH };
    memcpy(view.clip, second ? left : right, sizeof(view.clip));
    return view;
}

/* The prepass's pipelines, in fresh windows with the lazy creation log on, the scene's settings prewarmed first without
   the bits (so that the log holds only what the bits add):
   - way 0: a flagged present makes the prepass's pipelines, one for each vertex shader and cull mode the flagged
     batches use (production_model.vert with BACK and NONE, _detail_table with BACK, _lift with BACK and FRONT,
     _detail_table_lift with BACK), and the flagged batches' opaque pipelines, LESS_EQUAL without depth writes, one for
     each fragment shader (the cover's or not), vertex shader and cull mode they draw with (the walls' table with BACK,
     plain and covered; production_model.vert with NONE and BACK; _lift with BACK and FRONT; _detail_table_lift with
     BACK), nothing else;
   - way 1: after btbh_gpu_window_scene_prewarm with the flagged batches (which makes them; a second call makes
     nothing), a flagged present makes no shader and no pipeline;
   - way 2: with BTBH_GPU_SCENE_PREPASS=0 a flagged present makes nothing (the bit ignored: the unflagged pipelines);
   - way 3: the split: after btbh_gpu_window_scene_prewarm_views with the flagged batches, present_views makes nothing;
   - way 4: renders into a target (their own runtime): after btbh_gpu_window_scene_prewarm_render_to_target with the
     flagged batches, which makes the same pipelines there, a render to the target makes nothing. */
static void check_prewarm(BTBHGPUDevice *device) {
    static Scene scene;
    static Scene unflagged;
    SceneOptions options;
    memset(&options, 0, sizeof(options));
    options.chain = CHAIN_SSAO_SSR;
    options.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
    const SmokeCamera camera = city_camera(0.4f, (float)WIDTH / (float)HEIGHT);
    const uint32_t expected_pipelines = 6u;
    const uint32_t expected_opaque = 7u;
    for (uint32_t way = 0u; way < 5u; ++way) {
        SmokeWindow smoke;
        open_window(&smoke, device, "BTBH prepass smoke (prewarm)");
        const SmokeCamera target_camera = city_camera(0.6f, 1.0f);
        options.prepass = false;
        build_scene(&smoke, &options, &unflagged);
        options.prepass = true;
        build_scene(&smoke, &options, &scene);
        BTBHGPUSceneView views[2] = { split_view(0.3f, false), split_view(1.3f, true) };
        BTBHGPUSceneReport report;
        /* The scene's settings without the bits. */
        BTBHGPUResult status = way == 3u
            ? btbh_gpu_window_scene_prewarm_views(smoke.window, SHADER_ARGUMENTS, WIDTH, HEIGHT, views, 2u,
                &unflagged.lighting, &unflagged.post, unflagged.batches, unflagged.batch_count, &report)
            : (way == 4u
                ? btbh_gpu_window_scene_prewarm_render_to_target(smoke.window, smoke.target, SHADER_ARGUMENTS,
                    TARGET_SIZE, TARGET_SIZE, &unflagged.lighting, &unflagged.post, unflagged.batches,
                    unflagged.batch_count, &report)
                : btbh_gpu_window_scene_prewarm(smoke.window, SHADER_ARGUMENTS, WIDTH, HEIGHT, &unflagged.lighting,
                    &unflagged.post, unflagged.batches, unflagged.batch_count, &report));
        assert(status == BTBH_GPU_OK);
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 1u);
        (void)read_creations(smoke.window);
        set_env("BTBH_GPU_SCENE_PREPASS", way == 2u ? "0" : NULL);
        if (way == 1u || way == 3u || way == 4u) {
            for (uint32_t call = 0u; call < 2u; ++call) {
                status = way == 1u
                    ? btbh_gpu_window_scene_prewarm(smoke.window, SHADER_ARGUMENTS, WIDTH, HEIGHT, &scene.lighting,
                        &scene.post, scene.batches, scene.batch_count, &report)
                    : (way == 3u
                        ? btbh_gpu_window_scene_prewarm_views(smoke.window, SHADER_ARGUMENTS, WIDTH, HEIGHT, views, 2u,
                            &scene.lighting, &scene.post, scene.batches, scene.batch_count, &report)
                        : btbh_gpu_window_scene_prewarm_render_to_target(smoke.window, smoke.target, SHADER_ARGUMENTS,
                            TARGET_SIZE, TARGET_SIZE, &scene.lighting, &scene.post, scene.batches, scene.batch_count,
                            &report));
                if (status != BTBH_GPU_OK) {
                    fprintf(stderr, "prewarm: %s\n", report.message);
                }
                assert(status == BTBH_GPU_OK);
                printf("prewarm%s with the bits, call %u: made %u GPU objects\n",
                    way == 3u ? "_views" : (way == 4u ? "_render_to_target" : ""), call, report.prewarm_created_count);
                assert(call == 0u ? report.prewarm_created_count == expected_pipelines + expected_opaque :
                    report.prewarm_created_count == 0u);
            }
            (void)read_creations(smoke.window);
        }
        BTBHGPUSceneViewReport view_reports[2];
        if (way == 3u) {
            status = btbh_gpu_window_scene_present_views(smoke.window, SHADER_ARGUMENTS, WIDTH, HEIGHT, views, 2u,
                &scene.lighting, &scene.post, &scene.instances[0][0], scene.instance_count, scene.instance_count,
                scene.batches, NULL, NULL, scene.batch_count, 23u, 41u, 67u, 255u, view_reports, &report);
        } else if (way == 4u) {
            status = btbh_gpu_window_scene_render_to_target_view(smoke.window, smoke.target, SHADER_ARGUMENTS,
                TARGET_SIZE, TARGET_SIZE, target_camera.view_projection, target_camera.right, target_camera.up,
                target_camera.position, &scene.lighting, &scene.post, &scene.instances[0][0], scene.instance_count,
                scene.instance_count, scene.batches, NULL, NULL, scene.batch_count, 23u, 41u, 67u, 255u, NULL,
                &report);
        } else {
            status = btbh_gpu_window_scene_present_instances(smoke.window, SHADER_ARGUMENTS, WIDTH, HEIGHT,
                camera.view_projection, camera.right, camera.up, camera.position, &scene.lighting, &scene.post,
                &scene.instances[0][0], scene.instance_count, scene.instance_count, scene.batches, scene.batch_count,
                23u, 41u, 67u, 255u, &report);
        }
        if (status != BTBH_GPU_OK) {
            fprintf(stderr, "present: %s\n", report.message);
        }
        assert(status == BTBH_GPU_OK);
        const Creations creations = read_creations(smoke.window);
        printf("prewarm way %u: the flagged present made %u pipelines (%u of the prepass, %u opaque ones LESS_EQUAL "
            "without depth writes, %u with) and %u shaders (%u entries); %u prepass draws\n", way, creations.pipelines,
            creations.prepass_pipelines, creations.less_equal_pipelines, creations.written_less_equal, creations.shaders,
            creations.entries, report.draw_call_count - report.primitive_draw_count);
        assert(creations.entries < BTBH_GPU_LAZY_CREATION_WINDOW_CAPACITY);
        if (way == 0u) {
            assert(creations.prepass_pipelines == expected_pipelines);
            assert(creations.less_equal_pipelines == expected_opaque);
            assert(creations.written_less_equal == 0u);
            assert(creations.pipelines == creations.prepass_pipelines + creations.less_equal_pipelines);
            assert(report.draw_call_count > report.primitive_draw_count);
        } else {
            assert(creations.pipelines == 0u && creations.shaders == 0u);
            assert(way == 2u ? report.draw_call_count == report.primitive_draw_count :
                report.draw_call_count > report.primitive_draw_count);
        }
        if (way != 4u) {
            BTBHGPUTextureReport copied;
            assert(btbh_gpu_window_copy_pending_scene_texture(smoke.window, smoke.frame, &copied) == BTBH_GPU_OK);
        }
        set_env("BTBH_GPU_SCENE_PREPASS", NULL);
        close_window(&smoke);
    }
    printf("prewarm: the bits add the prepass's %u pipelines and %u opaque ones without depth writes; the prewarms make "
        "them (a present then makes nothing); BTBH_GPU_SCENE_PREPASS=0 adds nothing\n", expected_pipelines,
        expected_opaque);
}

/* A prewarm of `scene` into the window's frames (to_target false) or for renders into its target. */
static BTBHGPUResult prewarm_scene(SmokeWindow *smoke, const Scene *scene, bool to_target, BTBHGPUSceneReport *report) {
    return to_target
        ? btbh_gpu_window_scene_prewarm_render_to_target(smoke->window, smoke->target, SHADER_ARGUMENTS, TARGET_SIZE,
            TARGET_SIZE, &scene->lighting, &scene->post, scene->batches, scene->batch_count, report)
        : btbh_gpu_window_scene_prewarm(smoke->window, SHADER_ARGUMENTS, WIDTH, HEIGHT, &scene->lighting, &scene->post,
            scene->batches, scene->batch_count, report);
}

/* A present of `scene` (to_target false: the window's frame, copied out so that none waits) or a render into the
   window's target. */
static BTBHGPUResult draw_scene(SmokeWindow *smoke, const Scene *scene, bool to_target, BTBHGPUSceneReport *report) {
    BTBHGPUResult status;
    if (to_target) {
        const SmokeCamera camera = city_camera(0.6f, 1.0f);
        status = btbh_gpu_window_scene_render_to_target_view(smoke->window, smoke->target, SHADER_ARGUMENTS,
            TARGET_SIZE, TARGET_SIZE, camera.view_projection, camera.right, camera.up, camera.position,
            &scene->lighting, &scene->post, &scene->instances[0][0], scene->instance_count, scene->instance_count,
            scene->batches, NULL, NULL, scene->batch_count, 23u, 41u, 67u, 255u, NULL, report);
    } else {
        const SmokeCamera camera = city_camera(0.4f, (float)WIDTH / (float)HEIGHT);
        status = btbh_gpu_window_scene_present_instances(smoke->window, SHADER_ARGUMENTS, WIDTH, HEIGHT,
            camera.view_projection, camera.right, camera.up, camera.position, &scene->lighting, &scene->post,
            &scene->instances[0][0], scene->instance_count, scene->instance_count, scene->batches, scene->batch_count,
            23u, 41u, 67u, 255u, report);
        if (status == BTBH_GPU_OK) {
            BTBHGPUTextureReport copied;
            assert(btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->frame, &copied) == BTBH_GPU_OK);
        }
    }
    return status;
}

/* 0.21.0: a prewarm drops the bit from a batch the prepass can't draw and prewarms it as without it, where the present
   refuses it. In a fresh window for each way (0 btbh_gpu_window_scene_prewarm and presents, 1 _prewarm_render_to_target
   and renders into the target), with the lazy creation log on: the scene with its kit unflagged and the bit on every
   batch the prepass can't draw (the stencil writer, the alpha-cut plate, the dissolving plate, the skinned model, the
   LESS_EQUAL decal, the transparent and the refracting batch) is prewarmed; a prewarm of the scene without those bits
   then makes nothing (they were prewarmed unflagged: no prepass pipeline was made for them), and a present of it makes
   no shader or pipeline; a present of the flagged one is still refused, naming the first of them. */
static void check_prewarm_dropped(BTBHGPUDevice *device) {
    static Scene scene;
    static Scene unflagged;
    SceneOptions options;
    memset(&options, 0, sizeof(options));
    options.chain = CHAIN_SSAO_SSR;
    options.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
    for (uint32_t way = 0u; way < 2u; ++way) {
        const bool to_target = way == 1u;
        SmokeWindow smoke;
        open_window(&smoke, device, "BTBH prepass smoke (the prewarm drops the bit)");
        build_scene(&smoke, &options, &unflagged);
        build_scene(&smoke, &options, &scene);
        const uint32_t cannot[] = {
            scene.stencil_batch, scene.alpha_cut_batch, scene.dissolve_batch, scene.skinned_batch, scene.decal_batch,
            scene.transparent_batch, scene.refract_batch
        };
        uint32_t first = UINT32_MAX;
        for (uint32_t index = 0u; index < sizeof(cannot) / sizeof(cannot[0]); ++index) {
            scene.batches[cannot[index]].flags2 |= (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS;
            first = cannot[index] < first ? cannot[index] : first;
        }
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 1u);
        BTBHGPUSceneReport report;
        BTBHGPUResult status = prewarm_scene(&smoke, &scene, to_target, &report);
        if (status != BTBH_GPU_OK) {
            fprintf(stderr, "prewarm with the bits where they can't apply: %s\n", report.message);
        }
        assert(status == BTBH_GPU_OK);
        const uint32_t made = report.prewarm_created_count;
        status = prewarm_scene(&smoke, &unflagged, to_target, &report);
        assert(status == BTBH_GPU_OK);
        const uint32_t made_after = report.prewarm_created_count;
        /* (The both-variants option adds nothing for a dropped bit: those batches are prewarmed as unflagged.) */
        scene.post.prewarm_flags = (uint8_t)BTBH_GPU_SCENE_PREWARM_PREPASS_BOTH_VARIANTS;
        status = prewarm_scene(&smoke, &scene, to_target, &report);
        assert(status == BTBH_GPU_OK && report.prewarm_created_count == 0u);
        scene.post.prewarm_flags = 0u;
        (void)read_creations(smoke.window);
        /* The flagged scene is refused by the present (or the render), naming the first flagged batch; the unflagged
           one draws and makes nothing. */
        status = draw_scene(&smoke, &scene, to_target, &report);
        char named[64];
        (void)snprintf(named, sizeof(named), "GPU scene batch %u: flags2 DEPTH_PREPASS", first);
        if (status != BTBH_GPU_INVALID_ARGUMENT || strstr(report.message, named) == NULL) {
            fprintf(stderr, "the flagged %s: %d %s\n", to_target ? "render" : "present", (int)status, report.message);
        }
        assert(status == BTBH_GPU_INVALID_ARGUMENT);
        assert(strstr(report.message, named) != NULL);
        status = draw_scene(&smoke, &unflagged, to_target, &report);
        assert(status == BTBH_GPU_OK);
        const Creations creations = read_creations(smoke.window);
        printf("prewarm%s with the bit on the %u batches the prepass can't draw: made %u GPU objects, then a prewarm "
            "without the bits %u; the flagged %s refused; the unflagged one made %u pipelines and %u shaders\n",
            to_target ? "_render_to_target" : "", (uint32_t)(sizeof(cannot) / sizeof(cannot[0])), made, made_after,
            to_target ? "render" : "present", creations.pipelines, creations.shaders);
        assert(made > 0u && made_after == 0u);
        assert(creations.pipelines == 0u && creations.shaders == 0u);
        close_window(&smoke);
    }
}

/* 0.21.0: BTBH_GPU_SCENE_PREWARM_PREPASS_BOTH_VARIANTS (the post's prewarm_flags), in a fresh window for each way:
   - way 0: a prewarm of the flagged scene (the prepass's pipelines and the LESS_EQUAL ones), then one of the unflagged
     scene: what the kit's kinds need without the bit (their LESS pipelines);
   - way 1: a prewarm of the flagged scene, then the same with the option: it makes exactly what way 0's second prewarm
     made; a prewarm of the unflagged scene then makes nothing;
   - way 2: from nothing, one prewarm of the flagged scene with the option makes what way 0's two made together; then
     presents of the flagged scene, the unflagged one and one that draws the walls both ways (each piece's first half
     flagged, its second not) make no shader and no pipeline;
   - way 3: way 2 through _prewarm_render_to_target and renders into the target.
   A prewarm with a prewarm_flags bit it doesn't know is refused, naming the field. */
static void check_prewarm_both(BTBHGPUDevice *device) {
    static Scene flagged;
    static Scene unflagged;
    static Scene both_ways;
    static Scene flagged_both;
    SceneOptions options;
    memset(&options, 0, sizeof(options));
    options.chain = CHAIN_SSAO_SSR;
    options.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
    uint32_t flagged_made = 0u;
    uint32_t unflagged_after = 0u;
    for (uint32_t way = 0u; way < 4u; ++way) {
        const bool to_target = way == 3u;
        SmokeWindow smoke;
        open_window(&smoke, device, "BTBH prepass smoke (both variants)");
        options.prepass = true;
        options.prewarm_flags = 0u;
        build_scene(&smoke, &options, &flagged);
        options.prewarm_flags = (uint8_t)BTBH_GPU_SCENE_PREWARM_PREPASS_BOTH_VARIANTS;
        build_scene(&smoke, &options, &flagged_both);
        options.prewarm_flags = 0u;
        options.neighbours = true;
        build_scene(&smoke, &options, &both_ways);
        options.neighbours = false;
        options.prepass = false;
        build_scene(&smoke, &options, &unflagged);
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 1u);
        BTBHGPUSceneReport report;
        BTBHGPUResult status;
        if (way <= 1u) {
            status = prewarm_scene(&smoke, &flagged, false, &report);
            assert(status == BTBH_GPU_OK);
            const uint32_t first = report.prewarm_created_count;
            status = prewarm_scene(&smoke, way == 0u ? &unflagged : &flagged_both, false, &report);
            if (status != BTBH_GPU_OK) {
                fprintf(stderr, "prewarm: %s\n", report.message);
            }
            assert(status == BTBH_GPU_OK);
            const uint32_t second = report.prewarm_created_count;
            if (way == 0u) {
                flagged_made = first;
                unflagged_after = second;
                printf("both variants, way 0: the flagged prewarm made %u GPU objects, the unflagged one after it %u\n",
                    first, second);
                assert(first > 0u && second > 0u);
            } else {
                status = prewarm_scene(&smoke, &unflagged, false, &report);
                assert(status == BTBH_GPU_OK);
                printf("both variants, way 1: the flagged prewarm made %u GPU objects, the same with the option %u, "
                    "the unflagged one after it %u\n", first, second, report.prewarm_created_count);
                assert(first == flagged_made && second == unflagged_after && report.prewarm_created_count == 0u);
            }
        } else {
            status = prewarm_scene(&smoke, &flagged_both, to_target, &report);
            if (status != BTBH_GPU_OK) {
                fprintf(stderr, "prewarm with the option: %s\n", report.message);
            }
            assert(status == BTBH_GPU_OK);
            const uint32_t made = report.prewarm_created_count;
            status = prewarm_scene(&smoke, &flagged_both, to_target, &report);
            assert(status == BTBH_GPU_OK && report.prewarm_created_count == 0u);
            (void)read_creations(smoke.window);
            const Scene *const drawn[3] = { &flagged, &unflagged, &both_ways };
            uint32_t prepass_draws[3] = { 0u, 0u, 0u };
            for (uint32_t index = 0u; index < 3u; ++index) {
                status = draw_scene(&smoke, drawn[index], to_target, &report);
                if (status != BTBH_GPU_OK) {
                    fprintf(stderr, "draw %u: %s\n", index, report.message);
                }
                assert(status == BTBH_GPU_OK);
                prepass_draws[index] = report.draw_call_count - report.primitive_draw_count;
            }
            const Creations creations = read_creations(smoke.window);
            printf("both variants, way %u: one prewarm%s of the flagged scene with the option made %u GPU objects; %s "
                "of the flagged, unflagged and both-ways scenes (%u, %u and %u prepass draws) made %u pipelines and %u "
                "shaders\n", way, to_target ? "_render_to_target" : "", made, to_target ? "renders" : "presents",
                prepass_draws[0], prepass_draws[1], prepass_draws[2], creations.pipelines, creations.shaders);
            assert(creations.pipelines == 0u && creations.shaders == 0u);
            assert(prepass_draws[0] > prepass_draws[2] && prepass_draws[2] > 0u && prepass_draws[1] == 0u);
            if (!to_target) {
                assert(made == flagged_made + unflagged_after);
            }
        }
        close_window(&smoke);
    }
    /* The bits the prewarm doesn't know, each (bit 1 is 0.27.0's NO_CANVAS; since 0.31.0 bit 2 is RFC 0028's
       HEIGHT_FADE_BOTH_VARIANTS, btbh_gpu_height_fade_smoke's; since 0.44.0 bit 3 RFC 0036's CEL_BOTH_VARIANTS,
       btbh_gpu_scene_cel_look_smoke's). */
    SmokeWindow smoke;
    open_window(&smoke, device, "BTBH prepass smoke (an unknown prewarm bit)");
    options.prepass = true;
    options.prewarm_flags = 0u;
    build_scene(&smoke, &options, &flagged);
#if defined(BTBH_GPU_SCENE_HAS_CEL_LOOK)
    const uint32_t first_unknown_bit = 4u;
#elif defined(BTBH_GPU_SCENE_HAS_HEIGHT_FADE)
    const uint32_t first_unknown_bit = 3u;
#else
    const uint32_t first_unknown_bit = 2u;
#endif
    for (uint32_t bit = first_unknown_bit; bit < 8u; ++bit) {
        flagged.post.prewarm_flags = (uint8_t)(1u << bit);
        BTBHGPUSceneReport report;
        const BTBHGPUResult status = prewarm_scene(&smoke, &flagged, false, &report);
        printf("both variants: a prewarm with prewarm_flags bit %u: %d %s\n", (unsigned)bit, (int)status,
            report.message);
        assert(status == BTBH_GPU_INVALID_ARGUMENT && strstr(report.message, "prewarm_flags") != NULL);
        assert(report.prewarm_created_count == 0u);
    }
    flagged.post.prewarm_flags = 0u;
    close_window(&smoke);
}

/* 0.21.0: presents and renders into targets ignore the post's prewarm_flags (the prewarms' options): with every bit set
   the flagged frame is the frame without them, to the byte, with the same draws: the window's frame with the plain
   chain and with the SSAO and SSR, and a render into the window's target with the SSAO and SSR. */
static void check_presents_ignore_prewarm_flags(SmokeWindow *smoke) {
    for (uint32_t chain = 0u; chain < 2u; ++chain) {
        Frame frame = frame_default();
        frame.options.chain = chain == 0u ? CHAIN_PLAIN : CHAIN_SSAO_SSR;
        frame.options.prepass = true;
        frame.angle[0] = 0.5f;
        Result without;
        Result with;
        frame_pixels(smoke, &frame, &without);
        frame.options.prewarm_flags = 0xFFu;
        frame_pixels(smoke, &frame, &with);
        const uint32_t differing = differing_pixels(without.pixels, with.pixels, WIDTH * HEIGHT);
        printf("presents ignore prewarm_flags (%s): %u pixels differ with every bit set\n",
            chain == 0u ? "plain" : "SSAO and SSR", differing);
        assert(differing == 0u);
        assert(with.report.draw_call_count == without.report.draw_call_count);
        assert(with.report.draw_call_count > with.report.primitive_draw_count);
        free_result(&without);
        free_result(&with);
    }
    static Scene scene;
    SceneOptions options;
    memset(&options, 0, sizeof(options));
    options.chain = CHAIN_SSAO_SSR;
    options.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
    options.prepass = true;
    uint8_t *pixels[2] = { NULL, NULL };
    uint32_t draw_calls[2] = { 0u, 0u };
    for (uint32_t pass = 0u; pass < 2u; ++pass) {
        options.prewarm_flags = pass == 0u ? 0u : 0xFFu;
        build_scene(smoke, &options, &scene);
        BTBHGPUSceneReport report;
        const BTBHGPUResult status = draw_scene(smoke, &scene, true, &report);
        if (status != BTBH_GPU_OK) {
            fprintf(stderr, "render into the target: %s\n", report.message);
        }
        assert(status == BTBH_GPU_OK);
        draw_calls[pass] = report.draw_call_count;
        pixels[pass] = read_texture(smoke->window, smoke->target);
    }
    const uint32_t differing = differing_pixels(pixels[0], pixels[1], TARGET_SIZE * TARGET_SIZE);
    printf("renders into targets ignore prewarm_flags (SSAO and SSR): %u pixels differ with every bit set\n",
        differing);
    assert(differing == 0u && draw_calls[0] == draw_calls[1]);
    free(pixels[0]);
    free(pixels[1]);
}

/* A field of a cost log line (" name=value"). Since 0.29.0 a pass frame's step, and its prepass_ms, print n/a where the
   GPU couldn't time them (a piece came back under the frame's submission floor), so no number stands for "missing": a
   real time could be any number (until 0.29.0 a negative one, which -1 once was). */
typedef enum CostField {
    COST_FIELD_ABSENT = 0,      /* the line doesn't print it */
    COST_FIELD_VALUE = 1,       /* a number, in *value */
    COST_FIELD_UNAVAILABLE = 2, /* n/a */
    COST_FIELD_MALFORMED = 3    /* neither: nothing a number could be read from, or something after it */
} CostField;

/* The end of a field's value: a space, the line's end or nothing. */
static bool cost_field_end(char c) {
    return c == ' ' || c == '\n' || c == '\r' || c == '\0';
}

/* The value at `text` (just after "name="). */
static CostField cost_value(const char *text, double *value) {
    *value = 0.0;
    if (strncmp(text, "n/a", 3) == 0 && cost_field_end(text[3])) {
        return COST_FIELD_UNAVAILABLE;
    }
    char *end = NULL;
    const double parsed = strtod(text, &end);
    if (end == text || !cost_field_end(*end)) {
        return COST_FIELD_MALFORMED;
    }
    *value = parsed;
    return COST_FIELD_VALUE;
}

static CostField cost_field(const char *line, const char *name, double *value) {
    char key[64];
    (void)snprintf(key, sizeof(key), " %s=", name);
    const char *found = strstr(line, key);
    if (found == NULL) {
        *value = 0.0;
        return COST_FIELD_ABSENT;
    }
    return cost_value(found + strlen(key), value);
}

/* Every time on a frame's or a pass frame's line (each "<name>_ms=" field, gpu_ms first): a finite number, at least 0
   and, but for a pass frame's floor_ms (a time apart from its pieces), at most the line's gpu_ms (which holds every
   group's and every step's pieces), to its 4 decimals; or, on a pass frame's line only, n/a for a step or prepass_ms
   the GPU couldn't time. A time on the CPU's clock from a submit to its fence can't be below 0. Adds the n/a fields to
   `*unavailable` and the others (negative, NaN, infinite, above gpu_ms, n/a where it can't be, unreadable) to
   `*impossible`, printing the first few of those to stderr. */
static void check_cost_times(const char *line, bool pass_line, uint32_t *unavailable, uint32_t *impossible) {
    double gpu = 0.0;
    const CostField gpu_state = cost_field(line, "gpu_ms", &gpu);
    const bool gpu_valid = gpu_state == COST_FIELD_VALUE && isfinite(gpu) && gpu >= 0.0;
    for (const char *cursor = strstr(line, "_ms="); cursor != NULL; cursor = strstr(cursor + 4, "_ms=")) {
        const char *start = cursor;
        while (start > line && start[-1] != ' ') {
            start -= 1;
        }
        char name[64];
        (void)snprintf(name, sizeof(name), "%.*s", (int)(cursor + 3 - start), start);
        double value = 0.0;
        const CostField state = cost_value(cursor + 4, &value);
        bool valid;
        if (state == COST_FIELD_UNAVAILABLE) {
            valid = pass_line && strcmp(name, "gpu_ms") != 0 && strcmp(name, "floor_ms") != 0;
            *unavailable += valid ? 1u : 0u;
        } else {
            valid = gpu_valid && state == COST_FIELD_VALUE && isfinite(value) && value >= 0.0 && !signbit(value) &&
                (strcmp(name, "floor_ms") == 0 || value <= gpu + 0.0001);
        }
        if (!valid) {
            if (*impossible < 8u) {
                fprintf(stderr, "an impossible cost time, %s: %s", name, line);
            }
            *impossible += 1u;
        }
    }
}

/* The cost log smoke's phases, in frame order: its frames and what they draw. */
enum {
    COST_FLAGGED = 0,   /* the prepass, the SSAO and full-resolution SSR */
    COST_PLAIN = 1,     /* no prepass */
    COST_SSR_HALF = 2,  /* the SSAO and half-resolution SSR (RFC 0021) */
    COST_NO_SSR = 3,    /* the HBAO, no SSR */
    COST_VIEWS = 4,     /* two views, the SSAO and full-resolution SSR */
    COST_HBAO_SSR = 5,  /* the HBAO (contact) and full-resolution SSR: the HBAO's own split, then the resolve's */
    COST_HBAO_HALF = 6, /* the HBAO (contact) and half-resolution SSR */
    COST_KEEP_HBAO = 7, /* KEEP_HBAO's contact HBAO, laid before the additive cascades, and full-resolution SSR */
    COST_PHASE_COUNT = 8
};
static const uint32_t cost_phase_frames[COST_PHASE_COUNT] = { 600u, 4u, 40u, 40u, 40u, 40u, 40u, 40u };

/* The cost log's HBAO phases: CHAIN_HBAO's contact HBAO (or, for KEEP_HBAO, CHAIN_CASCADES' additive cascades with
   it under BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO), and CHAIN_SSAO_SSR's reflections, at half resolution when
   asked. */
static void cost_hbao_post(BTBHGPUScenePost *post, bool keep_hbao, bool half) {
    post->ssao_enabled = 2u;
    post->ssao_radius = 0.6f;
    post->ssao_intensity = 1.0f;
    post->ssao_power = 1.5f;
    post->ssao_bias = 0.05f;
    post->ssao_contact = 1u;
    post->ssr_intensity = 0.6f;
    post->ssr_max_roughness = 0.9f;
    post->ssr_max_distance = 12.0f;
    post->ssr_thickness = 0.5f;
    post->flags |= (uint8_t)(BTBH_GPU_SCENE_POST_SSR_SURFACE_REFLECTIVITY | BTBH_GPU_SCENE_POST_SSR_FACING_HITS);
    if (keep_hbao) {
        post->flags |= (uint8_t)BTBH_GPU_SCENE_POST_ADDITIVE_CASCADES_KEEP_HBAO;
    }
    if (half) {
        post->flags |= (uint8_t)BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION;
    }
}

/* BTBH_PREPASS_SMOKE_COST_LOG=1: the cost log's prepass fields and (since 0.21.0) its split frames' ssr group, read
   back from its lines (stdout redirected). */
static int check_cost_log(BTBHGPUDevice *device) {
    const char *directory = SDL_GetBasePath();
    char path[1200];
    (void)snprintf(path, sizeof(path), "%sbtbh_prepass_smoke_cost_log.txt", directory != NULL ? directory : "");
    SmokeWindow smoke;
    open_window(&smoke, device, "BTBH prepass smoke (cost log)");
    static Scene scene;
    (void)fflush(stdout);
    const int saved = smoke_dup(smoke_fileno(stdout));
    assert(saved >= 0);
    FILE *file = freopen(path, "w", stdout);
    assert(file != NULL);
    /* 600 flagged frames (the per-model lines come once every 600 frames: these with the prepass's triangles), then 4
       without; then 40 each with half-resolution SSR, with the HBAO and no SSR, with two views, with the HBAO and SSR
       at full and at half resolution, and with KEEP_HBAO's contact HBAO under the cascades and SSR.
       BTBH_GPU_COST_PASSES=1 (main sets it): about a quarter of the frames are pass frames, with their own lines. */
    const BTBHGPUSceneView views[2] = { split_view(0.3f, false), split_view(1.3f, true) };
    uint32_t phase_end[COST_PHASE_COUNT];
    uint32_t total_frames = 0u;
    for (uint32_t phase = 0u; phase < COST_PHASE_COUNT; ++phase) {
        total_frames += cost_phase_frames[phase];
        phase_end[phase] = total_frames;
    }
    uint32_t phase = 0u;
    for (uint32_t frame = 0u; frame < total_frames; ++frame) {
        while (frame >= phase_end[phase]) {
            phase += 1u;
        }
        SceneOptions options;
        memset(&options, 0, sizeof(options));
        options.chain = phase == COST_NO_SSR ? CHAIN_HBAO
            : (phase == COST_KEEP_HBAO ? CHAIN_CASCADES : CHAIN_SSAO_SSR);
        options.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
        options.prepass = phase == COST_FLAGGED;
        build_scene(&smoke, &options, &scene);
        if (phase == COST_SSR_HALF) {
            scene.post.flags |= (uint8_t)BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION;
        }
        if (phase == COST_HBAO_SSR || phase == COST_HBAO_HALF || phase == COST_KEEP_HBAO) {
            cost_hbao_post(&scene.post, phase == COST_KEEP_HBAO, phase == COST_HBAO_HALF);
        }
        BTBHGPUSceneReport report;
        if (phase == COST_VIEWS) {
            BTBHGPUSceneViewReport view_reports[2];
            assert(btbh_gpu_window_scene_present_views(smoke.window, SHADER_ARGUMENTS, WIDTH, HEIGHT, views, 2u,
                &scene.lighting, &scene.post, &scene.instances[0][0], scene.instance_count, scene.instance_count,
                scene.batches, NULL, NULL, scene.batch_count, 23u, 41u, 67u, 255u, view_reports, &report) ==
                BTBH_GPU_OK);
        } else {
            const SmokeCamera camera = city_camera(0.4f, (float)WIDTH / (float)HEIGHT);
            assert(btbh_gpu_window_scene_present_instances(smoke.window, SHADER_ARGUMENTS, WIDTH, HEIGHT,
                camera.view_projection, camera.right, camera.up, camera.position, &scene.lighting, &scene.post,
                &scene.instances[0][0], scene.instance_count, scene.instance_count, scene.batches, scene.batch_count,
                23u, 41u, 67u, 255u, &report) == BTBH_GPU_OK);
        }
        /* The canvas submits the frame, and the cost log prints its line. */
        BTBHGPUCanvasPass pass;
        memset(&pass, 0, sizeof(pass));
        BTBHGPUCanvasReport canvas_report;
        memset(&canvas_report, 0, sizeof(canvas_report));
        assert(btbh_gpu_window_canvas_present(smoke.window, canvas_paths[0], canvas_paths[1], canvas_paths[2],
            SMOKE_SHADER_FORMAT, NULL, 0u, NULL, 0u, &pass, 1u, &canvas_report) == BTBH_GPU_OK);
    }
    (void)fflush(stdout);
    /* (POSIX dup2 returns the new descriptor, Windows' _dup2 0: both -1 on failure.) */
    assert(smoke_dup2(saved, smoke_fileno(stdout)) != -1);
    (void)smoke_close(saved);
    close_window(&smoke);
    FILE *log = fopen(path, "r");
    assert(log != NULL);
    char line[4096];
    uint32_t frames = 0u;
    uint32_t split_with = 0u;
    uint32_t pass_with = 0u;
    uint32_t with_fields = 0u;
    uint32_t without_fields = 0u;
    uint32_t model_lines = 0u;
    uint32_t model_prepass = 0u;
    uint32_t pass_lines = 0u;
    uint32_t unavailable = 0u;
    uint32_t unavailable_lines = 0u;
    uint32_t impossible = 0u;
    uint32_t impossible_lines = 0u;
    uint32_t split_lines[COST_PHASE_COUNT];
    double ssao_sum[COST_PHASE_COUNT];
    double ssr_sum[COST_PHASE_COUNT];
    memset(split_lines, 0, sizeof(split_lines));
    memset(ssao_sum, 0, sizeof(ssao_sum));
    memset(ssr_sum, 0, sizeof(ssr_sum));
    uint32_t line_phase = 0u;
    while (fgets(line, (int)sizeof(line), log) != NULL) {
        if (strncmp(line, "BTBH_GPU_COST_MODEL rank=", 25) == 0) {
            /* (All 600 of the window's frames drew the prepass: a flagged kit piece's line has its triangles.) */
            model_lines += 1u;
            const char *ktris = strstr(line, " prepass_ktris=");
            model_prepass += ktris != NULL && strtod(ktris + 15, NULL) > 0.0 ? 1u : 0u;
            continue;
        }
        const bool pass_line = strncmp(line, "BTBH_GPU_COST_PASSES gpu_ms", 27) == 0;
        if (!pass_line && strncmp(line, "BTBH_GPU_COST gpu_ms", 20) != 0) {
            continue;
        }
        frames += 1u;
        assert(frames <= total_frames);
        while (frames > phase_end[line_phase]) {
            line_phase += 1u;
        }
        /* (0.29.0) Every time on the line: a number at least 0, or n/a on a pass frame's line. */
        const uint32_t impossible_before = impossible;
        const uint32_t unavailable_before = unavailable;
        check_cost_times(line, pass_line, &unavailable, &impossible);
        impossible_lines += impossible > impossible_before ? 1u : 0u;
        unavailable_lines += unavailable > unavailable_before ? 1u : 0u;
        pass_lines += pass_line ? 1u : 0u;
        double ms = 0.0;
        const char *draws = strstr(line, "prepass_draws=");
        if (line_phase == COST_FLAGGED) {
            assert(draws != NULL && strtoul(draws + 14, NULL, 10) > 0u);
            assert(strstr(line, "prepass_tris=") != NULL);
            with_fields += 1u;
            if (pass_line || strstr(line, "split=1") != NULL) {
                /* (A pass frame's prepass_ms is less the floor, as its steps', or n/a.) */
                const CostField prepass = cost_field(line, "prepass_ms", &ms);
                assert(prepass == COST_FIELD_VALUE || (pass_line && prepass == COST_FIELD_UNAVAILABLE));
                assert(pass_line || ms > 0.0);
                split_with += pass_line ? 0u : 1u;
                pass_with += pass_line ? 1u : 0u;
            }
        } else {
            assert(draws == NULL && strstr(line, "prepass_ms=") == NULL && strstr(line, "prepass_tris=") == NULL);
            without_fields += 1u;
        }
        /* Since 0.21.0 a split frame times the reflections in its ssr group (the passes a pass frame's ssr step times),
           apart from the occlusion's ssao group, in one view and with two; a frame without reflections prints no
           ssr_ms. A pass frame prints its ao and ssr steps on every line, as before (each a time or n/a), and a whole
           frame no group. */
        if (pass_line) {
            const CostField ssr = cost_field(line, "ssr_ms", &ms);
            const CostField ao = cost_field(line, "ao_ms", &ms);
            assert(ssr == COST_FIELD_VALUE || ssr == COST_FIELD_UNAVAILABLE);
            assert(ao == COST_FIELD_VALUE || ao == COST_FIELD_UNAVAILABLE);
        } else if (strstr(line, "split=1") != NULL) {
            double ssao = 0.0;
            double ssr = 0.0;
            assert(cost_field(line, "ssao_ms", &ssao) == COST_FIELD_VALUE);
            const CostField ssr_state = cost_field(line, "ssr_ms", &ssr);
            split_lines[line_phase] += 1u;
            assert(ssao > 0.0);
            ssao_sum[line_phase] += ssao;
            if (line_phase == COST_NO_SSR) {
                assert(ssr_state == COST_FIELD_ABSENT);
            } else {
                if (ssr_state != COST_FIELD_VALUE || ssr <= 0.0) {
                    fprintf(stderr, "a split frame with SSR and no ssr_ms (phase %u): %s", line_phase, line);
                }
                assert(ssr_state == COST_FIELD_VALUE && ssr > 0.0);
                ssr_sum[line_phase] += ssr;
            }
            double view1_main = 0.0;
            const CostField view1 = cost_field(line, "view1_main_ms", &view1_main);
            assert(view1 == COST_FIELD_ABSENT || view1 == COST_FIELD_VALUE);
            assert((line_phase == COST_VIEWS) == (view1 == COST_FIELD_VALUE && view1_main > 0.0));
        } else {
            assert(strstr(line, "split=0") != NULL && cost_field(line, "ssr_ms", &ms) == COST_FIELD_ABSENT);
        }
    }
    (void)fclose(log);
    printf("cost log: %u frames; %u with the prepass's fields (%u split, %u pass frames, with prepass_ms), %u without "
        "any; %u model lines, %u with prepass_ktris\n", frames, with_fields, split_with, pass_with, without_fields,
        model_lines, model_prepass);
    printf("cost log times: %u pass frame lines, %u lines with a time n/a (%u times), %u lines with an impossible time "
        "(%u times: below 0, above gpu_ms or unreadable)\n", pass_lines, unavailable_lines, unavailable,
        impossible_lines, impossible);
    (void)fflush(stdout);
    /* (The log stays beside the smoke when a time was impossible.) */
    assert(impossible == 0u);
    (void)remove(path);
    static const char *const phase_names[COST_PHASE_COUNT] = {
        "the prepass, SSAO and SSR", "SSAO and SSR", "SSAO and half-resolution SSR", "HBAO, no SSR",
        "two views, SSAO and SSR", "HBAO and SSR", "HBAO and half-resolution SSR",
        "KEEP_HBAO's contact HBAO, the cascades and SSR"
    };
    for (uint32_t index = 0u; index < COST_PHASE_COUNT; ++index) {
        const double count = split_lines[index] > 0u ? (double)split_lines[index] : 1.0;
        printf("cost log, %s: %u split frames, mean ssao_ms %.4f, ssr_ms %.4f%s\n", phase_names[index],
            split_lines[index], ssao_sum[index] / count, ssr_sum[index] / count,
            index == COST_NO_SSR ? " (none printed)" : "");
    }
    assert(frames == total_frames && split_with > 0u && pass_with > 0u && without_fields == total_frames - 600u);
    assert(model_lines > 0u && model_prepass > 0u);
    /* (Every phase but the 4 plain frames has split lines: about a quarter of 40 frames each.) */
    for (uint32_t index = 0u; index < COST_PHASE_COUNT; ++index) {
        assert(index == COST_PLAIN || split_lines[index] > 0u);
    }
    return 0;
}

int main(void) {
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    runs_verify = smoke_runs_verify_requested();
    const char *cost_log = SDL_getenv("BTBH_PREPASS_SMOKE_COST_LOG");
    const bool cost_log_mode = cost_log != NULL && cost_log[0] == '1';
    if (cost_log_mode) {
        set_env("BTBH_GPU_COST_LOG", "1");
        set_env("BTBH_GPU_COST_PASSES", "1");
    }
    if (!load_shader_paths()) {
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
    if (cost_log_mode) {
        const int result = check_cost_log(device);
        btbh_gpu_device_destroy(device);
        puts("btbh_gpu_scene_prepass_smoke (cost log): passed");
        return result;
    }
    static SmokeWindow plain;
    static SmokeWindow equal;
    static SmokeWindow flagged;
    open_window(&plain, device, "BTBH prepass smoke (without)");
    open_window(&equal, device, "BTBH prepass smoke (reference)");
    open_window(&flagged, device, "BTBH prepass smoke (with)");
    const Trio trio = { &plain, &equal, &flagged };
    check_post_chains(&trio);
    check_upscalers(&trio);
    check_views(&trio);
    check_targets(&trio);
    check_switch(&trio);
    check_neighbours(&trio);
    check_ties(&flagged);
    check_stencil(&flagged);
    check_hole_finder(&flagged);
    check_finders(&flagged);
    check_presents_ignore_prewarm_flags(&flagged);
    check_refusals(&flagged);
    smoke_check_runs_verify(flagged.window, "btbh_gpu_scene_prepass_smoke", runs_verify);
    close_window(&flagged);
    close_window(&equal);
    close_window(&plain);
    check_prewarm(device);
    check_prewarm_dropped(device);
    check_prewarm_both(device);
    btbh_gpu_device_destroy(device);
    puts("btbh_gpu_scene_prepass_smoke: passed");
    return 0;
}
