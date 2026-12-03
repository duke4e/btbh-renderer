/* Half-resolution screen-space reflections (BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION, RFC 0021, since 0.20.0). Hidden
 * windows; each frame is copied out of the window and read back, and so are the half-size targets (through the core's
 * btbh_gpu_window_scene_ssr_half_textures). A frame's reflection term is the frame minus the same frame without SSR,
 * in sRGB levels; "full" is the same frame with today's full-resolution reflections, the reference.
 *
 * The reference scene (RFC 0021's test plan): a glossy floor (roughness 0.05) reflecting a wall of soft stripes (a
 * sine 32 render pixels long), a checker of glossy and rough cells (0.05 and 0.6, about 16 pixels across) on part of
 * the floor, a glossy line a render pixel wide on a rough strip, a glossy box standing on the floor (silhouettes), the
 * wall standing on the floor (the contact). 512 x 512, no anti-aliasing, no upscale, Reinhard at white 1 (per channel).
 * - Identity at zero: the flag with SSR off is the frame without it, byte for byte, in one view, two views, with the
 *   HBAO, the SSAO and FSR 3 (and makes nothing: no half-size target exists after); with SSR on and nothing glossy
 *   enough it is the full-resolution frame, byte for byte.
 * - The upsample against the full-resolution reference: on the glossy floor away from edges, each pixel's reflection
 *   within PIXEL_TOLERANCE levels of the reference's in 99 % of the reflecting pixels (the stripes soften by the
 *   half-size trace and its denoise: a 32-pixel sine keeps about 0.85 of its swing); the 4 x 4 blocks' mean (half
 *   resolution can't hold what is finer than a block: compared at the block's scale) within 2.5 levels on average,
 *   within BLOCK_TOLERANCE in 98 % of the reflecting blocks and twice that in 99.5 % (the rest where the floor reflects
 *   the box's and the wall's edges, sharp in the reference); and the whole term's sum within 5 %.
 * - The gate: every pixel of a rough cell takes no reflection, exactly; a glossy cell's pixels take it up to their edge
 *   pixel (each within EDGE_TOLERANCE of the reference: no fringe the size of a block).
 * - The one-pixel line reflects (each block it crosses traces it), and the rough strip round it stays exactly as it was.
 * - The contact: with the wall glossy too (red, reflecting the blue floor in front of it), the floor within 3 pixels
 *   of where the wall stands reflects the wall's red as the reference does (70 % of it or more) and takes none of the
 *   wall's own reflection (its blue: more than 3 levels beyond the reference's in 1 % of the pixels at most), and the
 *   wall within 3 pixels of the floor keeps its blue and takes none of the floor's red. Silhouettes: by the glossy box
 *   the floor's error is at most twice the floor's elsewhere, plus 4 levels (no bleeding of the box's).
 * - The storefront: rough paving in a thin strip at the foot of the glossy red wall, the glossy blue floor beyond: a
 *   block straddling the foot doesn't trace its glass for the ground's class, so the floor past the strip takes none
 *   of the glass's blue (more than 3 levels beyond the reference's in 1 % at most) and keeps 70 % of its red.
 * - Orthographic: the reference scene with a wall banded by height under an orthographic camera (w 1 everywhere,
 *   looking down more steeply) keeps its depth weights (the distance from the near plane): the floor 4 levels off the
 *   reference at most on average, and by the glossy box (whose top reflects the other colour of the bands than the
 *   floor beside and behind it) within 1.5 levels of that (with view depths it was some 3.5 levels more).
 * - The split line: two views of one camera, view 0 seeing a red copy of the scene, view 1 a blue one, on a vertical
 *   line through pixel centres and a diagonal at 30 degrees: no pixel of view 0's half takes blue in its reflection,
 *   nor of view 1's red (0 taps across the line); farther than 24 render pixels from the upright line each half's
 *   reflection is its one-view frame's within 2 levels (but for 0.5 %); nearer, and anywhere by the slanted line (a
 *   ray reflected up the frame crosses it), it differs from that by no more than the full-resolution split's does from
 *   its own one-view frame, plus 4 levels (but for 1 %), but at the line's margin (2 pixels).
 * - Surfaces (a street at 960 x 540: wet paving in the rain, water, still ice with its cracks, glass facades, rough
 *   boxes): each surface's reflection within its tolerance of the reference (energy, 4 x 4 blocks, holes); the boxes
 *   exactly as without SSR; where the reference's ice takes none (its cracks and frost, rough), the half-size frame
 *   takes 3 levels or less in 95 % of the pixels (a crack's edge rounds a level or two apart).
 * - The SSAO path (ssao_enabled 1): with the flag and nothing glossy enough, the frame is the frame without SSR, byte
 *   for byte; with reflections, every pixel that reflects in neither frame is the full-resolution frame's, byte for
 *   byte (the resolve lays the same occlusion), and the reflections are the reference's within tolerance.
 * - Odd render sizes (511 x 303): the half-size targets are 256 x 152, and the last 24 columns and rows reflect as the
 *   reference does.
 * - A render into a target with the flag reflects as the window frame does, to the byte; in a target view's rect the
 *   reflections are the full-resolution rect's within PIXEL_TOLERANCE in as many of its reflecting pixels as the same
 *   pixels of the whole target's renders are, but for 3 % (where the rays leave the rect the reference's reflection
 *   ends raggedly, the half-size one smoothly), and nothing outside the rect changes.
 * - FSR 3 at Be The Bullet Hell v2's 4K High (2560 x 1440 to 3840 x 2160) over the street: a 40-frame still and a
 *   30-frame pan; the half-size targets hold no NaN or infinity; the reactive mask is the full-resolution frame's, to
 *   the byte (nothing reactive); on the still, the frame-to-frame change of the reflecting pixels (RFC 0021's measure:
 *   the mean |dL|, its 99th percentile and the share over 8 levels) is printed for no SSR, full and half, and half's
 *   mean is within twice full's.
 * - Prewarm: after a prewarm (and a _prewarm_views) with the flag and SSR, the first frame makes nothing of it; after
 *   one without the flag, the lazy creation log names its three pipelines (and their shaders), its point sampler and its
 *   four targets, each one a prewarm makes.
 * - A shader directory without production_ssr_trace.frag, _temporal.frag or _upsample.frag fails a frame with the flag
 *   and SSR (one view and two), and a prewarm with them, naming the file; and not a frame without SSR or without the
 *   flag.
 * The temporal filter (RFC 0021 phase 2, since 0.22.0), on the street in the rain (its rings move with the batches'
 * surface_time, so each frame's reflections differ and the history shows), no anti-aliasing, no upscale:
 * - The history is in play: a frame at time 0 after frames at 0.1 and 0.2 differs from the window's first frame at time
 *   0 (in 100 pixels or more); and it starts anew, the frame then equal to that first frame to the byte, after
 *   temporal_reset, a frame without the flag, a frame without SSR, a frame at another render size, two views after one
 *   (and one view after two), and two views whose line moved; with two views, BTBH_GPU_SCENE_VIEW_TEMPORAL_RESET on view
 *   0 gives view 0's half the first frame's and leaves view 1's its history.
 * - Renders into targets don't touch it: the window's frames with a render into a target between them equal the same
 *   frames without it, to the byte; and keep none of their own: a render into a target at time 0 after renders at 0.1
 *   and 0.2 equals the first one.
 * - No tap across the line: the split in red and blue with the camera moving for 10 frames, the last one's reflections
 *   take none of the other view's colour (upright through pixel centres and at 30 degrees).
 * - Trails: a bright box stands 20 frames, then moves 1.5 units: the frame is within 4 levels of a frame without
 *   history at the box's new place in 99.8 % of the pixels 4 frames later, 99.95 % 6 frames later, closer each frame.
 * - NaN: history texels holding a NaN or an infinity (in colour or depth, written through the accessor) are taken for
 *   nothing: the next frame equals the frame after the same history with those texels marked untraced, to the byte,
 *   and the history it writes holds no NaN or infinity.
 * - The SSAO resolve's output: a frame (and a prewarm) with the flag and SSR but no occlusion doesn't make it; a frame
 *   with the SSAO or without the flag does.
 * - The sparkle (FSR 3 from 640 x 360 to the street's 960 x 540): 6 emissive cubes circling over the rainy street, 24
 *   frames after 8, three windows (no SSR, full, half). The reflection term's temporal second difference (the term less
 *   the mean of the frames before and after) over the reflecting pixels: half's share above 8 levels within 1.1 times
 *   full's plus 0.5 points, and its 8 x 8 blocks' share above 2 levels within 1.1 times full's plus 0.5 (RFC 0021 phase
 *   2's measure; 0.20.0's half resolution was 1.18 and 1.23 times full's on the frame bench's kaiju scene at 4K High).
 * - After the independent review: a frame dropped before it was submitted (a second present without a canvas is refused
 *   and drops the first's) leaves no history, the next frame equal to a reset one; a new render size with the same half
 *   size (1279 x 719 to 1280 x 720) starts it anew, though the same size keeps it; an orthographic view takes its history
 *   when its depth range changes (its far plane from 80 to 100); and with infinite colours in the scene (the trace holds
 *   NaN and infinities) a finite texel beside one is still filtered by its finite taps (not left as traced, nor zeroed),
 *   and the history holds no NaN or infinity.
 *
 * BTBH_SSR_HALF_SMOKE_DUMP=<dir> writes the images; BTBH_SSR_HALF_SMOKE_SHADERS=<dir> takes the shaders from another
 * directory (to see a check fail on a changed shader); BTBH_SSR_HALF_SMOKE_ONLY=<names> runs only the temporal filter's
 * checks named (split_history, trails, history, nan, review, resolved, sparkle). It needs a GPU and the production
 * shaders; with no device it is skipped (77). */
#undef NDEBUG

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_smoke_message.h"
#include "btbh_gpu_hdr.h"
#include "btbh_gpu_internal.h"

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_hints.h>

#include <assert.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(BTBH_GPU_SCENE_HAS_SSR_HALF_RESOLUTION)
#error "BTBH_GPU_SCENE_HAS_SSR_HALF_RESOLUTION"
#endif

#define SMOKE_SKIP 77
#define REF 512u
#define STREET_WIDTH 960u
#define STREET_HEIGHT 540u
#define FSR_WIDTH 3840u
#define FSR_HEIGHT 2160u
#define FSR_RENDER_WIDTH 2560u
#define FSR_RENDER_HEIGHT 1440u
/* The reference comparisons (sRGB levels). */
#define BLOCK_TOLERANCE 4.0
#define PIXEL_TOLERANCE 8
#define EDGE_TOLERANCE 8
/* A pixel reflects where its term exceeds this (the reference's). */
#define REFLECTS 2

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
    char paths[11][1200];
} ShaderSet;

static ShaderSet shaders;

static void shader_set_in(ShaderSet *set, const char *directory) {
    for (int index = 0; index < 11; ++index) {
        (void)snprintf(set->paths[index], sizeof(set->paths[index]), "%s/%s%s", directory, shader_names[index],
            SMOKE_SHADER_EXTENSION);
    }
}

/* ---- Vectors and cameras ---- */

static void sub3(const float a[3], const float b[3], float out[3]) {
    out[0] = a[0] - b[0];
    out[1] = a[1] - b[1];
    out[2] = a[2] - b[2];
}

static float dot3(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static void cross3(const float a[3], const float b[3], float out[3]) {
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

static void normalize3(float v[3]) {
    const float length = sqrtf(dot3(v, v));
    v[0] /= length;
    v[1] /= length;
    v[2] /= length;
}

typedef struct SmokeCamera {
    float view_projection[16];
    float right[3];
    float up[3];
    float position[3];
} SmokeCamera;

#define CAMERA_NEAR 0.1f
#define CAMERA_FAR 80.0f
#define CAMERA_FOV 0.9f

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

/* ortho_height: 0 a perspective of CAMERA_FOV; else an orthographic view this many units high. far_plane: 0
   CAMERA_FAR. */
static SmokeCamera look_at_with(const float eye[3], const float target[3], uint32_t width, uint32_t height,
    float ortho_height, float far_plane) {
    const float far_distance = far_plane > 0.0f ? far_plane : CAMERA_FAR;
    SmokeCamera camera;
    memset(&camera, 0, sizeof(camera));
    float forward[3];
    sub3(target, eye, forward);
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
    const float h = 1.0f / tanf(0.5f * CAMERA_FOV);
    const float aspect = (float)width / (float)height;
    const float r = far_distance / (CAMERA_NEAR - far_distance);
    const float perspective[16] = {
        h / aspect, 0.0f, 0.0f, 0.0f,
        0.0f, h, 0.0f, 0.0f,
        0.0f, 0.0f, r, -1.0f,
        0.0f, 0.0f, r * CAMERA_NEAR, 0.0f,
    };
    /* (Depth 0 at the near plane, 1 at the far one, as the perspective's.) */
    const float depth = 1.0f / (CAMERA_NEAR - far_distance);
    const float orthographic[16] = {
        2.0f / (ortho_height * aspect), 0.0f, 0.0f, 0.0f,
        0.0f, 2.0f / ortho_height, 0.0f, 0.0f,
        0.0f, 0.0f, depth, 0.0f,
        0.0f, 0.0f, depth * CAMERA_NEAR, 1.0f,
    };
    multiply(ortho_height > 0.0f ? orthographic : perspective, view, camera.view_projection);
    memcpy(camera.right, side, sizeof(side));
    memcpy(camera.up, up, sizeof(up));
    memcpy(camera.position, eye, 3u * sizeof(float));
    return camera;
}

/* A world point's pixel (x right, y down) at width x height; false behind the camera. */
static bool project(const SmokeCamera *camera, const float p[3], uint32_t width, uint32_t height, float *x, float *y) {
    const float *m = camera->view_projection;
    const float cx = m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12];
    const float cy = m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13];
    const float cw = m[3] * p[0] + m[7] * p[1] + m[11] * p[2] + m[15];
    if (cw <= 0.0f) {
        return false;
    }
    *x = (cx / cw * 0.5f + 0.5f) * (float)width;
    *y = (0.5f - cy / cw * 0.5f) * (float)height;
    return true;
}

/* ---- Meshes ---- */

typedef struct MeshBuilder {
    float *vertices;
    uint32_t *indices;
    uint32_t vertex_count;
    uint32_t index_count;
    uint32_t vertex_capacity;
    uint32_t index_capacity;
} MeshBuilder;

static uint32_t mesh_vertex(MeshBuilder *mesh, const float p[3], const float n[3], const float c[3]) {
    if (mesh->vertex_count == mesh->vertex_capacity) {
        mesh->vertex_capacity = mesh->vertex_capacity == 0u ? 1024u : mesh->vertex_capacity * 2u;
        mesh->vertices = realloc(mesh->vertices, (size_t)mesh->vertex_capacity * 24u * sizeof(float));
        assert(mesh->vertices != NULL);
    }
    float *v = &mesh->vertices[(size_t)mesh->vertex_count * 24u];
    memset(v, 0, 24u * sizeof(float));
    memcpy(v, p, 3u * sizeof(float));
    memcpy(v + 3, n, 3u * sizeof(float));
    v[6] = p[0] * 0.25f;
    v[7] = p[2] * 0.25f + p[1] * 0.25f;
    /* (A tangent square to the normal, w 1.) */
    if (fabsf(n[1]) > 0.5f) {
        v[8] = 1.0f;
    } else {
        v[8] = -n[2];
        v[10] = n[0];
    }
    v[11] = 1.0f;
    memcpy(v + 12, c, 3u * sizeof(float));
    v[15] = 1.0f;
    v[20] = 1.0f;
    return mesh->vertex_count++;
}

static void mesh_index(MeshBuilder *mesh, uint32_t index) {
    if (mesh->index_count == mesh->index_capacity) {
        mesh->index_capacity = mesh->index_capacity == 0u ? 2048u : mesh->index_capacity * 2u;
        mesh->indices = realloc(mesh->indices, (size_t)mesh->index_capacity * sizeof(uint32_t));
        assert(mesh->indices != NULL);
    }
    mesh->indices[mesh->index_count++] = index;
}

/* Two triangles a, c, b and a, d, c: clockwise seen from the side the normal faces, the scene pipelines' front face (a
   static batch's back face takes its normal reversed). */
static void mesh_triangles(MeshBuilder *mesh, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    mesh_index(mesh, a);
    mesh_index(mesh, c);
    mesh_index(mesh, b);
    mesh_index(mesh, a);
    mesh_index(mesh, d);
    mesh_index(mesh, c);
}

/* A quad a, b, c, d (counter-clockwise round it, seen from the side its normal faces) of one normal and colour. */
static void mesh_quad(MeshBuilder *mesh, const float a[3], const float b[3], const float c[3], const float d[3],
    const float n[3], const float colour[3]) {
    const uint32_t ia = mesh_vertex(mesh, a, n, colour);
    const uint32_t ib = mesh_vertex(mesh, b, n, colour);
    const uint32_t ic = mesh_vertex(mesh, c, n, colour);
    const uint32_t id = mesh_vertex(mesh, d, n, colour);
    mesh_triangles(mesh, ia, ib, ic, id);
}

static void mesh_box(MeshBuilder *mesh, float x0, float x1, float y0, float y1, float z0, float z1,
    const float colour[3]) {
    const float top[3] = {0.0f, 1.0f, 0.0f};
    const float front[3] = {0.0f, 0.0f, 1.0f};
    const float back[3] = {0.0f, 0.0f, -1.0f};
    const float left[3] = {-1.0f, 0.0f, 0.0f};
    const float right[3] = {1.0f, 0.0f, 0.0f};
    mesh_quad(mesh, (float[3]){x0, y1, z1}, (float[3]){x1, y1, z1}, (float[3]){x1, y1, z0}, (float[3]){x0, y1, z0},
        top, colour);
    mesh_quad(mesh, (float[3]){x0, y0, z1}, (float[3]){x1, y0, z1}, (float[3]){x1, y1, z1}, (float[3]){x0, y1, z1},
        front, colour);
    mesh_quad(mesh, (float[3]){x1, y0, z0}, (float[3]){x0, y0, z0}, (float[3]){x0, y1, z0}, (float[3]){x1, y1, z0},
        back, colour);
    mesh_quad(mesh, (float[3]){x0, y0, z0}, (float[3]){x0, y0, z1}, (float[3]){x0, y1, z1}, (float[3]){x0, y1, z0},
        left, colour);
    mesh_quad(mesh, (float[3]){x1, y0, z1}, (float[3]){x1, y0, z0}, (float[3]){x1, y1, z0}, (float[3]){x1, y1, z1},
        right, colour);
}

static BTBHGPUCustomMesh *mesh_create(BTBHGPUWindow *window, MeshBuilder *mesh) {
    BTBHGPUCustomMeshReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUCustomMesh *created = btbh_gpu_window_custom_mesh_create(window, mesh->vertices,
        mesh->vertex_count * 24u * (uint32_t)sizeof(float), mesh->vertex_count, mesh->indices, mesh->index_count,
        &report);
    if (created == NULL) {
        fprintf(stderr, "mesh: %s\n", report.message);
    }
    assert(created != NULL);
    free(mesh->vertices);
    free(mesh->indices);
    memset(mesh, 0, sizeof(*mesh));
    return created;
}

/* ---- The reference scene ---- */

/* The floor's cells (0.25 units): the checker (x -3..-0.5, z 0..2) alternates glossy and rough; the strip under the
   line (x 1.5..2.5, z -2..3) is rough; the rest glossy. */
#define CELL 0.25f
static bool cell_rough(int i, int j) {
    const float x = ((float)i + 0.5f) * CELL;
    const float z = ((float)j + 0.5f) * CELL;
    if (x > -3.0f && x < -0.5f && z > 0.0f && z < 2.0f) {
        return ((i + j) & 1) != 0;
    }
    return x > 1.5f && x < 2.5f && z > -2.0f && z < 3.0f;
}

/* The wall's stripes: a sine 0.75 units long (32 render pixels at the wall), in 0.1 .. 0.8. */
static float stripe(float x) {
    return 0.45f + 0.35f * sinf(6.2831853f * x / 0.75f);
}

#define WALL_Z (-4.0f)
#define WALL_HEIGHT 7.0f
#define LINE_X 2.0f
#define LINE_WIDTH 0.014f

typedef enum RefMesh {
    REF_FLOOR_GLOSSY = 0,
    REF_FLOOR_ROUGH,
    REF_LINE,
    REF_WALL,
    REF_BOX,
    /* The storefront (variant 3): a glossy floor from a thin rough strip at the wall's foot on. */
    REF_STORE_GLOSSY,
    REF_STORE_ROUGH,
    /* The banded wall (variant 5): the wall's plane, its colour by height (red and green bands, a period of 0.64 units:
       under the orthographic camera the floor seen past the 0.8 units high box's top reflects the wall 1.6 units lower
       than the top does, two and a half periods, the other colour). */
    REF_WALL_BANDS,
    REF_MESH_COUNT
} RefMesh;

typedef struct SmokeWindow {
    BTBHGPUWindow *window;
    BTBHGPUTexture *frame;
    uint32_t width;
    uint32_t height;
    BTBHGPUCustomMesh *ref[REF_MESH_COUNT];
    BTBHGPUCustomMesh *street[8];
    uint32_t street_count;
} SmokeWindow;

static void build_reference_meshes(SmokeWindow *smoke) {
    MeshBuilder glossy = {0};
    MeshBuilder rough = {0};
    const float up[3] = {0.0f, 1.0f, 0.0f};
    const float white[3] = {1.0f, 1.0f, 1.0f};
    for (int j = (int)(WALL_Z / CELL); j < (int)(12.0f / CELL); ++j) {
        for (int i = (int)(-14.0f / CELL); i < (int)(14.0f / CELL); ++i) {
            const float x0 = (float)i * CELL;
            const float z0 = (float)j * CELL;
            MeshBuilder *mesh = cell_rough(i, j) ? &rough : &glossy;
            mesh_quad(mesh, (float[3]){x0, 0.0f, z0 + CELL}, (float[3]){x0 + CELL, 0.0f, z0 + CELL},
                (float[3]){x0 + CELL, 0.0f, z0}, (float[3]){x0, 0.0f, z0}, up, white);
        }
    }
    smoke->ref[REF_FLOOR_GLOSSY] = mesh_create(smoke->window, &glossy);
    smoke->ref[REF_FLOOR_ROUGH] = mesh_create(smoke->window, &rough);
    MeshBuilder line = {0};
    mesh_quad(&line, (float[3]){LINE_X - 0.5f * LINE_WIDTH, 0.003f, 2.5f},
        (float[3]){LINE_X + 0.5f * LINE_WIDTH, 0.003f, 2.5f}, (float[3]){LINE_X + 0.5f * LINE_WIDTH, 0.003f, -1.5f},
        (float[3]){LINE_X - 0.5f * LINE_WIDTH, 0.003f, -1.5f}, up, white);
    smoke->ref[REF_LINE] = mesh_create(smoke->window, &line);
    /* The wall: columns 0.025 units wide, its vertex colours the stripes (grey). */
    MeshBuilder wall = {0};
    const float front[3] = {0.0f, 0.0f, 1.0f};
    for (int column = 0; column < 1120; ++column) {
        const float x0 = -14.0f + 0.025f * (float)column;
        const float x1 = x0 + 0.025f;
        const float c0[3] = {stripe(x0), stripe(x0), stripe(x0)};
        const float c1[3] = {stripe(x1), stripe(x1), stripe(x1)};
        const uint32_t a = mesh_vertex(&wall, (float[3]){x0, 0.0f, WALL_Z}, front, c0);
        const uint32_t b = mesh_vertex(&wall, (float[3]){x1, 0.0f, WALL_Z}, front, c1);
        const uint32_t c = mesh_vertex(&wall, (float[3]){x1, WALL_HEIGHT, WALL_Z}, front, c1);
        const uint32_t d = mesh_vertex(&wall, (float[3]){x0, WALL_HEIGHT, WALL_Z}, front, c0);
        mesh_triangles(&wall, a, b, c, d);
    }
    smoke->ref[REF_WALL] = mesh_create(smoke->window, &wall);
    MeshBuilder box = {0};
    mesh_box(&box, 3.5f, 5.0f, 0.0f, 0.8f, -1.0f, 0.5f, white);
    smoke->ref[REF_BOX] = mesh_create(smoke->window, &box);
    /* The storefront's floor: a rough strip along the wall's foot from 0.02 to 0.32 units deep across x (a render pixel
       or three on the screen), the glossy floor beyond it; columns 0.25 units wide. */
    MeshBuilder store_glossy = {0};
    MeshBuilder store_rough = {0};
    for (int column = 0; column < 112; ++column) {
        const float x0 = -14.0f + 0.25f * (float)column;
        const float x1 = x0 + 0.25f;
        const float edge0 = WALL_Z + 0.02f + 0.30f * (float)column / 112.0f;
        const float edge1 = WALL_Z + 0.02f + 0.30f * (float)(column + 1) / 112.0f;
        mesh_quad(&store_rough, (float[3]){x0, 0.0f, edge0}, (float[3]){x1, 0.0f, edge1}, (float[3]){x1, 0.0f, WALL_Z},
            (float[3]){x0, 0.0f, WALL_Z}, up, white);
        mesh_quad(&store_glossy, (float[3]){x0, 0.0f, 12.0f}, (float[3]){x1, 0.0f, 12.0f}, (float[3]){x1, 0.0f, edge1},
            (float[3]){x0, 0.0f, edge0}, up, white);
    }
    smoke->ref[REF_STORE_GLOSSY] = mesh_create(smoke->window, &store_glossy);
    smoke->ref[REF_STORE_ROUGH] = mesh_create(smoke->window, &store_rough);
    MeshBuilder bands = {0};
    for (int row = 0; row < 140; ++row) {
        const float y0 = 0.05f * (float)row;
        const float y1 = y0 + 0.05f;
        const float s0 = 0.5f + 0.5f * sinf(6.2831853f * y0 / 0.64f);
        const float s1 = 0.5f + 0.5f * sinf(6.2831853f * y1 / 0.64f);
        const float c0[3] = {0.1f + 0.7f * s0, 0.1f + 0.7f * (1.0f - s0), 0.1f};
        const float c1[3] = {0.1f + 0.7f * s1, 0.1f + 0.7f * (1.0f - s1), 0.1f};
        const uint32_t a = mesh_vertex(&bands, (float[3]){-14.0f, y0, WALL_Z}, front, c0);
        const uint32_t b = mesh_vertex(&bands, (float[3]){14.0f, y0, WALL_Z}, front, c0);
        const uint32_t c = mesh_vertex(&bands, (float[3]){14.0f, y1, WALL_Z}, front, c1);
        const uint32_t d = mesh_vertex(&bands, (float[3]){-14.0f, y1, WALL_Z}, front, c1);
        mesh_triangles(&bands, a, b, c, d);
    }
    smoke->ref[REF_WALL_BANDS] = mesh_create(smoke->window, &bands);
}

static void instance(float out[24], const float colour[4]) {
    memset(out, 0, 24 * sizeof(float));
    out[0] = 1.0f;
    out[5] = 1.0f;
    out[10] = 1.0f;
    out[15] = 1.0f;
    memcpy(&out[16], colour, 4 * sizeof(float));
}

static BTBHGPUSceneGeometryBatch batch_of(BTBHGPUCustomMesh *mesh, uint32_t first, float roughness, bool unlit) {
    BTBHGPUSceneGeometryBatch batch;
    memset(&batch, 0, sizeof(batch));
    batch.kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
    batch.custom_mesh = mesh;
    batch.material_slot = -1;
    batch.first_instance = first;
    batch.instance_count = 1u;
    batch.albedo_red = 255u;
    batch.albedo_green = 255u;
    batch.albedo_blue = 255u;
    batch.albedo_alpha = 255u;
    batch.uv_scale_x = 1.0f;
    batch.uv_scale_y = 1.0f;
    batch.roughness = roughness;
    batch.occlusion = 1.0f;
    batch.unlit_enabled = unlit ? 1u : 0u;
    batch.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS;
    batch.cull_mode = BTBH_GPU_SCENE_CULL_NONE;
    batch.stencil_pass = BTBH_GPU_SCENE_STENCIL_REPLACE;   /* (with compare ALWAYS and reference 0: no stencil) */
    return batch;
}

static BTBHGPUSceneLighting lighting_plain(void) {
    BTBHGPUSceneLighting lighting;
    memset(&lighting, 0, sizeof(lighting));
    lighting.ambient_red = 1.0f;
    lighting.ambient_green = 1.0f;
    lighting.ambient_blue = 1.0f;
    lighting.ambient_energy = 0.35f;
    lighting.directional_energy = 1.2f;
    lighting.directional_red = 1.0f;
    lighting.directional_green = 1.0f;
    lighting.directional_blue = 1.0f;
    lighting.directional_x = 0.3f;
    lighting.directional_y = -1.0f;
    lighting.directional_z = 0.2f;
    lighting.spot_range = 8.0f;
    lighting.spot_falloff = 1.0f;
    lighting.spot_inner_cutoff = 1.0f;
    return lighting;
}

typedef enum SSRMode {
    SSR_OFF = 0,
    SSR_FULL = 1,
    SSR_HALF = 2,
    SSR_HALF_FLAG_ONLY = 3   /* the flag with SSR off */
} SSRMode;

static BTBHGPUScenePost post_of(SSRMode mode) {
    BTBHGPUScenePost post;
    memset(&post, 0, sizeof(post));
    post.tonemap_white = 1.0f;
    post.exposure = 1.0f;
    post.contrast = 1.0f;
    post.saturation = 1.0f;
    post.blur_curve = 1.0f;
    post.tonemap_mode = BTBH_GPU_SCENE_TONEMAP_REINHARD;
    post.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
    post.temporal_camera_near = CAMERA_NEAR;
    post.temporal_camera_far = CAMERA_FAR;
    post.temporal_vertical_fov = CAMERA_FOV;
    post.temporal_frame_seconds = 1.0f / 60.0f;
    post.temporal_meters_per_unit = 1.0f;
    post.temporal_reactive_scale = 1.0f;
    if (mode == SSR_FULL || mode == SSR_HALF) {
        /* Be The Bullet Hell v2's settings (its day's intensity). */
        post.ssr_intensity = 5.0f;
        post.ssr_max_roughness = 0.35f;
        post.ssr_max_distance = 24.0f;
        post.ssr_thickness = 0.6f;
    }
    post.flags = (uint8_t)(BTBH_GPU_SCENE_POST_SSR_SURFACE_REFLECTIVITY | BTBH_GPU_SCENE_POST_SSR_FACING_HITS);
    if (mode == SSR_HALF || mode == SSR_HALF_FLAG_ONLY) {
        post.flags |= (uint8_t)BTBH_GPU_SCENE_POST_SSR_HALF_RESOLUTION;
    }
    return post;
}

/* What a frame draws: the scene, its look and how it is presented. */
typedef struct Params {
    const ShaderSet *shaders;
    SSRMode ssr;
    /* The reference scene: 0 as described; 1 the contact variant (the wall lit and glossy in red, the floor blue);
       2 the ID frame (every batch unlit in a flat colour: glossy floor red, rough floor green, the line blue, the
       wall yellow, the box magenta); 3 the storefront (the contact variant's wall, a thin rough strip at its foot, the
       glossy blue floor beyond); 4 its ID frame; 5 the reference scene with a wall banded by height (its ID frame
       variant 2's). The street (street 1) instead. */
    int variant;
    /* An orthographic camera (the reference scene's, 9 units high) instead of the perspective. */
    bool orthographic;
    bool street;
    /* Two views of one camera split along a line through the frame's centre at `split_degrees` from upright (90: no
       split); with colour_split view 0 sees a red copy, view 1 a blue one. */
    bool split;
    float split_degrees;
    bool colour_split;
    /* The line's point: the frame's centre moved this far along its normal (0.5 upright: through pixel centres). */
    float split_offset;
    uint32_t render_width;
    uint32_t render_height;
    uint8_t upscale_mode;
    uint8_t ssao_enabled;
    float max_roughness;   /* 0: the post's */
    float pan;             /* the camera's shift along x */
    bool refused;
    /* RFC 0021 phase 2: every batch's surface_time (the rain's rings move with it), the lighting's rain, the post's
       temporal_reset, the views' BTBH_GPU_SCENE_VIEW_TEMPORAL_RESET (bit n: view n), the reference scene's box moved
       along x and drawn bright (unlit, warm white), and on the street 6 emissive cubes circling at `time`. */
    float time;
    float rain;
    bool reset;
    uint32_t view_reset_mask;
    float box_shift;
    bool box_bright;
    bool cubes;
    /* The orthographic camera's far plane (its depth range is far minus near; 0: CAMERA_FAR), and the street's cubes
       unlit in an infinite colour, which the scene target keeps as it is (a finite value past the half floats it holds as
       their largest, 65504). */
    float far_plane;
    bool cubes_infinite;
} Params;

static Params params_default(void) {
    Params params;
    memset(&params, 0, sizeof(params));
    params.shaders = &shaders;
    params.render_width = REF;
    params.render_height = REF;
    params.upscale_mode = BTBH_GPU_SCENE_UPSCALE_LINEAR;
    return params;
}

static SmokeCamera reference_camera(const Params *params, uint32_t width, uint32_t height) {
    /* (The orthographic camera looks down more steeply, so that the floor shows past the box's top.) */
    const float eye[3] = {params->pan, params->orthographic ? 8.0f : 3.0f, 8.0f};
    /* (The storefront's camera turns a little, so the wall's foot crosses the half-size blocks at every phase.) */
    const float target[3] = {params->pan + (params->variant == 3 || params->variant == 4 ? 1.2f : 0.0f), 0.8f, -2.0f};
    return look_at_with(eye, target, width, height, params->orthographic ? 9.0f : 0.0f, params->far_plane);
}

#define MAX_BATCHES 32u

typedef struct SceneBuild {
    BTBHGPUSceneGeometryBatch batches[MAX_BATCHES];
    float instances[MAX_BATCHES][24];
    uint32_t count;
    uint8_t visibility[2][MAX_BATCHES];
    /* (RFC 0021 phase 2: each instance's motion since the frame before, for FSR 3; the street's cubes move.) */
    float motions[MAX_BATCHES][4];
} SceneBuild;

static void add_batch(SceneBuild *scene, BTBHGPUSceneGeometryBatch batch, const float colour[4], int view) {
    assert(scene->count < MAX_BATCHES);
    batch.first_instance = scene->count;
    instance(scene->instances[scene->count], colour);
    scene->batches[scene->count] = batch;
    scene->visibility[0][scene->count] = view != 1 ? 1u : 0u;
    scene->visibility[1][scene->count] = view != 0 ? 1u : 0u;
    scene->count += 1u;
}

/* The reference scene's batches, in `tint` (view: -1 both views, else the one that sees them). */
static void reference_batches(SmokeWindow *smoke, const Params *params, SceneBuild *scene, const float tint[3],
    int view) {
    const float grey[4] = {0.32f * tint[0], 0.32f * tint[1], 0.32f * tint[2], 1.0f};
    const float blue_floor[4] = {0.10f, 0.25f, 1.0f, 1.0f};
    const float stripes[4] = {tint[0], tint[1], tint[2], 1.0f};
    const float red_wall[4] = {1.0f, 0.0f, 0.0f, 1.0f};
    const float box[4] = {0.10f * tint[0] + 0.2f * tint[1], 0.5f * tint[1], 0.10f * tint[2], 1.0f};
    if (params->variant == 3 || params->variant == 4) {
        const bool ids = params->variant == 4;
        add_batch(scene, batch_of(smoke->ref[REF_STORE_GLOSSY], 0u, ids ? 1.0f : 0.05f, ids),
            ids ? (float[4]){1, 0, 0, 1} : blue_floor, view);
        add_batch(scene, batch_of(smoke->ref[REF_STORE_ROUGH], 0u, ids ? 1.0f : 0.6f, ids),
            ids ? (float[4]){0, 1, 0, 1} : blue_floor, view);
        add_batch(scene, batch_of(smoke->ref[REF_WALL], 0u, ids ? 1.0f : 0.05f, ids),
            ids ? (float[4]){1, 1, 0, 1} : red_wall, view);
        return;
    }
    if (params->variant == 2) {
        add_batch(scene, batch_of(smoke->ref[REF_FLOOR_GLOSSY], 0u, 1.0f, true), (float[4]){1, 0, 0, 1}, view);
        add_batch(scene, batch_of(smoke->ref[REF_FLOOR_ROUGH], 0u, 1.0f, true), (float[4]){0, 1, 0, 1}, view);
        BTBHGPUSceneGeometryBatch line = batch_of(smoke->ref[REF_LINE], 0u, 1.0f, true);
        line.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL;
        add_batch(scene, line, (float[4]){0, 0, 1, 1}, view);
        add_batch(scene, batch_of(smoke->ref[REF_WALL], 0u, 1.0f, true), (float[4]){1, 1, 0, 1}, view);
        add_batch(scene, batch_of(smoke->ref[REF_BOX], 0u, 1.0f, true), (float[4]){1, 0, 1, 1}, view);
        return;
    }
    const bool contact = params->variant == 1;
    add_batch(scene, batch_of(smoke->ref[REF_FLOOR_GLOSSY], 0u, 0.05f, false), contact ? blue_floor : grey, view);
    add_batch(scene, batch_of(smoke->ref[REF_FLOOR_ROUGH], 0u, 0.6f, false), contact ? blue_floor : grey, view);
    BTBHGPUSceneGeometryBatch line = batch_of(smoke->ref[REF_LINE], 0u, 0.05f, false);
    line.depth_compare = BTBH_GPU_SCENE_DEPTH_LESS_EQUAL;
    add_batch(scene, line, grey, view);
    /* (Variant 5: the banded wall, so that the box's top and the floor behind it reflect other colours.) */
    add_batch(scene, batch_of(smoke->ref[params->variant == 5 ? REF_WALL_BANDS : REF_WALL], 0u, contact ? 0.05f : 1.0f,
        !contact), contact ? red_wall : stripes, view);
    /* (Split in colours, the box is unlit: a lit one's white specular highlight would put the other colour in
       the reflection.) */
    add_batch(scene, batch_of(smoke->ref[REF_BOX], 0u, 0.05f, params->colour_split || params->box_bright),
        params->box_bright ? (float[4]){1.0f, 0.9f, 0.6f, 1.0f} : box, view);
    /* (RFC 0021 phase 2: the box moved along x.) */
    scene->instances[scene->count - 1u][12] = params->box_shift;
}

/* ---- The street ---- */

typedef enum StreetMesh {
    STREET_GROUND = 0,
    STREET_WATER,
    STREET_ICE,
    STREET_FACADE,
    STREET_BOXES,
    STREET_MESH_COUNT
} StreetMesh;

static void build_street_meshes(SmokeWindow *smoke) {
    const float up[3] = {0.0f, 1.0f, 0.0f};
    const float front[3] = {0.0f, 0.0f, 1.0f};
    const float white[3] = {1.0f, 1.0f, 1.0f};
    MeshBuilder ground = {0};
    MeshBuilder water = {0};
    MeshBuilder ice = {0};
    /* The street (paving) over z -4..12, a river across it (z 0.5..2) and an ice pond by the facades (x -8..-2,
       z -3.5..-0.5). */
    for (int j = -8; j < 24; ++j) {
        for (int i = -40; i < 40; ++i) {
            const float x0 = (float)i * 0.5f;
            const float z0 = (float)j * 0.5f;
            const float cx = x0 + 0.25f;
            const float cz = z0 + 0.25f;
            MeshBuilder *mesh = &ground;
            if (cz > 0.5f && cz < 2.0f) {
                mesh = &water;
            } else if (cx > -8.0f && cx < -2.0f && cz > -3.5f && cz < -0.5f) {
                mesh = &ice;
            }
            mesh_quad(mesh, (float[3]){x0, 0.0f, z0 + 0.5f}, (float[3]){x0 + 0.5f, 0.0f, z0 + 0.5f},
                (float[3]){x0 + 0.5f, 0.0f, z0}, (float[3]){x0, 0.0f, z0}, up, white);
        }
    }
    smoke->street[STREET_GROUND] = mesh_create(smoke->window, &ground);
    smoke->street[STREET_WATER] = mesh_create(smoke->window, &water);
    smoke->street[STREET_ICE] = mesh_create(smoke->window, &ice);
    /* Facades of glass at z -4, 7 high, in slabs of different setbacks (silhouettes against each other). */
    MeshBuilder facade = {0};
    for (int slab = 0; slab < 8; ++slab) {
        const float x0 = -20.0f + 5.0f * (float)slab;
        const float z = WALL_Z - 0.6f * (float)(slab % 3);
        mesh_quad(&facade, (float[3]){x0, 0.0f, z}, (float[3]){x0 + 5.0f, 0.0f, z}, (float[3]){x0 + 5.0f, 7.0f, z},
            (float[3]){x0, 7.0f, z}, front, white);
    }
    smoke->street[STREET_FACADE] = mesh_create(smoke->window, &facade);
    /* Boxes on the street and signs before the facades, unlit in bright colours (what the wet street, the water and
       the ice reflect; unlit, they take no reflection). */
    static const float colours[6][3] = {
        {0.95f, 0.55f, 0.20f}, {0.20f, 0.75f, 0.95f}, {0.90f, 0.90f, 0.85f}, {0.95f, 0.25f, 0.45f},
        {0.35f, 0.90f, 0.40f}, {0.90f, 0.80f, 0.20f}
    };
    const float spots[5][2] = {{-6.0f, 3.0f}, {-1.0f, 4.0f}, {3.0f, 2.5f}, {6.5f, 5.5f}, {9.0f, -1.5f}};
    for (int copy = 0; copy < 2; ++copy) {
        /* (Copy 1, white, for the ID frame: an ID wants a flat colour.) */
        MeshBuilder boxes = {0};
        for (int index = 0; index < 5; ++index) {
            mesh_box(&boxes, spots[index][0], spots[index][0] + 1.2f, 0.0f, 0.6f + 0.3f * (float)index, spots[index][1],
                spots[index][1] + 1.0f, copy == 0 ? colours[index] : white);
        }
        for (int sign = 0; sign < 6; ++sign) {
            const float x0 = -13.0f + 4.5f * (float)sign;
            mesh_quad(&boxes, (float[3]){x0, 0.6f, -3.3f}, (float[3]){x0 + 2.4f, 0.6f, -3.3f},
                (float[3]){x0 + 2.4f, 4.5f, -3.3f}, (float[3]){x0, 4.5f, -3.3f}, front, copy == 0 ? colours[sign] : white);
        }
        smoke->street[copy == 0 ? STREET_BOXES : STREET_MESH_COUNT] = mesh_create(smoke->window, &boxes);
    }
    /* (RFC 0021 phase 2: a unit cube, the circling cubes'.) */
    MeshBuilder cube = {0};
    mesh_box(&cube, -0.5f, 0.5f, -0.5f, 0.5f, -0.5f, 0.5f, white);
    smoke->street[STREET_MESH_COUNT + 1u] = mesh_create(smoke->window, &cube);
    smoke->street_count = STREET_MESH_COUNT + 2u;
}

/* RFC 0021 phase 2: circling cube `index`'s place at `time` (seconds). */
static void cube_place(uint32_t index, float time, float place[3]) {
    const float radius = 1.5f + 0.9f * (float)index;
    const float speed = (index % 2u == 0u ? 1.0f : -1.0f) * (0.6f + 0.25f * (float)index);
    const float angle = 1.3f * (float)index + speed * time;
    place[0] = radius * cosf(angle);
    place[1] = 0.45f + 0.35f * (1.0f + sinf(1.3f * time + (float)index));
    place[2] = 3.0f + 0.6f * radius * sinf(angle);
}

static void street_batches(SmokeWindow *smoke, const Params *params, SceneBuild *scene) {
    const bool ids = params->variant == 2;
    if (ids) {
        static const float colours[STREET_MESH_COUNT][4] = {
            {1, 0, 0, 1}, {0, 1, 0, 1}, {0, 0, 1, 1}, {1, 1, 0, 1}, {1, 0, 1, 1}
        };
        for (uint32_t index = 0u; index < STREET_MESH_COUNT; ++index) {
            BTBHGPUCustomMesh *mesh = smoke->street[index == STREET_BOXES ? STREET_MESH_COUNT : index];
            add_batch(scene, batch_of(mesh, 0u, 1.0f, true), colours[index], -1);
        }
        return;
    }
    /* Be The Bullet Hell v2's paving in the rain (pattern 4), its water (lit, 0.07), still ice, its window glass
       (pattern 5, 0.12) and the unlit boxes and signs. */
    BTBHGPUSceneGeometryBatch ground = batch_of(smoke->street[STREET_GROUND], 0u, 0.5f, false);
    ground.detail_parameters[0] = 0.05f;
    ground.detail_parameters[1] = 0.003f;
    ground.detail_parameters[2] = 2.0f;
    ground.detail_parameters[3] = 4.0f;
    add_batch(scene, ground, (float[4]){0.45f, 0.45f, 0.42f, 1.0f}, -1);
    BTBHGPUSceneGeometryBatch water = batch_of(smoke->street[STREET_WATER], 0u, 0.07f, false);
    add_batch(scene, water, (float[4]){0.30f, 0.40f, 0.48f, 1.0f}, -1);
    BTBHGPUSceneGeometryBatch ice = batch_of(smoke->street[STREET_ICE], 0u, 1.0f, false);
    ice.surface_variant = BTBH_GPU_SCENE_SURFACE_ICE;
    ice.surface_parameters1[0] = 0.2f;
    add_batch(scene, ice, (float[4]){0.55f, 0.70f, 0.80f, 1.0f}, -1);
    BTBHGPUSceneGeometryBatch glass = batch_of(smoke->street[STREET_FACADE], 0u, 0.12f, false);
    glass.detail_parameters[1] = 0.06f;
    glass.detail_parameters[2] = 3.0f;
    glass.detail_parameters[3] = 5.0f;
    add_batch(scene, glass, (float[4]){0.55f, 0.60f, 0.70f, 1.0f}, -1);
    add_batch(scene, batch_of(smoke->street[STREET_BOXES], 0u, 0.9f, true), (float[4]){1.0f, 1.0f, 1.0f, 1.0f}, -1);
    if (params->cubes) {
        /* RFC 0021 phase 2: 6 emissive cubes (gold, and red every third: v2's kaiju effects), circling at `time`. */
        for (uint32_t index = 0u; index < 6u; ++index) {
            BTBHGPUSceneGeometryBatch cube = batch_of(smoke->street[STREET_MESH_COUNT + 1u], 0u, 0.9f, false);
            cube.emission_red = 255u;
            cube.emission_green = index % 3u == 2u ? 60u : 190u;
            cube.emission_blue = index % 3u == 2u ? 30u : 60u;
            cube.emission_energy = 8.0f;
            cube.unlit_enabled = params->cubes_infinite ? 1u : 0u;
            add_batch(scene, cube, (float[4]){1.0f, 0.8f, 0.3f, 1.0f}, -1);
            if (params->cubes_infinite) {
                for (uint32_t channel = 0u; channel < 3u; ++channel) {
                    scene->instances[scene->count - 1u][16u + channel] = INFINITY;
                }
            }
            float place[3];
            float before[3];
            cube_place(index, params->time, place);
            cube_place(index, params->time - 1.0f / 60.0f, before);
            float *instance_data = scene->instances[scene->count - 1u];
            const float size = 0.35f + 0.1f * (float)(index % 3u);
            instance_data[0] = size;
            instance_data[5] = size;
            instance_data[10] = size;
            instance_data[12] = place[0];
            instance_data[13] = place[1];
            instance_data[14] = place[2];
            scene->motions[scene->count - 1u][0] = place[0] - before[0];
            scene->motions[scene->count - 1u][1] = place[1] - before[1];
            scene->motions[scene->count - 1u][2] = place[2] - before[2];
        }
    }
}

static SmokeCamera street_camera(const Params *params, uint32_t width, uint32_t height) {
    const float eye[3] = {params->pan, 3.5f, 10.0f};
    const float target[3] = {params->pan, 0.5f, -2.0f};
    return look_at_with(eye, target, width, height, params->orthographic ? 9.0f : 0.0f, params->far_plane);
}
/* ---- Presenting ---- */

static BTBHGPUResult present(SmokeWindow *smoke, const Params *params, BTBHGPUSceneReport *report) {
    SceneBuild scene;
    memset(&scene, 0, sizeof(scene));
    const float white[3] = {1.0f, 1.0f, 1.0f};
    if (params->street) {
        street_batches(smoke, params, &scene);
    } else if (params->colour_split) {
        reference_batches(smoke, params, &scene, (float[3]){1.0f, 0.0f, 0.0f}, 0);
        reference_batches(smoke, params, &scene, (float[3]){0.0f, 0.0f, 1.0f}, 1);
    } else {
        reference_batches(smoke, params, &scene, white, -1);
    }
    BTBHGPUSceneLighting lighting = lighting_plain();
    if (params->street) {
        lighting.surface_wetness = 1.0f;
    }
    /* (RFC 0021 phase 2: the rain, the batches' time, the cut and the cubes' motions.) */
    lighting.rain = params->rain;
    for (uint32_t index = 0u; index < scene.count; ++index) {
        scene.batches[index].surface_time = params->time;
    }
    BTBHGPUScenePost post = post_of(params->ssr);
    post.upscale_mode = params->upscale_mode;
    post.ssao_enabled = params->ssao_enabled;
    post.temporal_reset = params->reset ? 1u : 0u;
    if (params->cubes && params->upscale_mode == BTBH_GPU_SCENE_UPSCALE_FSR3) {
        post.temporal_instance_motions = &scene.motions[0][0];
        post.temporal_instance_motion_count = scene.count;
    }
    if (params->max_roughness > 0.0f && post.ssr_max_roughness > 0.0f) {
        post.ssr_max_roughness = params->max_roughness;
    }
    const SmokeCamera camera = params->street ? street_camera(params, smoke->width, smoke->height)
                                              : reference_camera(params, smoke->width, smoke->height);
    const ShaderSet *set = params->shaders;
    if (!params->split) {
        return btbh_gpu_window_scene_present_instances(smoke->window, set->paths[0], set->paths[1], set->paths[2],
            set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7], set->paths[8], set->paths[9],
            set->paths[10], SMOKE_SHADER_FORMAT, params->render_width, params->render_height, camera.view_projection,
            camera.right, camera.up, camera.position, &lighting, &post, &scene.instances[0][0], scene.count,
            scene.count, params->refused ? NULL : scene.batches, params->refused ? 0u : scene.count, 0u, 0u, 0u, 255u,
            report);
    }
    BTBHGPUSceneView views[2];
    memset(views, 0, sizeof(views));
    /* The line through the frame's centre at split_degrees from upright: view 0 on its left (or upper) side. */
    const float angle = params->split_degrees * 3.14159265f / 180.0f;
    const float nx = cosf(angle);
    const float ny = -sinf(angle);
    for (uint32_t index = 0u; index < 2u; ++index) {
        memcpy(views[index].view_projection, camera.view_projection, sizeof(views[index].view_projection));
        memcpy(views[index].right, camera.right, sizeof(views[index].right));
        memcpy(views[index].up, camera.up, sizeof(views[index].up));
        memcpy(views[index].position, camera.position, sizeof(views[index].position));
        const float sign = index == 0u ? -1.0f : 1.0f;
        views[index].clip[0] = sign * nx;
        views[index].clip[1] = sign * ny;
        const float point_x = 0.5f * (float)smoke->width + params->split_offset * nx;
        const float point_y = 0.5f * (float)smoke->height + params->split_offset * ny;
        views[index].clip[2] = -sign * (nx * point_x + ny * point_y);
        if (params->colour_split) {
            views[index].visibility = scene.visibility[index];
        }
        views[index].flags = (params->view_reset_mask >> index) & 1u ? BTBH_GPU_SCENE_VIEW_TEMPORAL_RESET : 0u;
    }
    BTBHGPUSceneViewReport view_reports[2];
    return btbh_gpu_window_scene_present_views(smoke->window, set->paths[0], set->paths[1], set->paths[2],
        set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7], set->paths[8], set->paths[9],
        set->paths[10], SMOKE_SHADER_FORMAT, params->render_width, params->render_height, views, 2u, &lighting, &post,
        &scene.instances[0][0], scene.count, scene.count, scene.batches, NULL, NULL, scene.count, 0u, 0u, 0u, 255u,
        view_reports, report);
}

/* ---- Read-backs ---- */

static uint8_t *read_gpu_texture(BTBHGPUWindow *window, SDL_GPUTexture *texture, uint32_t width, uint32_t height,
    uint32_t texel) {
    SDL_GPUDevice *device = window->device->gpu;
    const uint32_t size = width * height * texel;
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
    region.texture = texture;
    region.w = width;
    region.h = height;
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
    uint8_t *bytes = malloc(size);
    assert(bytes != NULL);
    const void *mapped = SDL_MapGPUTransferBuffer(device, transfer, false);
    assert(mapped != NULL);
    memcpy(bytes, mapped, size);
    SDL_UnmapGPUTransferBuffer(device, transfer);
    SDL_ReleaseGPUTransferBuffer(device, transfer);
    return bytes;
}

static uint8_t *read_texture_rgba8(BTBHGPUWindow *window, BTBHGPUTexture *texture) {
    assert(SDL_GPUTextureFormatTexelBlockSize(texture->format) == 4u);
    uint8_t *pixels = read_gpu_texture(window, texture->texture, texture->width, texture->height, 4u);
    if (texture->format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM ||
        texture->format == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB) {
        for (uint32_t index = 0u; index < texture->width * texture->height * 4u; index += 4u) {
            const uint8_t blue = pixels[index];
            pixels[index] = pixels[index + 2u];
            pixels[index + 2u] = blue;
        }
    }
    return pixels;
}

static void dump(const char *name, const uint8_t *pixels, uint32_t width, uint32_t height) {
    const char *directory = SDL_getenv("BTBH_SSR_HALF_SMOKE_DUMP");
    if (directory == NULL) {
        return;
    }
    char path[1024];
    (void)snprintf(path, sizeof(path), "%s/%s.png", directory, name);
    (void)btbh_gpu_write_png_rgba8(path, width, height, pixels);
}

/* Presents (which must succeed), copies the frame out and reads it back. */
static uint8_t *frame_pixels(SmokeWindow *smoke, const Params *params, BTBHGPUSceneReport *out_report) {
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = present(smoke, params, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "present: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    BTBHGPUTextureReport copied;
    const BTBHGPUResult copy_result = btbh_gpu_window_copy_pending_scene_texture(smoke->window, smoke->frame, &copied);
    if (copy_result != BTBH_GPU_OK) {
        fprintf(stderr, "copy: %s\n", copied.message);
    }
    assert(copy_result == BTBH_GPU_OK);
    if (out_report != NULL) {
        *out_report = report;
    }
    return read_texture_rgba8(smoke->window, smoke->frame);
}

static uint32_t differing_pixels(const uint8_t *a, const uint8_t *b, uint32_t count) {
    uint32_t differing = 0u;
    for (uint32_t index = 0u; index < count; ++index) {
        if (memcmp(a + index * 4u, b + index * 4u, 4u) != 0) {
            differing += 1u;
        }
    }
    return differing;
}

/* The reflection term at pixel `index` (four bytes a pixel), channel by channel: frame minus the frame without SSR. */
static void term(const uint8_t *frame, const uint8_t *off, uint32_t index, int out[3]) {
    for (int channel = 0; channel < 3; ++channel) {
        out[channel] = (int)frame[index * 4u + (uint32_t)channel] - (int)off[index * 4u + (uint32_t)channel];
    }
}

static int term_max(const uint8_t *frame, const uint8_t *off, uint32_t index) {
    int t[3];
    term(frame, off, index, t);
    return SDL_max(abs(t[0]), SDL_max(abs(t[1]), abs(t[2])));
}

static int term_error(const uint8_t *a, const uint8_t *b, const uint8_t *off, uint32_t index) {
    int ta[3];
    int tb[3];
    term(a, off, index, ta);
    term(b, off, index, tb);
    return SDL_max(abs(ta[0] - tb[0]), SDL_max(abs(ta[1] - tb[1]), abs(ta[2] - tb[2])));
}

/* The ID frame's class at a pixel (reference_batches' variant 2, street_batches' ids). */
typedef enum PixelClass {
    CLASS_NONE = 0,
    CLASS_FLOOR,        /* the glossy floor; the street's paving */
    CLASS_ROUGH,        /* the rough floor; the street's water */
    CLASS_LINE,         /* the line; the street's ice */
    CLASS_WALL,         /* the wall; the street's glass */
    CLASS_BOX
} PixelClass;

static PixelClass class_at(const uint8_t *ids, uint32_t index) {
    const bool r = ids[index * 4u] > 128u;
    const bool g = ids[index * 4u + 1u] > 128u;
    const bool b = ids[index * 4u + 2u] > 128u;
    if (r && g && !b) {
        return CLASS_WALL;
    }
    if (r && b) {
        return CLASS_BOX;
    }
    if (r) {
        return CLASS_FLOOR;
    }
    if (g) {
        return CLASS_ROUGH;
    }
    if (b) {
        return CLASS_LINE;
    }
    return CLASS_NONE;
}

/* Whether every pixel within `radius` of (x, y) is of class `which` (and inside the frame). */
static bool class_around(const uint8_t *ids, uint32_t width, uint32_t height, int x, int y, int radius,
    PixelClass which) {
    for (int dy = -radius; dy <= radius; ++dy) {
        for (int dx = -radius; dx <= radius; ++dx) {
            const int px = x + dx;
            const int py = y + dy;
            if (px < 0 || py < 0 || px >= (int)width || py >= (int)height ||
                class_at(ids, (uint32_t)py * width + (uint32_t)px) != which) {
                return false;
            }
        }
    }
    return true;
}

static int compare_ints(const void *a, const void *b) {
    return *(const int *)a - *(const int *)b;
}

/* The share of `values` (count) at or under `limit`. */
static double share_within(int *values, uint32_t count, int limit) {
    uint32_t within = 0u;
    for (uint32_t index = 0u; index < count; ++index) {
        within += values[index] <= limit ? 1u : 0u;
    }
    return count > 0u ? (double)within / (double)count : 1.0;
}

static SmokeWindow open_window(BTBHGPUDevice *device, const char *title, uint32_t width, uint32_t height) {
    SmokeWindow smoke;
    memset(&smoke, 0, sizeof(smoke));
    smoke.width = width;
    smoke.height = height;
    const BTBHGPUWindowDescriptor descriptor = {
        .title = title,
        .width = (int)width,
        .height = (int)height,
        .hidden = 1,
        .high_pixel_density = 0,
    };
    BTBHGPUWindowReport report;
    memset(&report, 0, sizeof(report));
    smoke.window = btbh_gpu_window_create(&descriptor, &report);
    assert(smoke.window != NULL);
    assert(btbh_gpu_window_claim(device, smoke.window, &report) == BTBH_GPU_OK);
    build_reference_meshes(&smoke);
    build_street_meshes(&smoke);
    BTBHGPUTextureReport texture_report;
    smoke.frame = btbh_gpu_window_render_target_create(smoke.window, width, height, BTBH_GPU_TEXTURE_FILTER_LINEAR,
        &texture_report);
    assert(smoke.frame != NULL);
    return smoke;
}

static void close_window(SmokeWindow *smoke) {
    btbh_gpu_texture_destroy(smoke->frame);
    for (uint32_t index = 0u; index < REF_MESH_COUNT; ++index) {
        btbh_gpu_custom_mesh_destroy(smoke->ref[index]);
    }
    for (uint32_t index = 0u; index < smoke->street_count; ++index) {
        btbh_gpu_custom_mesh_destroy(smoke->street[index]);
    }
    btbh_gpu_window_destroy(smoke->window);
}

static bool half_targets_exist(SmokeWindow *smoke) {
    SDL_GPUTexture *targets[4] = {NULL, NULL, NULL, NULL};
    uint32_t width = 0u;
    uint32_t height = 0u;
    btbh_gpu_window_scene_ssr_half_textures(smoke->window, targets, &width, &height, NULL);
    return targets[0] != NULL || targets[1] != NULL || targets[2] != NULL || targets[3] != NULL;
}

/* ---- Renders into targets ---- */

/* As present, into `target` (render_to_target, or with `view` render_to_target_view). */
static BTBHGPUResult render_into(SmokeWindow *smoke, const Params *params, BTBHGPUTexture *target,
    const BTBHGPUSceneTargetView *view, BTBHGPUSceneReport *report) {
    SceneBuild scene;
    memset(&scene, 0, sizeof(scene));
    if (params->street) {
        street_batches(smoke, params, &scene);
    } else {
        reference_batches(smoke, params, &scene, (float[3]){1.0f, 1.0f, 1.0f}, -1);
    }
    BTBHGPUSceneLighting lighting = lighting_plain();
    /* (RFC 0021 phase 2: the street in the rain at the params' time, as present's.) */
    if (params->street) {
        lighting.surface_wetness = 1.0f;
    }
    lighting.rain = params->rain;
    for (uint32_t index = 0u; index < scene.count; ++index) {
        scene.batches[index].surface_time = params->time;
    }
    const BTBHGPUScenePost post = post_of(params->ssr);
    const SmokeCamera camera = params->street ? street_camera(params, target->width, target->height)
                                              : reference_camera(params, target->width, target->height);
    const ShaderSet *set = params->shaders;
    return btbh_gpu_window_scene_render_to_target_view(smoke->window, target, set->paths[0], set->paths[1],
        set->paths[2], set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7], set->paths[8],
        set->paths[9], set->paths[10], SMOKE_SHADER_FORMAT, params->render_width, params->render_height,
        camera.view_projection, camera.right, camera.up, camera.position, &lighting, &post, &scene.instances[0][0],
        scene.count, scene.count, scene.batches, NULL, NULL, scene.count, 0u, 0u, 0u, 255u, view, report);
}

static uint8_t *target_pixels(SmokeWindow *smoke, const Params *params, BTBHGPUTexture *target,
    const BTBHGPUSceneTargetView *view) {
    BTBHGPUSceneReport report;
    const BTBHGPUResult result = render_into(smoke, params, target, view, &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "render_to_target: %s\n", report.message);
    }
    assert(result == BTBH_GPU_OK);
    return read_texture_rgba8(smoke->window, target);
}

/* ---- Identity at zero ---- */

static void check_identity(BTBHGPUDevice *device) {
    /* Two windows of their own that present the same frames, one without the flag and one with it (FSR 3's history and
       jitter then match), and that nothing made before hides what the flag makes. */
    SmokeWindow a = open_window(device, "BTBH SSR half smoke (identity A)", REF, REF);
    SmokeWindow b = open_window(device, "BTBH SSR half smoke (identity B)", REF, REF);
    struct {
        const char *name;
        bool split;
        float degrees;
        uint8_t ssao;
        uint8_t upscale;
        uint32_t render;
    } cases[] = {
        {"one view", false, 0.0f, 0u, BTBH_GPU_SCENE_UPSCALE_LINEAR, REF},
        {"two views", true, 0.0f, 0u, BTBH_GPU_SCENE_UPSCALE_LINEAR, REF},
        {"HBAO", false, 0.0f, 2u, BTBH_GPU_SCENE_UPSCALE_LINEAR, REF},
        {"SSAO", false, 0.0f, 1u, BTBH_GPU_SCENE_UPSCALE_LINEAR, REF},
        {"two views at 30 degrees, HBAO", true, 30.0f, 2u, BTBH_GPU_SCENE_UPSCALE_LINEAR, REF},
        {"FSR 3 from half the size, HBAO", false, 0.0f, 2u, BTBH_GPU_SCENE_UPSCALE_FSR3, REF / 2u},
    };
    for (uint32_t index = 0u; index < sizeof(cases) / sizeof(cases[0]); ++index) {
        Params params = params_default();
        params.split = cases[index].split;
        params.split_degrees = cases[index].degrees;
        params.ssao_enabled = cases[index].ssao;
        params.upscale_mode = cases[index].upscale;
        params.render_width = cases[index].render;
        params.render_height = cases[index].render;
        uint32_t differing = 0u;
        uint8_t upscale = 0u;
        for (uint32_t frame = 0u; frame < 4u; ++frame) {
            BTBHGPUSceneReport report;
            params.ssr = SSR_OFF;
            uint8_t *without = frame_pixels(&a, &params, &report);
            upscale = report.upscale_mode;
            params.ssr = SSR_HALF_FLAG_ONLY;
            uint8_t *with = frame_pixels(&b, &params, NULL);
            differing += differing_pixels(without, with, REF * REF);
            free(without);
            free(with);
        }
        printf("identity, %s%s: the flag with SSR off, 4 frames: %u pixels differ from the frames without it\n",
            cases[index].name, cases[index].upscale == BTBH_GPU_SCENE_UPSCALE_FSR3 &&
            upscale != BTBH_GPU_SCENE_UPSCALE_FSR3 ? " (FSR 3 unavailable: FSR 1)" : "", differing);
        assert(differing == 0u);
    }
    /* Nothing of it was made: no target (and so no pass). */
    assert(!half_targets_exist(&b));
    printf("identity: frames with the flag and SSR off made no half-size target\n");
    /* SSR on, nothing glossy enough: the half-size frame is the full-resolution one, to the byte. */
    Params params = params_default();
    params.max_roughness = 0.001f;
    params.ssr = SSR_FULL;
    uint8_t *full = frame_pixels(&a, &params, NULL);
    params.ssr = SSR_HALF;
    uint8_t *half = frame_pixels(&b, &params, NULL);
    const uint32_t differing = differing_pixels(full, half, REF * REF);
    printf("identity: SSR on with nothing glossy enough, half against full: %u pixels differ\n", differing);
    assert(differing == 0u);
    assert(half_targets_exist(&b));
    free(full);
    free(half);
    close_window(&a);
    close_window(&b);
}

/* ---- The reference ---- */

typedef struct ReferenceFrames {
    uint8_t *ids;
    uint8_t *off;
    uint8_t *full;
    uint8_t *half;
} ReferenceFrames;

static ReferenceFrames reference_frames(SmokeWindow *smoke, Params params) {
    ReferenceFrames frames;
    const int variant = params.variant;
    params.variant = variant == 3 ? 4 : 2;
    params.ssr = SSR_OFF;
    frames.ids = frame_pixels(smoke, &params, NULL);
    params.variant = variant;
    frames.off = frame_pixels(smoke, &params, NULL);
    params.ssr = SSR_FULL;
    frames.full = frame_pixels(smoke, &params, NULL);
    params.ssr = SSR_HALF;
    frames.half = frame_pixels(smoke, &params, NULL);
    return frames;
}

static void free_frames(ReferenceFrames *frames) {
    free(frames->ids);
    free(frames->off);
    free(frames->full);
    free(frames->half);
}

/* The 4 x 4 blocks wholly of `which` (each pixel `radius` inside it) with half their pixels or more reflecting in
   `full`: their mean term's largest channel error against `half`. Returns the count; errors into `errors`. */
static uint32_t block_errors(const ReferenceFrames *frames, uint32_t width, uint32_t height, PixelClass which,
    int radius, double *errors, double *mean_error) {
    uint32_t count = 0u;
    double sum = 0.0;
    for (uint32_t by = 0u; by + 4u <= height; by += 4u) {
        for (uint32_t bx = 0u; bx + 4u <= width; bx += 4u) {
            bool inside = true;
            uint32_t reflecting = 0u;
            double mean_full[3] = {0.0, 0.0, 0.0};
            double mean_half[3] = {0.0, 0.0, 0.0};
            for (uint32_t y = by; y < by + 4u && inside; ++y) {
                for (uint32_t x = bx; x < bx + 4u; ++x) {
                    if (!class_around(frames->ids, width, height, (int)x, (int)y, radius, which)) {
                        inside = false;
                        break;
                    }
                    const uint32_t index = y * width + x;
                    reflecting += term_max(frames->full, frames->off, index) > REFLECTS ? 1u : 0u;
                    int tf[3];
                    int th[3];
                    term(frames->full, frames->off, index, tf);
                    term(frames->half, frames->off, index, th);
                    for (int channel = 0; channel < 3; ++channel) {
                        mean_full[channel] += tf[channel] / 16.0;
                        mean_half[channel] += th[channel] / 16.0;
                    }
                }
            }
            if (!inside || reflecting < 8u) {
                continue;
            }
            double error = 0.0;
            for (int channel = 0; channel < 3; ++channel) {
                error = fmax(error, fabs(mean_full[channel] - mean_half[channel]));
            }
            errors[count++] = error;
            sum += error;
        }
    }
    *mean_error = count > 0u ? sum / (double)count : 0.0;
    return count;
}

static void check_reference(SmokeWindow *smoke) {
    Params params = params_default();
    ReferenceFrames frames = reference_frames(smoke, params);
    dump("reference-ids", frames.ids, REF, REF);
    dump("reference-off", frames.off, REF, REF);
    dump("reference-full", frames.full, REF, REF);
    dump("reference-half", frames.half, REF, REF);
    /* The floor away from its edges (3 pixels): each pixel, and the 4 x 4 blocks. */
    int *errors = malloc(sizeof(int) * REF * REF);
    double *blocks = malloc(sizeof(double) * REF * REF / 16u);
    assert(errors != NULL && blocks != NULL);
    uint32_t count = 0u;
    double sum_full = 0.0;
    double sum_half = 0.0;
    for (uint32_t y = 0u; y < REF; ++y) {
        for (uint32_t x = 0u; x < REF; ++x) {
            const uint32_t index = y * REF + x;
            if (!class_around(frames.ids, REF, REF, (int)x, (int)y, 3, CLASS_FLOOR)) {
                continue;
            }
            int tf[3];
            int th[3];
            term(frames.full, frames.off, index, tf);
            term(frames.half, frames.off, index, th);
            sum_full += tf[0] + tf[1] + tf[2];
            sum_half += th[0] + th[1] + th[2];
            if (term_max(frames.full, frames.off, index) > REFLECTS) {
                errors[count++] = term_error(frames.half, frames.full, frames.off, index);
            }
        }
    }
    if (count < 20000u) {
        fprintf(stderr, "reference: only %u reflecting floor pixels away from edges\n", count);
    }
    assert(count >= 20000u);
    qsort(errors, count, sizeof(int), compare_ints);
    const double within = share_within(errors, count, PIXEL_TOLERANCE);
    double mean_block = 0.0;
    const uint32_t block_count = block_errors(&frames, REF, REF, CLASS_FLOOR, 3, blocks, &mean_block);
    uint32_t blocks_within = 0u;
    uint32_t blocks_within_twice = 0u;
    for (uint32_t index = 0u; index < block_count; ++index) {
        blocks_within += blocks[index] <= BLOCK_TOLERANCE ? 1u : 0u;
        blocks_within_twice += blocks[index] <= 2.0 * BLOCK_TOLERANCE ? 1u : 0u;
    }
    const double ratio = sum_half / sum_full;
    printf("reference: %u reflecting floor pixels away from edges: %.2f %% within %d levels of the full-resolution "
           "term (median %d, 99th percentile %d); %u 4 x 4 blocks: mean error %.2f, %.2f %% within %.0f and %.2f %% "
           "within %.0f; the term's sum %.3f of the reference's\n", count, 100.0 * within, PIXEL_TOLERANCE,
        errors[count / 2u], errors[(uint32_t)(0.99 * (double)(count - 1u))], block_count, mean_block,
        100.0 * (double)blocks_within / (double)block_count, BLOCK_TOLERANCE,
        100.0 * (double)blocks_within_twice / (double)block_count, 2.0 * BLOCK_TOLERANCE, ratio);
    assert(block_count > 1000u);
    assert(within >= 0.99);
    /* (The blocks off by more than BLOCK_TOLERANCE lie where the floor reflects the box's and the wall's edges, sharp
       in the reference.) */
    assert(mean_block <= 2.5);
    assert((double)blocks_within >= 0.98 * (double)block_count);
    assert((double)blocks_within_twice >= 0.995 * (double)block_count);
    assert(fabs(ratio - 1.0) <= 0.05);
    /* The gate: every pixel of a rough cell exactly as without SSR, in both frames. */
    uint32_t rough = 0u;
    uint32_t rough_changed = 0u;
    for (uint32_t index = 0u; index < REF * REF; ++index) {
        if (class_at(frames.ids, index) == CLASS_ROUGH) {
            rough += 1u;
            rough_changed += memcmp(&frames.half[index * 4u], &frames.off[index * 4u], 4u) != 0 ? 1u : 0u;
            assert(memcmp(&frames.full[index * 4u], &frames.off[index * 4u], 4u) == 0);
        }
    }
    /* The glossy cells of the checker up to their edge pixel: the floor pixels with a rough one beside them (4-way),
       within the checker's rows (the cells nearer than the line's strip). */
    float checker_x0 = 0.0f;
    float checker_y0 = 0.0f;
    float checker_x1 = 0.0f;
    float checker_y1 = 0.0f;
    const SmokeCamera camera = reference_camera(&params, REF, REF);
    assert(project(&camera, (float[3]){-3.0f, 0.0f, 0.0f}, REF, REF, &checker_x0, &checker_y0));
    assert(project(&camera, (float[3]){-0.5f, 0.0f, 2.0f}, REF, REF, &checker_x1, &checker_y1));
    uint32_t edge = 0u;
    uint32_t edge_within = 0u;
    double edge_full = 0.0;
    double edge_half = 0.0;
    for (uint32_t y = 1u; y + 1u < REF; ++y) {
        for (uint32_t x = 1u; x + 1u < REF; ++x) {
            const uint32_t index = y * REF + x;
            if ((float)y < checker_y0 || (float)y > checker_y1 || (float)x < checker_x0 - 40.0f ||
                (float)x > checker_x1 + 40.0f || class_at(frames.ids, index) != CLASS_FLOOR ||
                term_max(frames.full, frames.off, index) <= REFLECTS) {
                continue;
            }
            const bool by_rough = class_at(frames.ids, index - 1u) == CLASS_ROUGH ||
                class_at(frames.ids, index + 1u) == CLASS_ROUGH || class_at(frames.ids, index - REF) == CLASS_ROUGH ||
                class_at(frames.ids, index + REF) == CLASS_ROUGH;
            if (!by_rough) {
                continue;
            }
            edge += 1u;
            edge_within += term_error(frames.half, frames.full, frames.off, index) <= EDGE_TOLERANCE ? 1u : 0u;
            edge_full += term_max(frames.full, frames.off, index);
            edge_half += term_max(frames.half, frames.off, index);
        }
    }
    printf("gate: %u rough pixels, %u take a reflection; %u glossy edge pixels by them, %.2f %% within %d levels of the "
           "reference, their term %.3f of its\n", rough, rough_changed, edge, 100.0 * edge_within / fmax(edge, 1.0),
        EDGE_TOLERANCE, edge_half / fmax(edge_full, 1.0));
    assert(rough > 3000u && rough_changed == 0u);
    assert(edge > 200u && (double)edge_within >= 0.97 * (double)edge && edge_half >= 0.85 * edge_full);
    /* The line: its pixels where the reference reflects take at least half of it. */
    uint32_t line = 0u;
    uint32_t line_reflecting = 0u;
    for (uint32_t index = 0u; index < REF * REF; ++index) {
        if (class_at(frames.ids, index) != CLASS_LINE) {
            continue;
        }
        const int reference = term_max(frames.full, frames.off, index);
        if (reference <= 4) {
            continue;
        }
        line += 1u;
        line_reflecting += term_max(frames.half, frames.off, index) * 2 >= reference ? 1u : 0u;
    }
    printf("line: %u of its %u reflecting pixels take at least half of the reference's term\n", line_reflecting,
        line);
    assert(line > 60u && (double)line_reflecting >= 0.9 * (double)line);
    /* Silhouettes: the floor within 2 pixels of the glossy box, against the floor elsewhere. */
    double box_error = 0.0;
    uint32_t box_count = 0u;
    for (uint32_t y = 2u; y + 2u < REF; ++y) {
        for (uint32_t x = 2u; x + 2u < REF; ++x) {
            const uint32_t index = y * REF + x;
            if (class_at(frames.ids, index) != CLASS_FLOOR ||
                class_around(frames.ids, REF, REF, (int)x, (int)y, 2, CLASS_FLOOR) ||
                term_max(frames.full, frames.off, index) <= REFLECTS) {
                continue;
            }
            bool by_box = false;
            for (int dy = -2; dy <= 2 && !by_box; ++dy) {
                for (int dx = -2; dx <= 2; ++dx) {
                    by_box = by_box || class_at(frames.ids, (uint32_t)((int)index + dy * (int)REF + dx)) == CLASS_BOX;
                }
            }
            if (by_box) {
                box_error += term_error(frames.half, frames.full, frames.off, index);
                box_count += 1u;
            }
        }
    }
    double floor_error = 0.0;
    for (uint32_t index = 0u; index < count; ++index) {
        floor_error += errors[index];
    }
    floor_error /= (double)count;
    box_error /= fmax((double)box_count, 1.0);
    printf("silhouettes: the floor's %u reflecting pixels by the box err by %.2f levels on average (the floor away "
           "from edges: %.2f)\n", box_count, box_error, floor_error);
    assert(box_count > 50u && box_error <= 2.0 * floor_error + 4.0);
    free(errors);
    free(blocks);
    free_frames(&frames);
}

/* The contact: the wall glossy and red, the floor blue. Along each column the floor's first 3 pixels below the wall. */
static void check_contact(SmokeWindow *smoke) {
    Params params = params_default();
    params.variant = 1;
    ReferenceFrames frames = reference_frames(smoke, params);
    dump("contact-off", frames.off, REF, REF);
    dump("contact-full", frames.full, REF, REF);
    dump("contact-half", frames.half, REF, REF);
    /* Along each column, the floor's first 3 pixels below the wall (side 0: they reflect the wall's red, and mustn't
       take the wall's blue) and the wall's last 3 above the floor (side 1: they reflect the floor's blue, and mustn't
       take the floor's red). */
    uint32_t pixels[2] = {0u, 0u};
    uint32_t taken[2] = {0u, 0u};
    int largest[2] = {0, 0};
    double own_full[2] = {0.0, 0.0};
    double own_half[2] = {0.0, 0.0};
    for (uint32_t x = 0u; x < REF; ++x) {
        for (uint32_t y = 1u; y < REF; ++y) {
            if (class_at(frames.ids, (y - 1u) * REF + x) != CLASS_WALL ||
                class_at(frames.ids, y * REF + x) != CLASS_FLOOR) {
                continue;
            }
            for (uint32_t side = 0u; side < 2u; ++side) {
                for (uint32_t step = 0u; step < 3u; ++step) {
                    const int row = side == 0u ? (int)(y + step) : (int)y - 1 - (int)step;
                    if (row < 0 || row >= (int)REF) {
                        break;
                    }
                    const uint32_t index = (uint32_t)row * REF + x;
                    if (class_at(frames.ids, index) != (side == 0u ? CLASS_FLOOR : CLASS_WALL)) {
                        break;
                    }
                    int tf[3];
                    int th[3];
                    term(frames.full, frames.off, index, tf);
                    term(frames.half, frames.off, index, th);
                    /* (The other surface's colour: blue on the floor, red on the wall.) */
                    const int other = side == 0u ? 2 : 0;
                    const int own = side == 0u ? 0 : 2;
                    pixels[side] += 1u;
                    largest[side] = SDL_max(largest[side], th[other] - tf[other]);
                    taken[side] += th[other] > tf[other] + 3 ? 1u : 0u;
                    own_full[side] += tf[own];
                    own_half[side] += th[own];
                }
            }
            break;
        }
    }
    printf("contact: the %u floor pixels within 3 of the wall: %u take more than 3 levels of the wall's blue beyond the "
           "reference's (largest %d), their red %.3f of the reference's; the wall's %u within 3 of the floor: %u take "
           "more than 3 levels of the floor's red beyond the reference's (largest %d), their blue %.3f of the "
           "reference's\n", pixels[0], taken[0], largest[0], own_half[0] / fmax(own_full[0], 1.0), pixels[1],
        taken[1], largest[1], own_half[1] / fmax(own_full[1], 1.0));
    for (uint32_t side = 0u; side < 2u; ++side) {
        assert(pixels[side] > 400u);
        assert(taken[side] * 100u <= pixels[side]);
        assert(own_half[side] >= 0.7 * own_full[side]);
    }
    free_frames(&frames);
}

/* The storefront (the review's finding 1): rough paving at the foot of a glossy red storefront, a thin strip, then the
   glossy blue floor. A block straddling the foot holds glass pixels and rough paving and averages to the ground's class;
   its glass pixels (a wall's class) mustn't be traced for it: the floor a block away would take what the glass reflects
   (the blue floor). Along each column, the glossy floor's first 4 pixels past the strip. */
static void check_storefront(SmokeWindow *smoke) {
    Params params = params_default();
    params.variant = 3;
    ReferenceFrames frames = reference_frames(smoke, params);
    dump("storefront-ids", frames.ids, REF, REF);
    dump("storefront-full", frames.full, REF, REF);
    dump("storefront-half", frames.half, REF, REF);
    uint32_t pixels = 0u;
    uint32_t taken = 0u;
    int largest = 0;
    double red_full = 0.0;
    double red_half = 0.0;
    for (uint32_t x = 0u; x < REF; ++x) {
        uint32_t y = 1u;
        while (y < REF && !(class_at(frames.ids, (y - 1u) * REF + x) == CLASS_WALL &&
                            class_at(frames.ids, y * REF + x) != CLASS_WALL)) {
            y += 1u;
        }
        /* Past the strip (rough) to the glossy floor. */
        while (y < REF && class_at(frames.ids, y * REF + x) == CLASS_ROUGH) {
            y += 1u;
        }
        for (uint32_t step = 0u; step < 4u && y + step < REF; ++step) {
            const uint32_t index = (y + step) * REF + x;
            if (class_at(frames.ids, index) != CLASS_FLOOR) {
                break;
            }
            int tf[3];
            int th[3];
            term(frames.full, frames.off, index, tf);
            term(frames.half, frames.off, index, th);
            pixels += 1u;
            largest = SDL_max(largest, th[2] - tf[2]);
            taken += th[2] > tf[2] + 3 ? 1u : 0u;
            red_full += tf[0];
            red_half += th[0];
        }
    }
    printf("storefront: the glossy floor's first %u pixels past the rough strip: %u take more than 3 levels of the "
           "glass's blue beyond the reference's (largest %d), their red %.3f of the reference's\n", pixels, taken,
        largest, red_half / fmax(red_full, 1.0));
    assert(pixels > 1000u);
    assert(taken * 100u <= pixels);
    assert(red_half >= 0.7 * red_full);
    free_frames(&frames);
}

/* Orthographic (the review's finding 3): the reference scene with the banded wall under an orthographic camera, whose w
   is 1 everywhere. The depth weights take the distance from the near plane: by the glossy box, whose top is the ground's
   class as the floor is and reflects other bands of the wall than the floor behind it, the floor's error stays near the
   floor's elsewhere (with view depths, 1 everywhere, the two took each other's texels). */
static void check_orthographic(SmokeWindow *smoke) {
    Params params = params_default();
    params.orthographic = true;
    params.variant = 5;
    /* (The box in the frame's middle.) */
    params.pan = 4.0f;
    ReferenceFrames frames = reference_frames(smoke, params);
    dump("ortho-full", frames.full, REF, REF);
    dump("ortho-half", frames.half, REF, REF);
    double floor_error = 0.0;
    uint32_t floor_count = 0u;
    double box_error = 0.0;
    uint32_t box_count = 0u;
    for (uint32_t y = 2u; y + 2u < REF; ++y) {
        for (uint32_t x = 2u; x + 2u < REF; ++x) {
            const uint32_t index = y * REF + x;
            if (class_at(frames.ids, index) != CLASS_FLOOR || term_max(frames.full, frames.off, index) <= REFLECTS) {
                continue;
            }
            const int error = term_error(frames.half, frames.full, frames.off, index);
            if (class_around(frames.ids, REF, REF, (int)x, (int)y, 3, CLASS_FLOOR)) {
                floor_error += error;
                floor_count += 1u;
                continue;
            }
            bool by_box = false;
            for (int dy = -2; dy <= 2 && !by_box; ++dy) {
                for (int dx = -2; dx <= 2; ++dx) {
                    by_box = by_box || class_at(frames.ids, (uint32_t)((int)index + dy * (int)REF + dx)) == CLASS_BOX;
                }
            }
            if (by_box) {
                box_error += error;
                box_count += 1u;
            }
        }
    }
    floor_error /= fmax((double)floor_count, 1.0);
    box_error /= fmax((double)box_count, 1.0);
    printf("orthographic: the floor's %u reflecting pixels away from edges err by %.2f levels on average, its %u by the "
           "box by %.2f\n", floor_count, floor_error, box_count, box_error);
    assert(floor_count > 10000u && box_count > 50u);
    assert(floor_error <= 4.0);
    assert(box_error <= floor_error + 1.5);
    free_frames(&frames);
}

/* ---- The split line ---- */

static void check_split(SmokeWindow *smoke, float degrees, float offset) {
    Params params = params_default();
    params.colour_split = true;
    /* The one-view frames: the red scene and the blue one, each alone. */
    uint8_t *one[2][3];
    for (uint32_t view = 0u; view < 2u; ++view) {
        Params single = params_default();
        single.colour_split = true;
        single.split = false;
        for (uint32_t mode = 0u; mode < 3u; ++mode) {
            single.ssr = (SSRMode)mode;
            /* (present() draws both copies in one view; the visibility splits them only with views: draw one view
               with a clip that keeps the whole frame instead.) */
            single.split = true;
            single.split_degrees = degrees;
            single.split_offset = view == 0u ? 1.0e5f : -1.0e5f;
            one[view][mode] = frame_pixels(smoke, &single, NULL);
        }
    }
    params.split = true;
    params.split_degrees = degrees;
    params.split_offset = offset;
    uint8_t *split[3];
    for (uint32_t mode = 0u; mode < 3u; ++mode) {
        params.ssr = (SSRMode)mode;
        split[mode] = frame_pixels(smoke, &params, NULL);
    }
    char name[64];
    (void)snprintf(name, sizeof(name), "split-%02d-half", (int)degrees);
    dump(name, split[2], REF, REF);
    const float angle = degrees * 3.14159265f / 180.0f;
    const float nx = cosf(angle);
    const float ny = -sinf(angle);
    const float point_x = 0.5f * (float)REF + offset * nx;
    const float point_y = 0.5f * (float)REF + offset * ny;
    uint32_t crossed = 0u;
    uint32_t far = 0u;
    uint32_t far_off = 0u;
    uint32_t near = 0u;
    uint32_t near_off = 0u;
    uint32_t reflecting[2] = {0u, 0u};
    for (uint32_t y = 0u; y < REF; ++y) {
        for (uint32_t x = 0u; x < REF; ++x) {
            const uint32_t index = y * REF + x;
            const float distance = nx * ((float)x + 0.5f - point_x) + ny * ((float)y + 0.5f - point_y);
            const uint32_t view = distance < 0.0f ? 0u : 1u;
            int t[3];
            term(split[2], split[0], index, t);
            /* No blue in view 0's reflections, no red in view 1's. */
            if ((view == 0u && t[2] > 1) || (view == 1u && t[0] > 1)) {
                crossed += 1u;
            }
            reflecting[view] += t[view == 0u ? 0 : 2] > REFLECTS ? 1u : 0u;
            const float away = fabsf(distance);
            const int half_split_error = term_error(split[2], one[view][2], split[0], index);
            if (away > 24.0f && degrees == 0.0f) {
                /* (Against the one-view frame's own term: the clipped draw rounds its rasterization apart. Upright only:
                   a ray reflected up the frame runs along an upright line, and crosses a slanted one.) */
                int ts[3];
                int to[3];
                term(split[2], split[0], index, ts);
                term(one[view][2], one[view][0], index, to);
                const int difference =
                    SDL_max(abs(ts[0] - to[0]), SDL_max(abs(ts[1] - to[1]), abs(ts[2] - to[2])));
                far += 1u;
                far_off += difference > 2 ? 1u : 0u;
            } else if (away > 2.0f) {
                (void)half_split_error;
                /* (Near the line, or anywhere by a slanted one: against what the full-resolution split's line does.) */
                int ts[3];
                int to[3];
                int fs[3];
                int fo[3];
                term(split[2], split[0], index, ts);
                term(one[view][2], one[view][0], index, to);
                term(split[1], split[0], index, fs);
                term(one[view][1], one[view][0], index, fo);
                const int half_difference =
                    SDL_max(abs(ts[0] - to[0]), SDL_max(abs(ts[1] - to[1]), abs(ts[2] - to[2])));
                const int full_difference =
                    SDL_max(abs(fs[0] - fo[0]), SDL_max(abs(fs[1] - fo[1]), abs(fs[2] - fo[2])));
                near += 1u;
                near_off += half_difference > full_difference + 4 ? 1u : 0u;
            }
        }
    }
    printf("split at %.0f degrees%s: %u/%u reflecting pixels in view 0/1; %u take the other view's colour; beyond 24 "
           "pixels of an upright line %u of %u differ from the one-view frames by more than 2 levels; nearer, or by a "
           "slanted line (but the margin), %u of %u differ from them by more than the full-resolution split does plus "
           "4\n", degrees,
        offset != 0.0f ? " (through pixel centres)" : "", reflecting[0], reflecting[1], crossed, far_off, far,
        near_off, near);
    assert(reflecting[0] > 5000u && reflecting[1] > 5000u);
    assert(crossed == 0u);
    assert(degrees != 0.0f || far > 200000u);
    assert(far_off * 1000u <= far * 5u);
    assert(near_off * 100u <= near);
    for (uint32_t view = 0u; view < 2u; ++view) {
        for (uint32_t mode = 0u; mode < 3u; ++mode) {
            free(one[view][mode]);
        }
    }
    for (uint32_t mode = 0u; mode < 3u; ++mode) {
        free(split[mode]);
    }
}

/* ---- Surfaces ---- */

static void check_surfaces(BTBHGPUDevice *device) {
    SmokeWindow smoke = open_window(device, "BTBH SSR half smoke (street)", STREET_WIDTH, STREET_HEIGHT);
    Params params = params_default();
    params.street = true;
    params.render_width = STREET_WIDTH;
    params.render_height = STREET_HEIGHT;
    ReferenceFrames frames = reference_frames(&smoke, params);
    dump("street-ids", frames.ids, STREET_WIDTH, STREET_HEIGHT);
    dump("street-off", frames.off, STREET_WIDTH, STREET_HEIGHT);
    dump("street-full", frames.full, STREET_WIDTH, STREET_HEIGHT);
    dump("street-half", frames.half, STREET_WIDTH, STREET_HEIGHT);
    static const char *const names[] = {"", "wet paving", "water", "still ice", "glass"};
    const uint32_t pixel_count = STREET_WIDTH * STREET_HEIGHT;
    double *blocks = malloc(sizeof(double) * pixel_count / 16u);
    assert(blocks != NULL);
    for (int which = CLASS_FLOOR; which <= CLASS_WALL; ++which) {
        double sum_full = 0.0;
        double sum_half = 0.0;
        uint32_t strong = 0u;
        uint32_t holes = 0u;
        uint32_t reflecting = 0u;
        uint32_t zero_full = 0u;
        uint32_t zero_both = 0u;
        for (uint32_t y = 0u; y < STREET_HEIGHT; ++y) {
            for (uint32_t x = 0u; x < STREET_WIDTH; ++x) {
                const uint32_t index = y * STREET_WIDTH + x;
                if (!class_around(frames.ids, STREET_WIDTH, STREET_HEIGHT, (int)x, (int)y, 2, (PixelClass)which)) {
                    continue;
                }
                const int full = term_max(frames.full, frames.off, index);
                const int half = term_max(frames.half, frames.off, index);
                int tf[3];
                int th[3];
                term(frames.full, frames.off, index, tf);
                term(frames.half, frames.off, index, th);
                sum_full += tf[0] + tf[1] + tf[2];
                sum_half += th[0] + th[1] + th[2];
                reflecting += full > REFLECTS ? 1u : 0u;
                strong += full > 16 ? 1u : 0u;
                holes += full > 16 && half < 4 ? 1u : 0u;
                if (full == 0) {
                    zero_full += 1u;
                    zero_both += half <= 3 ? 1u : 0u;
                }
            }
        }
        double mean_block = 0.0;
        const uint32_t block_count =
            block_errors(&frames, STREET_WIDTH, STREET_HEIGHT, (PixelClass)which, 2, blocks, &mean_block);
        uint32_t blocks_off = 0u;
        for (uint32_t index = 0u; index < block_count; ++index) {
            blocks_off += blocks[index] > 8.0 ? 1u : 0u;
        }
        const double energy = sum_half / fmax(sum_full, 1.0);
        printf("surfaces, %s: %u reflecting pixels away from edges; energy %.3f of the reference's; %u 4 x 4 blocks "
               "with mean error %.2f, %.2f %% off by more than 8; holes %.2f %% of the %u strong; where the reference "
               "takes none (%u), %.2f %% take 3 levels or less\n", names[which], reflecting, energy, block_count, mean_block,
            100.0 * blocks_off / fmax(block_count, 1.0), 100.0 * holes / fmax(strong, 1.0), strong, zero_full,
            100.0 * zero_both / fmax(zero_full, 1.0));
        assert(reflecting > 500u && block_count > 20u);
        assert(energy > 0.85 && energy < 1.15);
        assert(mean_block <= 6.0);
        assert(holes * 100u <= strong * 5u);
        if (which == CLASS_LINE) {
            /* The ice's cracks and frost (rough) keep their full-resolution edges. */
            /* (Within 3 levels: a crack's edge that the reference's roughness fade rounds to 0 the half-size frame may
               round to a level or two.) */
            assert(zero_full > 200u && (double)zero_both >= 0.95 * (double)zero_full);
        }
    }
    /* The rough boxes take nothing. */
    uint32_t box = 0u;
    uint32_t box_changed = 0u;
    for (uint32_t index = 0u; index < pixel_count; ++index) {
        if (class_at(frames.ids, index) == CLASS_BOX) {
            box += 1u;
            box_changed += memcmp(&frames.half[index * 4u], &frames.off[index * 4u], 4u) != 0 ? 1u : 0u;
        }
    }
    printf("surfaces, rough boxes: %u of %u pixels take a reflection\n", box_changed, box);
    assert(box > 1000u && box_changed == 0u);
    free(blocks);
    free_frames(&frames);
    close_window(&smoke);
}

/* ---- The SSAO path ---- */

static void check_ssao(SmokeWindow *smoke) {
    Params params = params_default();
    params.ssao_enabled = 1u;
    params.ssr = SSR_OFF;
    uint8_t *off = frame_pixels(smoke, &params, NULL);
    params.max_roughness = 0.001f;
    params.ssr = SSR_HALF;
    uint8_t *nothing = frame_pixels(smoke, &params, NULL);
    const uint32_t nothing_differing = differing_pixels(off, nothing, REF * REF);
    params.max_roughness = 0.0f;
    params.ssr = SSR_FULL;
    uint8_t *full = frame_pixels(smoke, &params, NULL);
    params.ssr = SSR_HALF;
    uint8_t *half = frame_pixels(smoke, &params, NULL);
    Params id_params = params_default();
    id_params.variant = 2;
    uint8_t *ids = frame_pixels(smoke, &id_params, NULL);
    /* Where nothing reflects (the rough cells, the wall, the box's... and the background): the resolve's occlusion. */
    uint32_t still = 0u;
    uint32_t still_differing = 0u;
    for (uint32_t index = 0u; index < REF * REF; ++index) {
        const PixelClass which = class_at(ids, index);
        if (which == CLASS_ROUGH || which == CLASS_WALL || which == CLASS_NONE) {
            still += 1u;
            still_differing += memcmp(&full[index * 4u], &half[index * 4u], 4u) != 0 ? 1u : 0u;
        }
    }
    ReferenceFrames frames = {ids, off, full, half};
    double *blocks = malloc(sizeof(double) * REF * REF / 16u);
    assert(blocks != NULL);
    double mean_block = 0.0;
    const uint32_t block_count = block_errors(&frames, REF, REF, CLASS_FLOOR, 3, blocks, &mean_block);
    printf("SSAO: with the flag and nothing glossy enough %u pixels differ from the frame without SSR; with reflections "
           "%u of the %u pixels that can't reflect differ from the full-resolution frame; the floor's %u blocks err by "
           "%.2f levels on average\n", nothing_differing, still_differing, still, block_count, mean_block);
    assert(nothing_differing == 0u);
    assert(still > 50000u && still_differing == 0u);
    assert(block_count > 1000u && mean_block <= BLOCK_TOLERANCE);
    free(blocks);
    free(nothing);
    free_frames(&frames);
}

/* ---- Odd sizes ---- */

static void check_odd(BTBHGPUDevice *device) {
    const uint32_t width = 511u;
    const uint32_t height = 303u;
    SmokeWindow smoke = open_window(device, "BTBH SSR half smoke (odd)", width, height);
    Params params = params_default();
    params.render_width = width;
    params.render_height = height;
    ReferenceFrames frames = reference_frames(&smoke, params);
    SDL_GPUTexture *targets[4];
    uint32_t half_width = 0u;
    uint32_t half_height = 0u;
    btbh_gpu_window_scene_ssr_half_textures(smoke.window, targets, &half_width, &half_height, NULL);
    assert(half_width == 256u && half_height == 152u);
    uint32_t edge = 0u;
    uint32_t edge_within = 0u;
    double edge_full = 0.0;
    double edge_half = 0.0;
    for (uint32_t y = 0u; y < height; ++y) {
        for (uint32_t x = 0u; x < width; ++x) {
            /* (The last 24 columns and rows, where a half-size texel's centre and its block's would drift apart if an
               odd size were taken as even; the very last column fades out with the screen's edge, at either size.) */
            if (x + 24u < width && y + 24u < height) {
                continue;
            }
            const uint32_t index = y * width + x;
            if (class_at(frames.ids, index) != CLASS_FLOOR || term_max(frames.full, frames.off, index) <= REFLECTS) {
                continue;
            }
            edge += 1u;
            edge_within += term_error(frames.half, frames.full, frames.off, index) <= PIXEL_TOLERANCE ? 1u : 0u;
            edge_full += term_max(frames.full, frames.off, index);
            edge_half += term_max(frames.half, frames.off, index);
        }
    }
    printf("odd size %ux%u (half-size targets %ux%u): the last 24 columns' and rows' %u reflecting floor pixels, %.2f %% "
           "within %d levels of the reference, their term %.3f of its\n", width, height, half_width, half_height,
        edge, 100.0 * edge_within / fmax(edge, 1.0), PIXEL_TOLERANCE, edge_half / fmax(edge_full, 1.0));
    assert(edge > 100u && (double)edge_within >= 0.9 * (double)edge);
    assert(edge_half >= 0.8 * edge_full && edge_half <= 1.2 * edge_full);
    free_frames(&frames);
    close_window(&smoke);
}

/* ---- Renders into targets ---- */

static void check_targets(SmokeWindow *smoke) {
    BTBHGPUTextureReport texture_report;
    BTBHGPUTexture *target = btbh_gpu_window_render_target_create(smoke->window, REF, REF,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(target != NULL);
    Params params = params_default();
    params.ssr = SSR_OFF;
    uint8_t *window_off = frame_pixels(smoke, &params, NULL);
    uint8_t *target_off = target_pixels(smoke, &params, target, NULL);
    params.ssr = SSR_HALF;
    uint8_t *window_half = frame_pixels(smoke, &params, NULL);
    uint8_t *target_half = target_pixels(smoke, &params, target, NULL);
    const uint32_t off_differing = differing_pixels(window_off, target_off, REF * REF);
    const uint32_t half_differing = differing_pixels(window_half, target_half, REF * REF);
    const uint32_t reflecting = differing_pixels(target_off, target_half, REF * REF);
    printf("targets: a render into a target with the flag reflects in %u pixels; %u differ from the window's frame "
           "(without SSR: %u)\n", reflecting, half_differing, off_differing);
    assert(reflecting > 20000u);
    if (off_differing == 0u) {
        assert(half_differing == 0u);
    }
    /* A target view's rect (the scene shades it alone, so the reflections find no hit outside it, at either size):
       outside it nothing changes; inside, the reflections are the full-resolution rect's within PIXEL_TOLERANCE. */
    const BTBHGPUSceneTargetView view = {0u, 96u, 200u, 288u, 232u, {0u, 0u, 0u}};
    params.ssr = SSR_OFF;
    uint8_t *rect_off = target_pixels(smoke, &params, target, &view);
    params.ssr = SSR_FULL;
    uint8_t *rect_full = target_pixels(smoke, &params, target, &view);
    params.ssr = SSR_HALF;
    uint8_t *rect_half = target_pixels(smoke, &params, target, &view);
    dump("rect-off", rect_off, REF, REF);
    dump("rect-full", rect_full, REF, REF);
    dump("rect-half", rect_half, REF, REF);
    params.ssr = SSR_FULL;
    uint8_t *target_full = target_pixels(smoke, &params, target, NULL);
    params.ssr = SSR_HALF;
    uint32_t outside_changed = 0u;
    uint32_t inside = 0u;
    uint32_t inside_within = 0u;
    uint32_t whole = 0u;
    uint32_t whole_within = 0u;
    for (uint32_t y = 0u; y < REF; ++y) {
        for (uint32_t x = 0u; x < REF; ++x) {
            const uint32_t index = y * REF + x;
            const bool in_rect = x >= view.scissor_x && x < view.scissor_x + view.scissor_width &&
                y >= view.scissor_y && y < view.scissor_y + view.scissor_height;
            if (!in_rect) {
                outside_changed += memcmp(&rect_half[index * 4u], &rect_off[index * 4u], 4u) != 0 ? 1u : 0u;
            } else {
                if (term_max(rect_full, rect_off, index) > REFLECTS) {
                    inside += 1u;
                    inside_within += term_error(rect_half, rect_full, rect_off, index) <= PIXEL_TOLERANCE ? 1u : 0u;
                }
                /* (The same pixels of the whole target's renders: its edges, the box, the checker and the line.) */
                if (term_max(target_full, target_off, index) > REFLECTS) {
                    whole += 1u;
                    whole_within += term_error(target_half, target_full, target_off, index) <= PIXEL_TOLERANCE ? 1u : 0u;
                }
            }
        }
    }
    const double rect_share = (double)inside_within / fmax(inside, 1.0);
    const double whole_share = (double)whole_within / fmax(whole, 1.0);
    printf("targets: in a target view's rect, %.2f %% of its %u reflecting pixels within %d levels of the "
           "full-resolution rect's (the same pixels of the whole target's renders: %.2f %%); %u pixels outside it "
           "changed\n", 100.0 * rect_share, inside, PIXEL_TOLERANCE, 100.0 * whole_share, outside_changed);
    /* (Where the rays leave the rect, whose outside the scene doesn't shade, the reference's reflection ends raggedly,
       pixel by pixel as the march's dither falls, and the half-size one smoothly: about 2 % of the rect's pixels.) */
    assert(inside > 5000u && rect_share >= whole_share - 0.03);
    assert(outside_changed == 0u);
    free(window_off);
    free(target_off);
    free(window_half);
    free(target_half);
    free(rect_off);
    free(target_full);
    free(rect_full);
    free(rect_half);
    btbh_gpu_texture_destroy(target);
}

/* ---- FSR 3 ---- */

static float luminance(const uint8_t *p) {
    return 0.2126f * (float)p[0] + 0.7152f * (float)p[1] + 0.0722f * (float)p[2];
}

/* Whether every texel of the half-size targets (the trace's, the two history targets and the classes) is finite. */
static bool half_targets_finite(SmokeWindow *smoke) {
    SDL_GPUTexture *targets[4];
    uint32_t width = 0u;
    uint32_t height = 0u;
    btbh_gpu_window_scene_ssr_half_textures(smoke->window, targets, &width, &height, NULL);
    assert(targets[0] != NULL && targets[1] != NULL && targets[2] != NULL && targets[3] != NULL);
    bool finite = true;
    for (uint32_t which = 0u; which < 4u; ++which) {
        const uint32_t channels = 4u;
        uint8_t *bytes = read_gpu_texture(smoke->window, targets[which], width, height, channels * 2u);
        for (size_t index = 0u; index < (size_t)width * height * channels; ++index) {
            uint16_t half = 0u;
            memcpy(&half, bytes + index * 2u, 2u);
            finite = finite && (half & 0x7c00u) != 0x7c00u;
        }
        free(bytes);
    }
    return finite;
}

static void check_fsr3(BTBHGPUDevice *device) {
    SmokeWindow smoke = open_window(device, "BTBH SSR half smoke (FSR 3)", FSR_WIDTH, FSR_HEIGHT);
    Params params = params_default();
    params.street = true;
    params.upscale_mode = BTBH_GPU_SCENE_UPSCALE_FSR3;
    params.ssao_enabled = 2u;
    params.render_width = FSR_RENDER_WIDTH;
    params.render_height = FSR_RENDER_HEIGHT;
    const uint32_t pixels = FSR_WIDTH * FSR_HEIGHT;
    BTBHGPUSceneReport report;
    params.ssr = SSR_OFF;
    uint8_t *frame = frame_pixels(&smoke, &params, &report);
    free(frame);
    if (report.upscale_mode != BTBH_GPU_SCENE_UPSCALE_FSR3) {
        printf("fsr3: unavailable on this device (FSR 1 ran): skipped\n");
        close_window(&smoke);
        return;
    }
    /* The reflecting pixels: where the full-resolution reflections' settled frame differs from no SSR's by more than
       4 levels. Each mode runs 40 frames of a still camera; its last 10 pairs are measured. */
    uint8_t *last[3] = {NULL, NULL, NULL};
    double mean[3] = {0.0, 0.0, 0.0};
    double p99[3] = {0.0, 0.0, 0.0};
    double over8[3] = {0.0, 0.0, 0.0};
    bool *reflecting = calloc(pixels, sizeof(bool));
    float *changes = malloc(sizeof(float) * pixels);
    assert(reflecting != NULL && changes != NULL);
    for (uint32_t pass = 0u; pass < 2u; ++pass) {
        for (uint32_t mode = 0u; mode < 3u; ++mode) {
            if (pass == 0u && mode == 2u) {
                continue;
            }
            params.ssr = (SSRMode)mode;
            uint8_t *previous = NULL;
            uint32_t pairs = 0u;
            for (uint32_t step = 0u; step < 40u; ++step) {
                uint8_t *current = frame_pixels(&smoke, &params, NULL);
                if (pass == 1u && previous != NULL && step >= 30u) {
                    uint32_t count = 0u;
                    uint32_t over = 0u;
                    double sum = 0.0;
                    for (uint32_t index = 0u; index < pixels; ++index) {
                        if (!reflecting[index]) {
                            continue;
                        }
                        const float change = fabsf(luminance(&current[index * 4u]) - luminance(&previous[index * 4u]));
                        changes[count++] = change;
                        sum += change;
                        over += change > 8.0f ? 1u : 0u;
                    }
                    /* (The 99th percentile by counting: changes of whole levels and their mixes.) */
                    uint32_t histogram[256];
                    memset(histogram, 0, sizeof(histogram));
                    for (uint32_t index = 0u; index < count; ++index) {
                        histogram[SDL_min((uint32_t)changes[index], 255u)] += 1u;
                    }
                    uint32_t seen = 0u;
                    uint32_t percentile = 0u;
                    while (percentile < 255u && seen + histogram[percentile] < (uint32_t)(0.99 * count)) {
                        seen += histogram[percentile++];
                    }
                    mean[mode] += sum / (double)count / 10.0;
                    p99[mode] += (double)percentile / 10.0;
                    over8[mode] += 100.0 * (double)over / (double)count / 10.0;
                    pairs += 1u;
                }
                free(previous);
                previous = current;
            }
            if (pass == 0u) {
                free(last[mode]);
                last[mode] = previous;
            } else {
                assert(pairs == 10u);
                if (mode == 2u) {
                    dump("fsr3-still-half", previous, FSR_WIDTH, FSR_HEIGHT);
                }
                free(previous);
            }
        }
        if (pass == 0u) {
            uint32_t count = 0u;
            for (uint32_t index = 0u; index < pixels; ++index) {
                reflecting[index] = term_max(last[1], last[0], index) > 4;
                count += reflecting[index] ? 1u : 0u;
            }
            printf("fsr3: %.1f %% of the frame reflects\n", 100.0 * count / pixels);
            assert(count > pixels / 50u);
        }
    }
    static const char *const names[3] = {"no SSR", "full", "half"};
    for (uint32_t mode = 0u; mode < 3u; ++mode) {
        printf("fsr3 still (4K High: 2560 x 1440 to 3840 x 2160), %s: frame-to-frame |dL| on the reflecting pixels: "
               "mean %.2f, 99th percentile %.1f, %.2f %% over 8 levels\n", names[mode], mean[mode], p99[mode],
            over8[mode]);
    }
    assert(mean[2] <= 2.0 * mean[1] + 0.1);
    assert(half_targets_finite(&smoke));
    /* Nothing reactive: the reactive mask after a frame with the flag is the full-resolution frame's (the transparent
       pass's alone; none here). */
    SDL_GPUTexture *field = NULL;
    SDL_GPUTexture *reactive_texture = NULL;
    uint32_t field_width = 0u;
    uint32_t field_height = 0u;
    params.ssr = SSR_FULL;
    frame = frame_pixels(&smoke, &params, NULL);
    free(frame);
    btbh_gpu_window_scene_distortion_textures(smoke.window, &field, &field_width, &field_height, &reactive_texture);
    assert(reactive_texture != NULL);
    uint8_t *reactive_full = read_gpu_texture(smoke.window, reactive_texture, FSR_RENDER_WIDTH, FSR_RENDER_HEIGHT, 1u);
    params.ssr = SSR_HALF;
    frame = frame_pixels(&smoke, &params, NULL);
    free(frame);
    uint8_t *reactive_half = read_gpu_texture(smoke.window, reactive_texture, FSR_RENDER_WIDTH, FSR_RENDER_HEIGHT, 1u);
    const bool reactive_same = memcmp(reactive_full, reactive_half, (size_t)FSR_RENDER_WIDTH * FSR_RENDER_HEIGHT) == 0;
    free(reactive_full);
    free(reactive_half);
    /* A pan of 30 frames. */
    bool pan_finite = true;
    for (uint32_t step = 0u; step < 30u; ++step) {
        params.pan = 0.06f * (float)step;
        frame = frame_pixels(&smoke, &params, NULL);
        if (step == 15u) {
            dump("fsr3-pan-half", frame, FSR_WIDTH, FSR_HEIGHT);
        }
        free(frame);
        if (step % 10u == 9u) {
            pan_finite = pan_finite && half_targets_finite(&smoke);
        }
    }
    printf("fsr3: the half-size targets hold no NaN or infinity on the still and through a 30-frame pan: %s; the "
           "reactive mask with the flag is the full-resolution frame's: %s\n", pan_finite ? "yes" : "no",
        reactive_same ? "yes" : "no");
    assert(pan_finite && reactive_same);
    for (uint32_t mode = 0u; mode < 3u; ++mode) {
        free(last[mode]);
    }
    free(reflecting);
    free(changes);
    close_window(&smoke);
}

/* ---- Prewarm ---- */

/* The lazy creation log's entries of the half-size reflections ("ssr_": their shaders, pipelines and the targets
   btbh_gpu_scene_ensure_ssr_half makes); how many a prewarm would have made. print: each one's name. */
static uint32_t ssr_entries(BTBHGPUWindow *window, uint32_t *covered, bool print) {
    BTBHGPULazyCreationEntry entries[64];
    uint32_t found = 0u;
    *covered = 0u;
    for (;;) {
        uint32_t count = 0u;
        assert(btbh_gpu_window_lazy_creation_report(window, entries, 64u, &count) == BTBH_GPU_OK);
        for (uint32_t index = 0u; index < count; ++index) {
            if (strstr(entries[index].name, "ssr_") != NULL) {
                found += 1u;
                if (print) {
                    printf("  made: %s%s\n", entries[index].name,
                        entries[index].prewarm_covers != 0u ? "" : " (no prewarm makes it)");
                }
                *covered += entries[index].prewarm_covers != 0u ? 1u : 0u;
            }
        }
        if (count < 64u) {
            break;
        }
    }
    return found;
}

static void check_prewarm(BTBHGPUDevice *device) {
    const BTBHGPUSceneLighting lighting = lighting_plain();
    for (uint32_t which = 0u; which < 4u; ++which) {
        /* 0: prewarm with the flag, one view; 1: without it; 2: _prewarm_views with it, a split frame; 3: one-view
           prewarm with it, a split frame (its clipped pipelines are left to make). */
        SmokeWindow smoke = open_window(device, "BTBH SSR half smoke (prewarm)", REF, REF);
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 1u);
        Params params = params_default();
        params.split = which >= 2u;
        SceneBuild scene;
        memset(&scene, 0, sizeof(scene));
        reference_batches(&smoke, &params, &scene, (float[3]){1.0f, 1.0f, 1.0f}, -1);
        const BTBHGPUScenePost post = post_of(which == 1u ? SSR_FULL : SSR_HALF);
        const ShaderSet *set = &shaders;
        BTBHGPUSceneReport report;
        BTBHGPUResult prewarmed;
        if (which == 2u) {
            const SmokeCamera camera = reference_camera(&params, REF, REF);
            BTBHGPUSceneView views[2];
            memset(views, 0, sizeof(views));
            for (uint32_t index = 0u; index < 2u; ++index) {
                memcpy(views[index].view_projection, camera.view_projection, sizeof(views[index].view_projection));
                memcpy(views[index].right, camera.right, sizeof(views[index].right));
                memcpy(views[index].up, camera.up, sizeof(views[index].up));
                memcpy(views[index].position, camera.position, sizeof(views[index].position));
                const float sign = index == 0u ? -1.0f : 1.0f;
                views[index].clip[0] = sign;
                views[index].clip[2] = -sign * 0.5f * (float)REF;
            }
            prewarmed = btbh_gpu_window_scene_prewarm_views(smoke.window, set->paths[0], set->paths[1], set->paths[2],
                set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7], set->paths[8],
                set->paths[9], set->paths[10], SMOKE_SHADER_FORMAT, REF, REF, views, 2u, &lighting, &post,
                scene.batches, scene.count, &report);
        } else {
            prewarmed = btbh_gpu_window_scene_prewarm(smoke.window, set->paths[0], set->paths[1], set->paths[2],
                set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7], set->paths[8],
                set->paths[9], set->paths[10], SMOKE_SHADER_FORMAT, REF, REF, &lighting, &post, scene.batches,
                scene.count, &report);
        }
        if (prewarmed != BTBH_GPU_OK) {
            fprintf(stderr, "prewarm: %s\n", report.message);
        }
        assert(prewarmed == BTBH_GPU_OK);
        uint32_t covered = 0u;
        (void)ssr_entries(smoke.window, &covered, false);
        params.ssr = SSR_HALF;
        uint8_t *frame = frame_pixels(&smoke, &params, NULL);
        free(frame);
        const uint32_t made = ssr_entries(smoke.window, &covered, which == 1u || which == 3u);
        static const char *const names[4] = {
            "with the flag", "without the flag", "for two views with the flag", "for one view with the flag"
        };
        printf("prewarm %s: the first %s frame made %u things of the half-size reflections (%u a prewarm makes)\n",
            names[which], which >= 2u ? "split" : "one-view", made, covered);
        if (which == 0u || which == 2u) {
            assert(made == 0u);
        } else if (which == 1u) {
            /* Three shaders, three pipelines, the point sampler and four targets (since 0.22.0: the trace's, two for the
               history, the classes). */
            assert(made >= 11u && covered == made);
        } else {
            /* The three clipped pipelines and their shaders. */
            assert(made >= 6u && covered == made);
        }
        btbh_gpu_window_set_lazy_creation_log_enabled(smoke.window, 0u);
        close_window(&smoke);
    }
}

/* ---- Missing shaders ---- */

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

static void check_missing_shaders(BTBHGPUDevice *device) {
    static const char *const missing_names[3] = {
        "production_ssr_trace.frag", "production_ssr_temporal.frag", "production_ssr_upsample.frag"
    };
    for (uint32_t which = 0u; which < 3u; ++which) {
        ShaderCopy copy;
        memset(&copy, 0, sizeof(copy));
        (void)snprintf(copy.from, sizeof(copy.from), "%s", BTBH_GPU_SMOKE_SHADER_DIR);
        (void)snprintf(copy.to, sizeof(copy.to), "%s/../ssr_half_missing_%u", BTBH_GPU_SMOKE_SHADER_DIR, which);
        (void)SDL_CreateDirectory(copy.to);
        assert(SDL_EnumerateDirectory(copy.from, copy_shader_file, &copy));
        assert(copy.copied > 20u);
        char missing[1200];
        (void)snprintf(missing, sizeof(missing), "%s/%s%s", copy.to, missing_names[which], SMOKE_SHADER_EXTENSION);
        assert(SDL_RemovePath(missing));
        ShaderSet partial;
        shader_set_in(&partial, copy.to);
        SmokeWindow smoke = open_window(device, "BTBH SSR half smoke (missing shader)", REF, REF);
        Params params = params_default();
        params.shaders = &partial;
        /* Without SSR, or without the flag, a frame needs none of the files. */
        params.ssr = SSR_HALF_FLAG_ONLY;
        free(frame_pixels(&smoke, &params, NULL));
        params.ssr = SSR_FULL;
        free(frame_pixels(&smoke, &params, NULL));
        for (uint32_t split = 0u; split < 2u; ++split) {
            params.ssr = SSR_HALF;
            params.split = split == 1u;
            BTBHGPUSceneReport report;
            const BTBHGPUResult result = present(&smoke, &params, &report);
            /* (The path ends the message: whole, or as much as the report's 255 characters hold.) */
            const bool named = smoke_message_names(report.message, sizeof(report.message), missing);
            if (result != BTBH_GPU_INVALID_ARGUMENT || !named) {
                fprintf(stderr, "missing shader: %d '%s'\n", (int)result, report.message);
            }
            assert(result == BTBH_GPU_INVALID_ARGUMENT);
            assert(named);
            assert(!smoke.window->pending_scene_ready && smoke.window->pending_command == NULL);
        }
        /* The prewarm too. */
        SceneBuild scene;
        memset(&scene, 0, sizeof(scene));
        reference_batches(&smoke, &params, &scene, (float[3]){1.0f, 1.0f, 1.0f}, -1);
        const BTBHGPUSceneLighting lighting = lighting_plain();
        const BTBHGPUScenePost post = post_of(SSR_HALF);
        BTBHGPUSceneReport report;
        const BTBHGPUResult prewarmed = btbh_gpu_window_scene_prewarm(smoke.window, partial.paths[0], partial.paths[1],
            partial.paths[2], partial.paths[3], partial.paths[4], partial.paths[5], partial.paths[6], partial.paths[7],
            partial.paths[8], partial.paths[9], partial.paths[10], SMOKE_SHADER_FORMAT, REF, REF, &lighting, &post,
            scene.batches, scene.count, &report);
        assert(prewarmed == BTBH_GPU_INVALID_ARGUMENT &&
            smoke_message_names(report.message, sizeof(report.message), missing));
        close_window(&smoke);
        printf("a shader directory without %s: a frame with the flag and SSR refused (one view and two), and its "
               "prewarm, naming it; frames without SSR or without the flag drawn\n", missing_names[which]);
    }
}

/* ---- RFC 0021 phase 2 (since 0.22.0): the temporal filter ---- */

/* The street in the rain at its own size, the reflections at half size, at `time`. */
static Params street_params(float time) {
    Params params = params_default();
    params.street = true;
    params.render_width = STREET_WIDTH;
    params.render_height = STREET_HEIGHT;
    params.ssr = SSR_HALF;
    params.rain = 1.0f;
    params.time = time;
    return params;
}

static void free_frame(SmokeWindow *smoke, const Params *params) {
    if (params->render_width == smoke->width && params->render_height == smoke->height) {
        free(frame_pixels(smoke, params, NULL));
        return;
    }
    /* (At another render size, without an upscaler, the finished scene keeps the render size: copied out into a target
       of that size.) */
    BTBHGPUSceneReport report;
    assert(present(smoke, params, &report) == BTBH_GPU_OK);
    BTBHGPUTextureReport texture_report;
    BTBHGPUTexture *target = btbh_gpu_window_render_target_create(smoke->window, params->render_width,
        params->render_height, BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(target != NULL);
    BTBHGPUTextureReport copied;
    const BTBHGPUResult copy_result = btbh_gpu_window_copy_pending_scene_texture(smoke->window, target, &copied);
    if (copy_result != BTBH_GPU_OK) {
        fprintf(stderr, "copy: %s\n", copied.message);
    }
    assert(copy_result == BTBH_GPU_OK);
    btbh_gpu_texture_destroy(target);
}

/* The frame at time 0 after frames at 0.1 and 0.2 and then `between` (its time 0.3). */
static uint8_t *after_history(SmokeWindow *smoke, const Params *base, const Params *between) {
    Params params = *base;
    params.time = 0.1f;
    free_frame(smoke, &params);
    params.time = 0.2f;
    free_frame(smoke, &params);
    Params middle = *between;
    middle.time = 0.3f;
    free_frame(smoke, &middle);
    params.time = 0.0f;
    return frame_pixels(smoke, &params, NULL);
}

static uint32_t differing_in(const uint8_t *a, const uint8_t *b, uint32_t width, uint32_t x0, uint32_t x1,
    uint32_t height) {
    uint32_t differing = 0u;
    for (uint32_t y = 0u; y < height; ++y) {
        for (uint32_t x = x0; x < x1; ++x) {
            const uint32_t index = (y * width + x) * 4u;
            differing += memcmp(a + index, b + index, 4u) != 0 ? 1u : 0u;
        }
    }
    return differing;
}

static void check_history(BTBHGPUDevice *device) {
    SmokeWindow smoke = open_window(device, "BTBH SSR half smoke (history)", STREET_WIDTH, STREET_HEIGHT);
    const uint32_t pixels = STREET_WIDTH * STREET_HEIGHT;
    const Params base = street_params(0.0f);
    uint8_t *first = frame_pixels(&smoke, &base, NULL);
    dump("history-first", first, STREET_WIDTH, STREET_HEIGHT);
    /* The history in play: the same frame after two others differs. */
    uint8_t *kept = after_history(&smoke, &base, &base);
    const uint32_t kept_differs = differing_pixels(kept, first, pixels);
    printf("history: a frame at time 0 after frames at 0.1, 0.2 and 0.3 differs from the first frame at time 0 in %u "
        "pixels\n", kept_differs);
    assert(kept_differs >= 100u);
    free(kept);
    /* Each reset. */
    static const char *const ways[6] = {
        "temporal_reset", "a frame without the flag", "a frame without SSR", "a frame at another render size",
        "a frame of two views", "nothing but the frames (control)"
    };
    for (uint32_t way = 0u; way < 5u; ++way) {
        Params between = base;
        Params last = base;
        if (way == 1u) {
            between.ssr = SSR_FULL;
        } else if (way == 2u) {
            between.ssr = SSR_HALF_FLAG_ONLY;
        } else if (way == 3u) {
            between.render_width = STREET_WIDTH / 2u;
            between.render_height = STREET_HEIGHT / 2u;
        } else if (way == 4u) {
            between.split = true;
            between.split_degrees = 0.0f;
        }
        uint8_t *frame = NULL;
        if (way == 0u) {
            Params params = base;
            params.time = 0.1f;
            free_frame(&smoke, &params);
            params.time = 0.2f;
            free_frame(&smoke, &params);
            last.reset = true;
            frame = frame_pixels(&smoke, &last, NULL);
        } else {
            frame = after_history(&smoke, &base, &between);
        }
        const uint32_t differs = differing_pixels(frame, first, pixels);
        printf("history: after %s the frame at time 0 differs from the first in %u pixels\n", ways[way], differs);
        assert(differs == 0u);
        free(frame);
    }
    /* Renders into targets: they neither touch the window's history nor keep one. */
    BTBHGPUTextureReport texture_report;
    BTBHGPUTexture *target = btbh_gpu_window_render_target_create(smoke.window, STREET_WIDTH, STREET_HEIGHT,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(target != NULL);
    uint8_t *sequences[2] = {NULL, NULL};
    for (uint32_t with_target = 0u; with_target < 2u; ++with_target) {
        Params params = base;
        params.reset = true;
        free_frame(&smoke, &params);
        params.reset = false;
        params.time = 0.1f;
        free_frame(&smoke, &params);
        if (with_target != 0u) {
            Params into = base;
            into.time = 0.7f;
            BTBHGPUSceneReport report;
            assert(render_into(&smoke, &into, target, NULL, &report) == BTBH_GPU_OK);
        }
        params.time = 0.2f;
        free_frame(&smoke, &params);
        params.time = 0.3f;
        sequences[with_target] = frame_pixels(&smoke, &params, NULL);
    }
    const uint32_t target_differs = differing_pixels(sequences[0], sequences[1], pixels);
    uint8_t *renders[2] = {NULL, NULL};
    for (uint32_t step = 0u; step < 4u; ++step) {
        Params into = base;
        into.time = step == 0u || step == 3u ? 0.0f : 0.1f * (float)step;
        BTBHGPUSceneReport report;
        assert(render_into(&smoke, &into, target, NULL, &report) == BTBH_GPU_OK);
        if (step == 0u || step == 3u) {
            renders[step == 0u ? 0u : 1u] = read_texture_rgba8(smoke.window, target);
        }
    }
    const uint32_t render_differs = differing_pixels(renders[0], renders[1], pixels);
    printf("history: a render into a target between the frames changes %u of their pixels; a render into a target at "
        "time 0 after renders at 0.1 and 0.2 differs from the first in %u\n", target_differs, render_differs);
    assert(target_differs == 0u && render_differs == 0u);
    free(sequences[0]);
    free(sequences[1]);
    free(renders[0]);
    free(renders[1]);
    btbh_gpu_texture_destroy(target);
    /* Two views (an upright line along pixel edges at the frame's middle): view count, a view's reset, a moved line. */
    Params split = base;
    split.split = true;
    split.split_degrees = 0.0f;
    split.split_offset = 0.0f;
    split.reset = true;
    uint8_t *split_first = frame_pixels(&smoke, &split, NULL);
    split.reset = false;
    uint8_t *after_one = after_history(&smoke, &split, &base);
    const uint32_t count_differs = differing_pixels(after_one, split_first, pixels);
    uint8_t *view_reset = NULL;
    {
        Params params = split;
        params.time = 0.1f;
        free_frame(&smoke, &params);
        params.time = 0.2f;
        free_frame(&smoke, &params);
        params.time = 0.0f;
        params.view_reset_mask = 1u;
        view_reset = frame_pixels(&smoke, &params, NULL);
    }
    const uint32_t half = STREET_WIDTH / 2u;
    const uint32_t reset_half_differs = differing_in(view_reset, split_first, STREET_WIDTH, 0u, half, STREET_HEIGHT);
    const uint32_t kept_half_differs = differing_in(view_reset, split_first, STREET_WIDTH, half, STREET_WIDTH,
        STREET_HEIGHT);
    Params moved = split;
    moved.split_offset = 40.0f;
    moved.reset = true;
    uint8_t *moved_first = frame_pixels(&smoke, &moved, NULL);
    moved.reset = false;
    uint8_t *moved_after = after_history(&smoke, &moved, &split);
    const uint32_t moved_differs = differing_pixels(moved_after, moved_first, pixels);
    printf("history, two views: after one view the frame differs from the first two-view frame in %u pixels; with view "
        "0's reset its half differs in %u, view 1's (its history kept) in %u; after the line moved, %u\n",
        count_differs, reset_half_differs, kept_half_differs, moved_differs);
    assert(count_differs == 0u && reset_half_differs == 0u && kept_half_differs >= 50u && moved_differs == 0u);
    free(split_first);
    free(after_one);
    free(view_reset);
    free(moved_first);
    free(moved_after);
    free(first);
    close_window(&smoke);
}

/* The colour split with the camera moving: no history tap across the line. */
static void check_split_history(SmokeWindow *smoke, float degrees, float offset) {
    Params params = params_default();
    params.colour_split = true;
    params.split = true;
    params.split_degrees = degrees;
    params.split_offset = offset;
    params.ssr = SSR_HALF;
    params.reset = true;
    uint8_t *half = NULL;
    for (uint32_t step = 0u; step < 10u; ++step) {
        params.pan = 0.05f * (float)step;
        free(half);
        half = frame_pixels(smoke, &params, NULL);
        params.reset = false;
    }
    params.ssr = SSR_OFF;
    uint8_t *off = frame_pixels(smoke, &params, NULL);
    const float angle = degrees * 3.14159265f / 180.0f;
    const float nx = cosf(angle);
    const float ny = -sinf(angle);
    const float point_x = 0.5f * (float)REF + offset * nx;
    const float point_y = 0.5f * (float)REF + offset * ny;
    uint32_t crossed = 0u;
    uint32_t reflecting = 0u;
    for (uint32_t y = 0u; y < REF; ++y) {
        for (uint32_t x = 0u; x < REF; ++x) {
            const uint32_t index = y * REF + x;
            const float distance = nx * ((float)x + 0.5f - point_x) + ny * ((float)y + 0.5f - point_y);
            const uint32_t view = distance < 0.0f ? 0u : 1u;
            int t[3];
            term(half, off, index, t);
            if ((view == 0u && t[2] > 1) || (view == 1u && t[0] > 1)) {
                crossed += 1u;
            }
            reflecting += t[view == 0u ? 0 : 2] > REFLECTS ? 1u : 0u;
        }
    }
    printf("split with history at %.0f degrees, the camera moving for 10 frames: %u reflecting pixels; %u take the "
        "other view's colour\n", degrees, reflecting, crossed);
    assert(reflecting > 1000u && crossed == 0u);
    free(half);
    free(off);
}

/* A bright box stands, then moves: its old reflection goes within a few frames. */
static void check_trails(SmokeWindow *smoke) {
    Params params = params_default();
    params.ssr = SSR_HALF;
    params.box_bright = true;
    /* The frame without history at the box's new place first. */
    params.box_shift = 1.5f;
    params.reset = true;
    uint8_t *fresh = frame_pixels(smoke, &params, NULL);
    params.box_shift = 0.0f;
    for (uint32_t step = 0u; step < 20u; ++step) {
        free_frame(smoke, &params);
        params.reset = false;
    }
    params.box_shift = 1.5f;
    uint32_t off[6];
    int largest[6];
    for (uint32_t step = 0u; step < 6u; ++step) {
        uint8_t *moved = frame_pixels(smoke, &params, NULL);
        off[step] = 0u;
        largest[step] = 0;
        for (uint32_t index = 0u; index < REF * REF; ++index) {
            int worst = 0;
            for (int channel = 0; channel < 3; ++channel) {
                const int difference = abs((int)moved[index * 4u + (uint32_t)channel] - (int)fresh[index * 4u +
                    (uint32_t)channel]);
                worst = difference > worst ? difference : worst;
            }
            off[step] += worst > 4 ? 1u : 0u;
            largest[step] = worst > largest[step] ? worst : largest[step];
        }
        if (step == 0u) {
            dump("trails-moved-1", moved, REF, REF);
        }
        free(moved);
    }
    dump("trails-fresh", fresh, REF, REF);
    printf("trails: 1 to 6 frames after the bright box moved, the pixels more than 4 levels off a frame without history "
        "(of %u): %u, %u, %u, %u, %u, %u (largest %d, %d, %d, %d, %d, %d)\n", REF * REF, off[0], off[1], off[2], off[3],
        off[4], off[5], largest[0], largest[1], largest[2], largest[3], largest[4], largest[5]);
    /* (Within 4 frames in 99.8 % of the pixels and 6 frames in 99.95 %, fewer each frame.) */
    assert((double)off[3] <= 0.002 * (double)(REF * REF) && (double)off[5] <= 0.0005 * (double)(REF * REF) &&
        off[5] <= off[3] && off[3] <= off[0]);
    free(fresh);
}

static void upload_texture(BTBHGPUWindow *window, SDL_GPUTexture *texture, uint32_t width, uint32_t height,
    const void *data, uint32_t texel) {
    SDL_GPUDevice *device = window->device->gpu;
    const uint32_t size = width * height * texel;
    SDL_GPUTransferBufferCreateInfo info;
    SDL_zero(info);
    info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    info.size = size;
    SDL_GPUTransferBuffer *transfer = SDL_CreateGPUTransferBuffer(device, &info);
    assert(transfer != NULL);
    void *mapped = SDL_MapGPUTransferBuffer(device, transfer, false);
    assert(mapped != NULL);
    memcpy(mapped, data, size);
    SDL_UnmapGPUTransferBuffer(device, transfer);
    SDL_GPUCommandBuffer *command = SDL_AcquireGPUCommandBuffer(device);
    assert(command != NULL);
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(command);
    SDL_GPUTextureTransferInfo source;
    SDL_zero(source);
    source.transfer_buffer = transfer;
    SDL_GPUTextureRegion region;
    SDL_zero(region);
    region.texture = texture;
    region.w = width;
    region.h = height;
    region.d = 1u;
    SDL_UploadToGPUTexture(copy, &source, &region, false);
    SDL_EndGPUCopyPass(copy);
    SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence(command);
    assert(fence != NULL);
    assert(SDL_WaitForGPUFences(device, true, &fence, 1u));
    SDL_ReleaseGPUFence(device, fence);
    SDL_ReleaseGPUTransferBuffer(device, transfer);
}

/* History texels holding a NaN or an infinity are taken for nothing: the frame after them equals the frame after the same
   history with those texels marked untraced, to the byte, and the history it writes holds no NaN or infinity. */
static void check_nan_history(BTBHGPUDevice *device) {
    SmokeWindow smoke = open_window(device, "BTBH SSR half smoke (NaN)", STREET_WIDTH, STREET_HEIGHT);
    uint8_t *frames[2] = {NULL, NULL};
    uint32_t non_finite = 0u;
    uint32_t traced = 0u;
    uint32_t replaced = 0u;
    for (uint32_t pass = 0u; pass < 2u; ++pass) {
        /* The same history each pass (a reset, then a frame at 0.1). */
        Params params = street_params(0.0f);
        params.reset = true;
        free_frame(&smoke, &params);
        params.reset = false;
        params.time = 0.1f;
        free_frame(&smoke, &params);
        SDL_GPUTexture *targets[4];
        uint32_t width = 0u;
        uint32_t height = 0u;
        uint32_t history = 0u;
        btbh_gpu_window_scene_ssr_half_textures(smoke.window, targets, &width, &height, &history);
        assert(history == 1u || history == 2u);
        /* The history as the last frame left it, its traced texels by thirds with (half floats) the colour NaN, the
           depth NaN, or the colour infinite (pass 0), or marked untraced, the depth 1 (pass 1); the rest as it was. */
        uint16_t *texels = (uint16_t *)read_gpu_texture(smoke.window, targets[history], width, height, 8u);
        replaced = 0u;
        for (uint32_t y = 0u; y < height; ++y) {
            for (uint32_t x = 0u; x < width; ++x) {
                uint16_t *texel = &texels[((size_t)y * width + x) * 4u];
                const uint32_t kind = (x + y) % 4u;
                if ((texel[3] & 0x8000u) == 0u || kind == 3u) {
                    continue;
                }
                replaced += 1u;
                if (pass == 1u) {
                    texel[3] = 0x3c00u;
                } else if (kind == 1u) {
                    texel[3] = 0x7e00u;
                } else {
                    const uint16_t colour = kind == 0u ? 0x7e00u : 0x7c00u;
                    texel[0] = colour;
                    texel[1] = colour;
                    texel[2] = colour;
                }
            }
        }
        upload_texture(smoke.window, targets[history], width, height, texels, 8u);
        free(texels);
        params.time = 0.2f;
        frames[pass] = frame_pixels(&smoke, &params, NULL);
        if (pass == 0u) {
            /* (The target the frame wrote, the other one: the one it read keeps what was put there.) */
            uint32_t written = 0u;
            btbh_gpu_window_scene_ssr_half_textures(smoke.window, targets, &width, &height, &written);
            assert(written != history && (written == 1u || written == 2u));
            uint8_t *bytes = read_gpu_texture(smoke.window, targets[written], width, height, 8u);
            for (size_t index = 0u; index < (size_t)width * height; ++index) {
                uint16_t texel[4];
                memcpy(texel, bytes + index * 8u, sizeof(texel));
                for (uint32_t channel = 0u; channel < 4u; ++channel) {
                    non_finite += (texel[channel] & 0x7c00u) == 0x7c00u ? 1u : 0u;
                }
                traced += (texel[3] & 0x8000u) != 0u ? 1u : 0u;
            }
            free(bytes);
        }
    }
    const uint32_t differs = differing_pixels(frames[0], frames[1], STREET_WIDTH * STREET_HEIGHT);
    printf("NaN: %u history texels with a NaN or infinite colour or depth: the next frame differs from the one after "
        "them marked untraced in %u pixels; the history it wrote (%u traced texels) holds %u NaN or infinite values\n",
        replaced, differs, traced, non_finite);
    assert(replaced > 1000u && differs == 0u && traced > 1000u && non_finite == 0u);
    free(frames[0]);
    free(frames[1]);
    close_window(&smoke);
}

/* Presents at the params' render size (no upscaler), copies the finished scene out into a target of that size and reads
   it. */
static uint8_t *pixels_at(SmokeWindow *smoke, const Params *params) {
    BTBHGPUSceneReport report;
    assert(present(smoke, params, &report) == BTBH_GPU_OK);
    BTBHGPUTextureReport texture_report;
    BTBHGPUTexture *target = btbh_gpu_window_render_target_create(smoke->window, params->render_width,
        params->render_height, BTBH_GPU_TEXTURE_FILTER_LINEAR, &texture_report);
    assert(target != NULL);
    BTBHGPUTextureReport copied;
    assert(btbh_gpu_window_copy_pending_scene_texture(smoke->window, target, &copied) == BTBH_GPU_OK);
    uint8_t *pixels = read_texture_rgba8(smoke->window, target);
    btbh_gpu_texture_destroy(target);
    return pixels;
}

/* The frames at 0.1 (a reset), 0.2 and 0.3 with `params`: a history at its render size and camera. */
static void make_history(SmokeWindow *smoke, Params params) {
    params.reset = true;
    params.time = 0.1f;
    free_frame(smoke, &params);
    params.reset = false;
    params.time = 0.2f;
    free_frame(smoke, &params);
    params.time = 0.3f;
    free_frame(smoke, &params);
}

/* A half float's bits: finite, and above 0.01 (bits 0x2120 on, the sign clear). */
static bool half_bits_finite(uint16_t bits) {
    return (bits & 0x7c00u) != 0x7c00u;
}

static bool half_texel_finite(const uint16_t *texel) {
    return half_bits_finite(texel[0]) && half_bits_finite(texel[1]) && half_bits_finite(texel[2]);
}

static float half_value(uint16_t bits) {
    const int exponent = (bits >> 10) & 31;
    const int mantissa = bits & 1023;
    const float value = exponent == 0 ? ldexpf((float)mantissa, -24)
        : exponent == 31 ? (mantissa != 0 ? NAN : INFINITY)
        : ldexpf((float)(1024 + mantissa), exponent - 25);
    return (bits & 0x8000u) != 0u ? -value : value;
}

/* The independent review's fixes. */
static void check_review(BTBHGPUDevice *device) {
    SmokeWindow smoke = open_window(device, "BTBH SSR half smoke (review)", STREET_WIDTH, STREET_HEIGHT);
    const uint32_t pixels = STREET_WIDTH * STREET_HEIGHT;
    /* A frame dropped before it was submitted leaves no history: no canvas finalizes the first present's frame, so the
       second is refused and drops it. */
    Params params = street_params(0.0f);
    params.reset = true;
    uint8_t *first = frame_pixels(&smoke, &params, NULL);
    make_history(&smoke, params);
    params.reset = false;
    params.time = 0.4f;
    BTBHGPUSceneReport report;
    assert(present(&smoke, &params, &report) == BTBH_GPU_OK);
    assert(present(&smoke, &params, &report) == BTBH_GPU_INVALID_ARGUMENT);
    params.time = 0.0f;
    uint8_t *after_drop = frame_pixels(&smoke, &params, NULL);
    const uint32_t dropped_differs = differing_pixels(after_drop, first, pixels);
    free(first);
    free(after_drop);
    /* A new render size with the same half size, 640 x 360 (after a history at the same size, the control). */
    Params small = street_params(0.0f);
    small.render_width = 1279u;
    small.render_height = 719u;
    Params large = street_params(0.0f);
    large.render_width = 1280u;
    large.render_height = 720u;
    large.reset = true;
    uint8_t *large_first = pixels_at(&smoke, &large);
    large.reset = false;
    uint32_t size_differs[2];
    for (uint32_t way = 0u; way < 2u; ++way) {
        make_history(&smoke, way == 0u ? large : small);
        uint8_t *frame = pixels_at(&smoke, &large);
        size_differs[way] = differing_pixels(frame, large_first, large.render_width * large.render_height);
        free(frame);
    }
    free(large_first);
    /* An orthographic view whose depth range changes takes its history still (after one of the same range, the
       control). */
    Params ortho = street_params(0.0f);
    ortho.orthographic = true;
    ortho.far_plane = 100.0f;
    ortho.reset = true;
    uint8_t *ortho_first = frame_pixels(&smoke, &ortho, NULL);
    ortho.reset = false;
    uint32_t range_differs[2];
    for (uint32_t way = 0u; way < 2u; ++way) {
        Params before = ortho;
        before.far_plane = way == 0u ? 100.0f : 0.0f;
        make_history(&smoke, before);
        uint8_t *frame = frame_pixels(&smoke, &ortho, NULL);
        range_differs[way] = differing_pixels(frame, ortho_first, pixels);
        free(frame);
    }
    free(ortho_first);
    /* Infinite colours in the scene: the trace's hits of them aren't finite (NaN where its arithmetic takes an infinity
       times 0). A tap that isn't finite is skipped, and the texel filtered by the others. */
    Params bright = street_params(0.0f);
    bright.cubes = true;
    bright.cubes_infinite = true;
    bright.reset = true;
    free_frame(&smoke, &bright);
    SDL_GPUTexture *targets[4];
    uint32_t width = 0u;
    uint32_t height = 0u;
    uint32_t history = 0u;
    btbh_gpu_window_scene_ssr_half_textures(smoke.window, targets, &width, &height, &history);
    assert(history == 1u || history == 2u);
    const uint16_t *trace = (const uint16_t *)read_gpu_texture(smoke.window, targets[0], width, height, 8u);
    const uint16_t *filtered = (const uint16_t *)read_gpu_texture(smoke.window, targets[history], width, height, 8u);
    uint32_t infinite = 0u;
    uint32_t beside = 0u;
    uint32_t changed = 0u;
    uint32_t zeroed = 0u;
    uint32_t non_finite = 0u;
    float brightest = 0.0f;
    for (uint32_t y = 0u; y < height; ++y) {
        for (uint32_t x = 0u; x < width; ++x) {
            const size_t index = (size_t)y * width + x;
            const uint16_t *own = &trace[index * 4u];
            const uint16_t *out = &filtered[index * 4u];
            for (uint32_t channel = 0u; channel < 4u; ++channel) {
                non_finite += half_bits_finite(out[channel]) ? 0u : 1u;
            }
            if ((own[3] & 0x8000u) == 0u) {
                continue;
            }
            if (!half_texel_finite(own)) {
                infinite += 1u;
                continue;
            }
            for (uint32_t channel = 0u; channel < 3u; ++channel) {
                brightest = fmaxf(brightest, half_value(own[channel]));
            }
            if (!((own[0] >= 0x2120u && own[0] < 0x7c00u) || (own[1] >= 0x2120u && own[1] < 0x7c00u) ||
                    (own[2] >= 0x2120u && own[2] < 0x7c00u))) {
                continue;
            }
            /* A finite texel (above 0.01) beside a tap that isn't, with a finite tap of another colour at its depth
               (within 1 %): the filter takes that one in, drops the other. */
            bool next_to_one = false;
            bool next_to_another = false;
            const float depth = -half_value(own[3]);
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const int at_x = (int)x + dx;
                    const int at_y = (int)y + dy;
                    if (at_x < 0 || at_y < 0 || at_x >= (int)width || at_y >= (int)height) {
                        continue;
                    }
                    const uint16_t *tap = &trace[((size_t)at_y * width + (size_t)at_x) * 4u];
                    if ((tap[3] & 0x8000u) == 0u) {
                        continue;
                    }
                    if (!half_texel_finite(tap)) {
                        next_to_one = true;
                    } else if (fabsf(-half_value(tap[3]) - depth) <= 0.01f * depth &&
                        memcmp(tap, own, 3u * sizeof(*tap)) != 0) {
                        next_to_another = true;
                    }
                }
            }
            if (next_to_one && next_to_another) {
                beside += 1u;
                changed += memcmp(out, own, 3u * sizeof(*out)) != 0 ? 1u : 0u;
                zeroed += (out[0] & 0x7fffu) == 0u && (out[1] & 0x7fffu) == 0u && (out[2] & 0x7fffu) == 0u ? 1u : 0u;
            }
        }
    }
    free((void *)trace);
    free((void *)filtered);
    printf("review: after a frame dropped before it was submitted, the next differs from a reset one in %u pixels; after "
        "a history at 1279 x 719, a frame at 1280 x 720 differs from a reset one in %u (at 1280 x 720: %u); an "
        "orthographic frame after a history of another depth range differs from a reset one in %u (of the same: %u)\n",
        dropped_differs, size_differs[1], size_differs[0], range_differs[1], range_differs[0]);
    printf("review: infinite colours in the scene: %u traced texels hold a colour that isn't finite; of %u finite ones "
        "beside one (and beside a finite one of another colour) the filter changes %u and zeroes %u; its history holds "
        "%u NaN or infinite values; the brightest finite traced colour is %g\n",
        infinite, beside, changed, zeroed, non_finite, (double)brightest);
    assert(dropped_differs == 0u);
    assert(size_differs[1] == 0u && size_differs[0] >= 100u);
    assert(range_differs[0] >= 100u && range_differs[1] >= range_differs[0] / 2u);
    assert(zeroed == 0u && non_finite == 0u);
#if defined(__APPLE__)
    /* On Metal the infinite colours may give no traced texel that isn't finite (the Mac's run of the 0.22.0 candidate:
       none), and the skip then has nothing to act on. Its test of the bits (ssr_finite) is the history's too, which
       check_nan_history holds there. */
    if (infinite == 0u) {
        printf("review: no traced texel isn't finite on this platform: the filter's skip of the current frame's taps "
            "is not checked here\n");
    } else {
        assert(beside >= 20u && changed * 2u >= beside);
    }
#else
    assert(infinite > 0u && beside >= 20u && changed * 2u >= beside);
#endif
    close_window(&smoke);
}

/* The SSAO resolve's output, made only where a frame writes it. */
static void check_ssao_resolved(BTBHGPUDevice *device) {
    const BTBHGPUSceneLighting lighting = lighting_plain();
    bool made[5];
    for (uint32_t which = 0u; which < 3u; ++which) {
        SmokeWindow smoke = open_window(device, "BTBH SSR half smoke (resolve target)", REF, REF);
        Params params = params_default();
        params.ssr = which == 2u ? SSR_FULL : SSR_HALF;
        if (which == 1u) {
            /* A prewarm with the flag and SSR first. */
            SceneBuild scene;
            memset(&scene, 0, sizeof(scene));
            reference_batches(&smoke, &params, &scene, (float[3]){1.0f, 1.0f, 1.0f}, -1);
            const BTBHGPUScenePost post = post_of(SSR_HALF);
            const ShaderSet *set = &shaders;
            BTBHGPUSceneReport report;
            assert(btbh_gpu_window_scene_prewarm(smoke.window, set->paths[0], set->paths[1], set->paths[2],
                set->paths[3], set->paths[4], set->paths[5], set->paths[6], set->paths[7], set->paths[8],
                set->paths[9], set->paths[10], SMOKE_SHADER_FORMAT, REF, REF, &lighting, &post, scene.batches,
                scene.count, &report) == BTBH_GPU_OK);
            made[3] = btbh_gpu_window_scene_ssao_resolved_texture(smoke.window) != NULL;
        }
        free_frame(&smoke, &params);
        made[which] = btbh_gpu_window_scene_ssao_resolved_texture(smoke.window) != NULL;
        if (which == 0u) {
            /* The SSAO with the flag: the resolve lays the occlusion. */
            params.ssao_enabled = 1u;
            free_frame(&smoke, &params);
            made[4] = btbh_gpu_window_scene_ssao_resolved_texture(smoke.window) != NULL;
        }
        close_window(&smoke);
    }
    printf("the SSAO resolve's output: made by a frame with the flag and SSR: %s; by a prewarm with them: %s, and its "
        "first frame: %s; by a frame with the SSAO too: %s; by a frame without the flag: %s\n", made[0] ? "yes" : "no",
        made[3] ? "yes" : "no", made[1] ? "yes" : "no", made[4] ? "yes" : "no", made[2] ? "yes" : "no");
    assert(!made[0] && !made[3] && !made[1] && made[4] && made[2]);
}

/* The sparkle under FSR 3: the reflection term's temporal second difference against full resolution's. */
#define SPARKLE_RENDER_WIDTH 640u
#define SPARKLE_RENDER_HEIGHT 360u
#define SPARKLE_FRAMES 24u
#define SPARKLE_WARM 8u

static void check_sparkle(BTBHGPUDevice *device) {
    const uint32_t pixels = STREET_WIDTH * STREET_HEIGHT;
    float *terms[2];
    terms[0] = malloc(sizeof(float) * pixels * SPARKLE_FRAMES);
    terms[1] = malloc(sizeof(float) * pixels * SPARKLE_FRAMES);
    float *base = malloc(sizeof(float) * pixels * SPARKLE_FRAMES);
    assert(terms[0] != NULL && terms[1] != NULL && base != NULL);
    for (uint32_t mode = 0u; mode < 3u; ++mode) {
        SmokeWindow smoke = open_window(device, "BTBH SSR half smoke (sparkle)", STREET_WIDTH, STREET_HEIGHT);
        Params params = street_params(0.0f);
        params.ssr = (SSRMode)mode;
        params.cubes = true;
        params.upscale_mode = BTBH_GPU_SCENE_UPSCALE_FSR3;
        params.render_width = SPARKLE_RENDER_WIDTH;
        params.render_height = SPARKLE_RENDER_HEIGHT;
        for (uint32_t step = 0u; step < SPARKLE_WARM + SPARKLE_FRAMES; ++step) {
            params.time = (float)step / 60.0f;
            BTBHGPUSceneReport report;
            uint8_t *frame = frame_pixels(&smoke, &params, &report);
            if (report.upscale_mode != BTBH_GPU_SCENE_UPSCALE_FSR3) {
                printf("sparkle: FSR 3 unavailable on this device (FSR 1 ran): skipped\n");
                free(frame);
                close_window(&smoke);
                free(terms[0]);
                free(terms[1]);
                free(base);
                return;
            }
            if (step >= SPARKLE_WARM) {
                const uint32_t at = step - SPARKLE_WARM;
                if (mode == 1u && at == SPARKLE_FRAMES - 1u) {
                    dump("sparkle-full", frame, STREET_WIDTH, STREET_HEIGHT);
                } else if (mode == 2u && at == SPARKLE_FRAMES - 1u) {
                    dump("sparkle-half", frame, STREET_WIDTH, STREET_HEIGHT);
                }
                for (uint32_t index = 0u; index < pixels; ++index) {
                    const float level = luminance(&frame[index * 4u]);
                    if (mode == 0u) {
                        base[(size_t)at * pixels + index] = level;
                    } else {
                        terms[mode - 1u][(size_t)at * pixels + index] = level - base[(size_t)at * pixels + index];
                    }
                }
            }
            free(frame);
        }
        close_window(&smoke);
    }
    /* The reflecting pixels: the time mean of |term| above 3 levels, full's or half's. */
    bool *reflecting = calloc(pixels, sizeof(bool));
    assert(reflecting != NULL);
    uint32_t reflecting_count = 0u;
    for (uint32_t index = 0u; index < pixels; ++index) {
        double sums[2] = {0.0, 0.0};
        for (uint32_t at = 0u; at < SPARKLE_FRAMES; ++at) {
            sums[0] += fabs((double)terms[0][(size_t)at * pixels + index]);
            sums[1] += fabs((double)terms[1][(size_t)at * pixels + index]);
        }
        reflecting[index] = sums[0] > 3.0 * SPARKLE_FRAMES || sums[1] > 3.0 * SPARKLE_FRAMES;
        reflecting_count += reflecting[index] ? 1u : 0u;
    }
    const uint32_t blocks_x = STREET_WIDTH / 8u;
    const uint32_t blocks_y = STREET_HEIGHT / 8u;
    double share[2][2];
    for (uint32_t which = 0u; which < 2u; ++which) {
        const float *term_frames = terms[which];
        uint64_t samples = 0u;
        uint64_t sparkles = 0u;
        for (uint32_t at = 1u; at + 1u < SPARKLE_FRAMES; ++at) {
            for (uint32_t index = 0u; index < pixels; ++index) {
                if (!reflecting[index]) {
                    continue;
                }
                const float d2 = term_frames[(size_t)at * pixels + index] - 0.5f *
                    (term_frames[(size_t)(at - 1u) * pixels + index] + term_frames[(size_t)(at + 1u) * pixels + index]);
                samples += 1u;
                sparkles += fabsf(d2) > 8.0f ? 1u : 0u;
            }
        }
        uint64_t block_samples = 0u;
        uint64_t block_sparkles = 0u;
        for (uint32_t by = 0u; by < blocks_y; ++by) {
            for (uint32_t bx = 0u; bx < blocks_x; ++bx) {
                uint32_t inside = 0u;
                for (uint32_t y = 0u; y < 8u; ++y) {
                    for (uint32_t x = 0u; x < 8u; ++x) {
                        inside += reflecting[(by * 8u + y) * STREET_WIDTH + bx * 8u + x] ? 1u : 0u;
                    }
                }
                if (inside <= 32u) {
                    continue;
                }
                double means[SPARKLE_FRAMES];
                for (uint32_t at = 0u; at < SPARKLE_FRAMES; ++at) {
                    double sum = 0.0;
                    for (uint32_t y = 0u; y < 8u; ++y) {
                        for (uint32_t x = 0u; x < 8u; ++x) {
                            sum += term_frames[(size_t)at * pixels + (by * 8u + y) * STREET_WIDTH + bx * 8u + x];
                        }
                    }
                    means[at] = sum / 64.0;
                }
                for (uint32_t at = 1u; at + 1u < SPARKLE_FRAMES; ++at) {
                    const double d2 = means[at] - 0.5 * (means[at - 1u] + means[at + 1u]);
                    block_samples += 1u;
                    block_sparkles += fabs(d2) > 2.0 ? 1u : 0u;
                }
            }
        }
        share[which][0] = samples > 0u ? 100.0 * (double)sparkles / (double)samples : 0.0;
        share[which][1] = block_samples > 0u ? 100.0 * (double)block_sparkles / (double)block_samples : 0.0;
    }
    printf("sparkle (FSR 3, 640 x 360 to 960 x 540, cubes circling over the rainy street, %u frames, %u reflecting "
        "pixels): the term's second difference over 8 levels in %.2f %% of full's samples and %.2f %% of half's; 8 x 8 "
        "blocks over 2 levels in %.2f %% and %.2f %%\n", SPARKLE_FRAMES, reflecting_count, share[0][0], share[1][0],
        share[0][1], share[1][1]);
    assert(reflecting_count > 2000u);
    assert(share[1][0] <= 1.1 * share[0][0] + 0.5 && share[1][1] <= 1.1 * share[0][1] + 0.5);
    free(reflecting);
    free(terms[0]);
    free(terms[1]);
    free(base);
}

int main(void) {
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    /* (BTBH_SSR_HALF_SMOKE_SHADERS=<dir>: another shader directory for every check but the missing shaders', which
       copies the build's.) */
    const char *shader_directory = SDL_getenv("BTBH_SSR_HALF_SMOKE_SHADERS");
    shader_set_in(&shaders, shader_directory != NULL && shader_directory[0] != '\0' ? shader_directory : BTBH_GPU_SMOKE_SHADER_DIR);
    for (int index = 0; index < 11; ++index) {
        FILE *file = fopen(shaders.paths[index], "rb");
        if (file == NULL) {
            fprintf(stderr, "skipped: no shader %s\n", shaders.paths[index]);
            return SMOKE_SKIP;
        }
        fclose(file);
    }
    (void)SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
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
    /* (BTBH_SSR_HALF_SMOKE_ONLY=<names>: only the temporal filter's checks named, of split_history, trails, history,
       nan, review, resolved and sparkle: to see one fail on a changed shader.) */
    const char *only = SDL_getenv("BTBH_SSR_HALF_SMOKE_ONLY");
    const bool all = only == NULL || only[0] == '\0';
#define SMOKE_WANTS(name) (all || strstr(only, name) != NULL)
    if (all) {
        check_identity(device);
    }
    SmokeWindow reference = open_window(device, "BTBH SSR half smoke (reference)", REF, REF);
    if (all) {
        check_reference(&reference);
        check_contact(&reference);
        check_storefront(&reference);
        check_orthographic(&reference);
        check_split(&reference, 0.0f, 0.5f);
        check_split(&reference, 30.0f, 0.0f);
        check_ssao(&reference);
        check_targets(&reference);
    }
    if (SMOKE_WANTS("split_history")) {
        check_split_history(&reference, 0.0f, 0.5f);
        check_split_history(&reference, 30.0f, 0.0f);
    }
    if (SMOKE_WANTS("trails")) {
        check_trails(&reference);
    }
    close_window(&reference);
    if (all) {
        check_surfaces(device);
        check_odd(device);
        check_prewarm(device);
        check_missing_shaders(device);
        check_fsr3(device);
    }
    if (SMOKE_WANTS("history")) {
        check_history(device);
    }
    if (SMOKE_WANTS("nan")) {
        check_nan_history(device);
    }
    if (SMOKE_WANTS("review")) {
        check_review(device);
    }
    if (SMOKE_WANTS("resolved")) {
        check_ssao_resolved(device);
    }
    if (SMOKE_WANTS("sparkle")) {
        check_sparkle(device);
    }
#undef SMOKE_WANTS
    btbh_gpu_device_shutdown(device);
    btbh_gpu_device_destroy(device);
    printf("SSR half smoke passed\n");
    return 0;
}
