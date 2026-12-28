/* A measurement, not a test (RFC 0019 phase 1): what lit volumes cost a frame at a quality, one view and split.
 *
 * The scene: a city of 48 x 48 lit boxes (heights 0.5 to 6, 768 triangles each) in 96 instanced batches on a ground,
 * under a sun with its map (2048^2) and 40 street lamps and 32 point lights, ACES, nothing else in the chain, at
 * BTBH_VOLUMES_BENCH_SIZE (default 3840x2160) rendered at BTBH_VOLUMES_BENCH_RENDER (default: the size; smaller is
 * upscaled with FSR 1). The camera looks down at 50 degrees on the city's middle from 34 units up; split, two cameras 16
 * units apart, each clipped to its half (btbh_gpu_window_scene_present_views).
 * The volumes (BTBH_VOLUMES_BENCH_QUALITY: analytic, low, medium or high; default low): a lit global fog and height fog,
 * a fog of war over most of the city (a 64 x 64 texture read along the view, unlit, with noise), a textureless lit
 * mist slab, and 24 local volumes with noise (ellipsoids, boxes, Gaussians, four of them emissive), near and far 2 and
 * 90 units, slice curve 0.5, a history blend of 0.1.
 *
 * Configurations, each timed in every round, in another order each round: one-off (one view, no volumes), one-on,
 * split-off, split-on. Each frame is copied out of the window into a render target. A sample is BTBH_VOLUMES_BENCH_BATCH
 * (default 8) frames submitted back to back and a wait for the GPU: the GPU's time a frame is the sample's wall time over
 * the batch. BTBH_VOLUMES_BENCH_ROUNDS (default 24) rounds after 4 dropped ones.
 *
 * BTBH_VOLUMES_BENCH_SET (0.19.1) picks what the "on" configurations set: full (the default, above); empty (the quality,
 * near and far alone: no fog, no field, no volume, as Be The Bullet Hell v2 keeps the volumes on through a stage without
 * fog); typical (height fog and six of the local volumes, two of them emissive; no global fog, no field).
 *
 * BTBH_VOLUMES_BENCH_FIRST=<trials> (0.19.1) measures a new grid's first frames instead of the rounds: each trial gives
 * the grid a new size (grid_width the quality's, then 8 froxels more and back), prewarms one view, waits for the GPU
 * and presents 8 frames back to back, each ending with a canvas present (a hidden window's presents don't wait for a
 * swapchain image, so the frames in flight aren't bounded as a visible window's 2 or 3 are). It
 * prints each frame's volume CPU encode (the report's cpu_encode_milliseconds) and the process's local video memory
 * after it against after the prewarm (DXGI's QueryVideoMemoryInfo on Windows; SDL takes video memory in pages of 16 or
 * 64 MiB, so it moves in those steps). Run it in a fresh process for the memory: the first trial's figures are clean.
 * BTBH_VOLUMES_BENCH_FIRST_WAIT=<n> waits for the GPU after every n frames there, as a visible window's 2 or 3 frames
 * in flight would (0 or unset: never).
 *
 * BTBH_VOLUMES_BENCH_PUFFS=<n> and BTBH_VOLUMES_BENCH_SHOTS=<m> (0.19.1) add n lit particle puffs (lit smoke, alpha)
 * among m fast unlit shots (added), transparent cubes over the city in turn; BTBH_VOLUMES_BENCH_PUFF_BITS=1 gives the
 * puffs BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES. The bench then also prints each configuration's renderer CPU from the
 * scene report: the sum Be The Bullet Hell v2 reads (prepare, upload, shadow, geometry, post encode), each of them,
 * the target ensure and the volumes' encode (medians over the timed frames).
 * BTBH_VOLUMES_BENCH_HAZE=<start>,<ramp> sets global_start and global_ramp; BTBH_VOLUMES_BENCH_BY_HEIGHT=1 the fog of
 * war's BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT; BTBH_VOLUMES_BENCH_LIGHT_SCALE=<n> both fields' light_scale_256
 * (0.19.1).
 *
 * BTBH_VOLUMES_BENCH_CAP=<maximum_opacity> (0.20.0) sets maximum_opacity, which caps every medium;
 * BTBH_VOLUMES_BENCH_GLOBAL_CAP=<maximum_opacity> sets it with BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL (the
 * global medium's own cap), and <maximum_opacity>,pair makes the "off" configurations draw the same volumes without the
 * flag, so that the paired difference is the flag's cost. BTBH_VOLUMES_BENCH_SHADERS=<directory> reads the shaders from
 * there (another build's, to time its shaders against these).
 *
 * BTBH_VOLUMES_BENCH_LAYERS=<n>[,pair] (0.21.x, CHIMERA's ground layers) adds n see-through layers lying on the ground
 * under the city (flat boxes 2 cm over it, 18 units square on a 4 x 4 grid 16 units apart, so neighbours overlap; from
 * the 17th on a second ring 5 units off the first), in turn sand (the fast unlit shader, straight alpha), grass (lit,
 * straight alpha) and a scorch mark (the fast unlit shader, multiplied), after the city and the ground. Without pair
 * they carry BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES when BTBH_VOLUMES_BENCH_LAYER_BITS=1; with pair every
 * configuration draws the volumes, the "on" ones the layers with the bit and the "off" ones without it, so that the
 * paired difference is the bit's cost.
 *
 * BTBH_VOLUMES_BENCH_ANCHOR=[two][,lid][,pair] (0.29.0, RFC 0019 phase 2) sets the window's volume anchor (a 129 x 129
 * heightfield of hills 0 to 3.5 units over the fog of war's rectangle) and gives the fog of war
 * BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT; with two, the second field is the fog's twin (its texture and anchor at half
 * its density, in the textureless mist's place), both anchored, as CHIMERA's two; with lid the fog's slab reaches 30
 * units up (CHIMERA's lid, which nearly every froxel reads), its density scaled to keep its depth; with pair the "off"
 * configurations draw the same volumes without the bit (not with BTBH_VOLUMES_BENCH_GLOBAL_CAP's pair), so that the
 * paired difference is the anchor's cost.
 *
 * BTBH_VOLUMES_BENCH_CHURN=[whole][,pair] (0.32.0, RFC 0029) churns both fields and every local volume
 * (btbh_gpu_window_scene_set_volume_churn with fields 0b11, BTBH_GPU_SCENE_VOLUME_CHURN on the volumes) in the "on"
 * configurations, the phase moving 0.04 turns a second at 60 Hz (v2's rate), or with whole held at a whole turn (the
 * variants' fixed cost alone: today's noise, the churn variant's passes); the "off" ones set no churn. With pair the
 * "off" configurations draw the same volumes, so that the paired difference is the churn's cost.
 * BTBH_VOLUMES_BENCH_SLAB=[pair] (0.32.0) lays the textureless mist (field 1) over the window's volume anchor
 * (BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB; the anchor's heightfield of BTBH_VOLUMES_BENCH_ANCHOR, set without it too);
 * with pair the "off" configurations draw the same volumes without the bit. Either pair alone, not with
 * BTBH_VOLUMES_BENCH_ANCHOR's or BTBH_VOLUMES_BENCH_GLOBAL_CAP's.
 *
 * BTBH_VOLUMES_BENCH_THIN=[pair] (0.51.0) sets BTBH_GPU_SCENE_VOLUMES_THIN_LAYERS; with pair the "off" configurations
 * draw the same volumes without it (not with the pairs above).
 *
 * BTBH_VOLUMES_BENCH_BLOOM (set) turns bloom on, as v2's presets have it.
 * BTBH_VOLUMES_BENCH_UPSCALE=fsr3 runs FSR 3 at the frame's size (render scale 1; two views run FSR 1), as Be The Bullet
 * Hell v2's 4K High does, with the volumes' reactive mask.
 *
 * With BTBH_GPU_COST_LOG=1 (the renderer's cost log, whose split frames time the volume group by itself) each frame
 * ends with a canvas present instead of the copy (the canvas submits the frame and the log times it), and a line
 * "BENCH sample <configuration> <round>" comes before each sample's frames, so that the log's lines can be told apart.
 * The log waits for every frame, so the bench's own timings mean nothing then, and are not printed.
 *
 * Output: one line a configuration (median, 10th and 90th percentiles in ms a frame), then the volumes' cost, one view
 * and split (the differences of the paired rounds: their median, 10th and 90th percentiles), then (0.19.1) the volumes'
 * CPU encode of the "on" frames (the report's cpu_encode_milliseconds), one view and split, apart for the frames whose
 * history started afresh (history_reset: the first after an "off" sample) and the others, the run's very first "on"
 * frame (its grids' first), and how many "on" frames the report called empty. With no device it is skipped (77). */
#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_internal.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_timer.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define COBJMACROS
#include <initguid.h>
#include <dxgi1_4.h>
#endif

#define BENCH_SKIP 77
#define GRID 48u
#define BATCHES 96u
/* (0.19.1) the most puffs and shots. */
#define EXTRA_BATCHES 64u
/* (0.21.x) the most ground layers. */
#define LAYER_BATCHES 32u
#define CONFIGS 4u
#define VOLUMES 24u

#if defined(__APPLE__)
#define BENCH_SHADER_EXTENSION ".metallib"
#define BENCH_SHADER_FORMAT BTBH_GPU_SHADER_FORMAT_METALLIB
#define BENCH_BACKEND BTBH_GPU_BACKEND_METAL
#else
#define BENCH_SHADER_EXTENSION ".spv"
#define BENCH_SHADER_FORMAT BTBH_GPU_SHADER_FORMAT_SPIRV
#define BENCH_BACKEND BTBH_GPU_BACKEND_VULKAN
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
static const char *const canvas_shader_names[3] = {
    "production_canvas.vert",
    "production_canvas.frag",
    "production_canvas_textured.frag",
};
static char canvas_shader_paths[3][1024];
/* BTBH_GPU_COST_LOG=1: each frame ends with a canvas present (the cost log times it) instead of the copy. */
static bool cost_log_mode;
static const char *const names[CONFIGS] = {"one-off", "one-on", "split-off", "split-on"};

/* (0.19.1) the timed frames' renderer CPU per configuration: [config][frame][the v2 sum, prepare, upload, shadow,
   geometry, post, target ensure, the volumes' encode]. */
#define CPU_CAPACITY 1024u
#define CPU_FIELDS 8u
static double cpu_samples[4][CPU_CAPACITY][CPU_FIELDS];
static uint32_t cpu_counts[4];
static bool cpu_recording;

/* BTBH_VOLUMES_BENCH_FIRST (0.19.1): each frame ends with a canvas present, as with the cost log. */
static bool first_mode;

/* The process's local video memory in MiB, summed over the adapters (DXGI's QueryVideoMemoryInfo CurrentUsage), or -1
   where it can't be read (not Windows, or no DXGI 1.4). */
static double process_video_memory(void) {
#if defined(_WIN32)
    static IDXGIFactory1 *factory = NULL;
    if (factory == NULL) {
        HMODULE module = LoadLibraryA("dxgi.dll");
        typedef HRESULT(WINAPI * CreateFactory)(REFIID, void **);
        CreateFactory create =
            module != NULL ? (CreateFactory)(void *)GetProcAddress(module, "CreateDXGIFactory1") : NULL;
        if (create == NULL || FAILED(create(&IID_IDXGIFactory1, (void **)&factory))) {
            factory = NULL;
            return -1.0;
        }
    }
    double total = 0.0;
    bool any = false;
    IDXGIAdapter1 *adapter = NULL;
    for (UINT index = 0u; IDXGIFactory1_EnumAdapters1(factory, index, &adapter) != DXGI_ERROR_NOT_FOUND; ++index) {
        IDXGIAdapter3 *adapter3 = NULL;
        if (SUCCEEDED(IDXGIAdapter1_QueryInterface(adapter, &IID_IDXGIAdapter3, (void **)&adapter3))) {
            DXGI_QUERY_VIDEO_MEMORY_INFO info;
            if (SUCCEEDED(IDXGIAdapter3_QueryVideoMemoryInfo(adapter3, 0u, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info))) {
                total += (double)info.CurrentUsage;
                any = true;
            }
            IDXGIAdapter3_Release(adapter3);
        }
        IDXGIAdapter1_Release(adapter);
    }
    return any ? total / (1024.0 * 1024.0) : -1.0;
#else
    return -1.0;
#endif
}

/* The "on" frames' CPU encode (0.19.1): [one view, split][history kept, history reset]. */
#define ENCODE_CAPACITY 2048u
static double encode_samples[2][2][ENCODE_CAPACITY];
static uint32_t encode_counts[2][2];
static double first_encode = -1.0;
static uint32_t first_encode_reset;
/* The "on" frames, and those the report called empty (BTBH_GPU_SCENE_VOLUME_FALLBACK_EMPTY, since 0.19.1). */
static uint32_t on_frames;
static uint32_t empty_frames;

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

typedef struct BenchCamera {
    float view_projection[16];
    float right[3];
    float up[3];
    float position[3];
} BenchCamera;

static BenchCamera look_at(const float eye[3], const float centre[3], float fov_y, float aspect,
    const float projection_override[16]) {
    BenchCamera camera;
    memset(&camera, 0, sizeof(camera));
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
        const float near_plane = 0.2f;
        const float far_plane = 200.0f;
        const float h = 1.0f / tanf(0.5f * fov_y);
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

static void orthographic_sun(const float sun[3], const float centre[3], float half_extent, float out[16]) {
    const float rcp = 1.0f / half_extent;
    const float range = 1.0f / (1.0f - 120.0f);
    const float orthographic[16] = {
        rcp, 0.0f, 0.0f, 0.0f,
        0.0f, rcp, 0.0f, 0.0f,
        0.0f, 0.0f, range, 0.0f,
        0.0f, 0.0f, range * 1.0f, 1.0f,
    };
    const float eye[3] = {centre[0] + sun[0], centre[1] + sun[1], centre[2] + sun[2]};
    const BenchCamera light = look_at(eye, centre, 1.0f, 1.0f, orthographic);
    memcpy(out, light.view_projection, sizeof(float) * 16u);
}

static void instance(float out[24], float x, float y, float z, float sx, float sy, float sz, const float colour[4]) {
    memset(out, 0, 24 * sizeof(float));
    out[0] = sx;
    out[5] = sy;
    out[10] = sz;
    out[12] = x;
    out[13] = y;
    out[14] = z;
    out[15] = 1.0f;
    memcpy(&out[16], colour, 4 * sizeof(float));
}

/* A unit box (-0.5..0.5), each face cut into detail x detail quads; 24 floats a vertex. */
static BTBHGPUCustomMesh *create_cube(BTBHGPUWindow *window, uint32_t detail) {
    static const float faces[6][3] = {
        {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1},
    };
    const uint32_t side = detail + 1u;
    const uint32_t vertex_count = 6u * side * side;
    const uint32_t index_count = 6u * detail * detail * 6u;
    float *vertices = calloc((size_t)vertex_count * 24u, sizeof(float));
    uint32_t *indices = calloc(index_count, sizeof(uint32_t));
    if (vertices == NULL || indices == NULL) {
        free(vertices);
        free(indices);
        return NULL;
    }
    uint32_t next_index = 0u;
    for (uint32_t face = 0u; face < 6u; ++face) {
        const float *n = faces[face];
        float u[3] = {n[1], n[2], n[0]};
        float v[3];
        cross3(n, u, v);
        const uint32_t base = face * side * side;
        for (uint32_t j = 0u; j < side; ++j) {
            for (uint32_t i = 0u; i < side; ++i) {
                const float su = -0.5f + (float)i / (float)detail;
                const float sv = -0.5f + (float)j / (float)detail;
                float *vertex = &vertices[(size_t)(base + j * side + i) * 24u];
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
        }
        for (uint32_t j = 0u; j < detail; ++j) {
            for (uint32_t i = 0u; i < detail; ++i) {
                const uint32_t a = base + j * side + i;
                const uint32_t b = a + 1u;
                const uint32_t c = a + side + 1u;
                const uint32_t d = a + side;
                const uint32_t quad[6] = {a, c, b, a, d, c};
                memcpy(&indices[next_index], quad, sizeof(quad));
                next_index += 6u;
            }
        }
    }
    BTBHGPUCustomMeshReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUCustomMesh *mesh = btbh_gpu_window_custom_mesh_create(window, vertices,
        (uint32_t)(sizeof(float) * 24u * vertex_count), vertex_count, indices, index_count, &report);
    free(vertices);
    free(indices);
    return mesh;
}

static int compare_doubles(const void *a, const void *b) {
    const double x = *(const double *)a;
    const double y = *(const double *)b;
    return x < y ? -1 : (x > y ? 1 : 0);
}

static double percentile(double *values, uint32_t count, double share) {
    qsort(values, count, sizeof(double), compare_doubles);
    const double at = share * (double)(count - 1u);
    const uint32_t low = (uint32_t)floor(at);
    const uint32_t high = low + 1u < count ? low + 1u : low;
    return values[low] + (values[high] - values[low]) * (at - (double)low);
}

typedef struct BenchScene {
    BTBHGPUWindow *window;
    BTBHGPUTexture *frame;
    BTBHGPUTexture *fog;
    float *instances;
    uint32_t instance_count;
    BTBHGPUSceneGeometryBatch batches[BATCHES + 1u + EXTRA_BATCHES + LAYER_BATCHES];
    uint32_t batch_count;
    /* (0.21.x, BTBH_VOLUMES_BENCH_LAYERS) the ground layers' batches, and how the configurations draw them: with
       layer_pair every one draws the volumes, the "on" ones the layers with BEFORE_VOLUMES and the "off" ones without;
       otherwise the layers carry the bit when layer_bits says so. */
    uint32_t layer_first;
    uint32_t layer_count;
    bool layer_pair;
    bool layer_bits;
    BTBHGPUSceneLighting lighting;
    BTBHGPUScenePost post;
    BTBHGPUSceneView views[2];
    uint32_t render_width;
    uint32_t render_height;
    BTBHGPUSceneVolume volume_list[VOLUMES];
    BTBHGPUSceneVolumes volumes;
    /* (0.20.0, BTBH_VOLUMES_BENCH_GLOBAL_CAP=<cap>,pair) what the "off" configurations draw: the volumes without the
       flag. */
    bool base_set;
    BTBHGPUSceneVolumes base_volumes;
    /* (0.32.0, BTBH_VOLUMES_BENCH_CHURN) the "on" configurations churn, the phase moving with churn_frames or held at
       a whole turn. */
    bool churn;
    bool churn_whole;
    uint64_t churn_frames;
} BenchScene;

static bool bench_frame(BenchScene *scene, uint32_t config) {
    const bool split = config >= 2u;
    const bool on = (config & 1u) != 0u;
    BTBHGPUSceneReport report;
    const BTBHGPUSceneVolumes *setting = on || scene->layer_pair
        ? &scene->volumes
        : (scene->base_set ? &scene->base_volumes : NULL);
    const bool layers_flagged = scene->layer_pair ? on : scene->layer_bits;
    for (uint32_t layer = 0u; layer < scene->layer_count; ++layer) {
        scene->batches[scene->layer_first + layer].flags2 =
            layers_flagged ? (uint8_t)BTBH_GPU_SCENE_BATCH_FLAGS2_BEFORE_VOLUMES : 0u;
    }
    if (btbh_gpu_window_scene_set_volumes(scene->window, setting, &report) != BTBH_GPU_OK) {
        fprintf(stderr, "set_volumes: %s\n", report.message);
        return false;
    }
    if (scene->churn) {
        /* (0.32.0: the "on" configurations churn both fields and the volumes with the bit, 0.04 turns a second at 60 Hz
           or a whole turn held; the "off" ones set none.) */
        BTBHGPUSceneVolumeChurn churn;
        memset(&churn, 0, sizeof(churn));
        churn.fields = 3u;
        scene->churn_frames += 1u;
        churn.phase = scene->churn_whole ? 1.0f : (float)fmod((double)scene->churn_frames * (0.04 / 60.0), 1.0);
        if (btbh_gpu_window_scene_set_volume_churn(scene->window, on ? &churn : NULL, &report) != BTBH_GPU_OK) {
            fprintf(stderr, "set_volume_churn: %s\n", report.message);
            return false;
        }
    }
    const char *p[11];
    for (int index = 0; index < 11; ++index) {
        p[index] = shader_paths[index];
    }
    BTBHGPUSceneViewReport view_reports[2];
    const BTBHGPUResult result = btbh_gpu_window_scene_present_views(scene->window, p[0], p[1], p[2], p[3], p[4],
        p[5], p[6], p[7], p[8], p[9], p[10], BENCH_SHADER_FORMAT, scene->render_width, scene->render_height,
        scene->views, split ? 2u : 1u, &scene->lighting, &scene->post, scene->instances, scene->instance_count,
        scene->instance_count, scene->batches, NULL, NULL, scene->batch_count, 30u, 40u, 55u, 255u, view_reports,
        &report);
    if (result != BTBH_GPU_OK) {
        fprintf(stderr, "%s: present: %s\n", names[config], report.message);
        return false;
    }
    if (cpu_recording && cpu_counts[config] < CPU_CAPACITY) {
        double *row = cpu_samples[config][cpu_counts[config]];
        row[0] = report.cpu_prepare_milliseconds + report.cpu_upload_milliseconds +
            report.cpu_shadow_encode_milliseconds + report.cpu_geometry_encode_milliseconds +
            report.cpu_post_encode_milliseconds;
        row[1] = report.cpu_prepare_milliseconds;
        row[2] = report.cpu_upload_milliseconds;
        row[3] = report.cpu_shadow_encode_milliseconds;
        row[4] = report.cpu_geometry_encode_milliseconds;
        row[5] = report.cpu_post_encode_milliseconds;
        row[6] = report.cpu_target_ensure_milliseconds;
        BTBHGPUSceneVolumeReport volume_cpu;
        (void)btbh_gpu_window_scene_volume_report(scene->window, &volume_cpu);
        row[7] = on ? volume_cpu.cpu_encode_milliseconds : 0.0;
        cpu_counts[config] += 1u;
    }
    if (on) {
        BTBHGPUSceneVolumeReport volume_report;
        (void)btbh_gpu_window_scene_volume_report(scene->window, &volume_report);
        const uint32_t reset = volume_report.history_reset != 0u ? 1u : 0u;
        uint32_t *count = &encode_counts[split ? 1u : 0u][reset];
        if (*count < ENCODE_CAPACITY) {
            encode_samples[split ? 1u : 0u][reset][*count] = volume_report.cpu_encode_milliseconds;
            *count += 1u;
        }
        if (first_encode < 0.0) {
            first_encode = volume_report.cpu_encode_milliseconds;
            first_encode_reset = reset;
        }
        on_frames += 1u;
#if defined(BTBH_GPU_SCENE_HAS_VOLUME_FALLBACK_EMPTY)
        empty_frames += volume_report.fallback_reason == BTBH_GPU_SCENE_VOLUME_FALLBACK_EMPTY ? 1u : 0u;
#endif
    }
    if (cost_log_mode || first_mode) {
        BTBHGPUCanvasPass pass;
        memset(&pass, 0, sizeof(pass));
        BTBHGPUCanvasReport canvas_report;
        if (btbh_gpu_window_canvas_present(scene->window, canvas_shader_paths[0], canvas_shader_paths[1],
                canvas_shader_paths[2], BENCH_SHADER_FORMAT, NULL, 0u, NULL, 0u, &pass, 1u, &canvas_report) !=
            BTBH_GPU_OK) {
            fprintf(stderr, "%s: canvas: %s\n", names[config], canvas_report.message);
            return false;
        }
        return true;
    }
    BTBHGPUTextureReport copied;
    if (btbh_gpu_window_copy_pending_scene_texture(scene->window, scene->frame, &copied) != BTBH_GPU_OK) {
        fprintf(stderr, "%s: copy: %s\n", names[config], copied.message);
        return false;
    }
    return true;
}

static uint8_t quality_of(const char *text) {
    if (text == NULL || strcmp(text, "low") == 0) {
        return BTBH_GPU_SCENE_VOLUME_QUALITY_LOW;
    }
    if (strcmp(text, "analytic") == 0) {
        return BTBH_GPU_SCENE_VOLUME_QUALITY_ANALYTIC;
    }
    if (strcmp(text, "medium") == 0) {
        return BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM;
    }
    if (strcmp(text, "high") == 0) {
        return BTBH_GPU_SCENE_VOLUME_QUALITY_HIGH;
    }
    return BTBH_GPU_SCENE_VOLUME_QUALITY_LOW;
}

static void parse_size(const char *text, uint32_t *width, uint32_t *height) {
    if (text == NULL) {
        return;
    }
    char *end = NULL;
    const unsigned long w = strtoul(text, &end, 10);
    const unsigned long h = end != NULL && *end == 'x' ? strtoul(end + 1, NULL, 10) : 0ul;
    if (w >= 64ul && h >= 64ul && w <= 8192ul && h <= 8192ul) {
        *width = (uint32_t)w;
        *height = (uint32_t)h;
    }
}

int main(void) {
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    /* (0.20.0: BTBH_VOLUMES_BENCH_SHADERS, another shader directory.) */
    const char *shader_text = SDL_getenv("BTBH_VOLUMES_BENCH_SHADERS");
    const char *shader_directory = shader_text != NULL && shader_text[0] != '\0' ? shader_text
                                                                                 : BTBH_GPU_SMOKE_SHADER_DIR;
    for (int index = 0; index < 11; ++index) {
        (void)snprintf(shader_paths[index], sizeof(shader_paths[index]), "%s/%s%s", shader_directory,
            shader_names[index], BENCH_SHADER_EXTENSION);
    }
    for (int index = 0; index < 3; ++index) {
        (void)snprintf(canvas_shader_paths[index], sizeof(canvas_shader_paths[index]), "%s/%s%s",
            shader_directory, canvas_shader_names[index], BENCH_SHADER_EXTENSION);
    }
    const char *cost_text = SDL_getenv("BTBH_GPU_COST_LOG");
    cost_log_mode = cost_text != NULL && strcmp(cost_text, "1") == 0;
    const char *upscale_text = SDL_getenv("BTBH_VOLUMES_BENCH_UPSCALE");
    const bool fsr3 = upscale_text != NULL && strcmp(upscale_text, "fsr3") == 0;
    uint32_t width = 3840u;
    uint32_t height = 2160u;
    parse_size(SDL_getenv("BTBH_VOLUMES_BENCH_SIZE"), &width, &height);
    uint32_t render_width = width;
    uint32_t render_height = height;
    parse_size(SDL_getenv("BTBH_VOLUMES_BENCH_RENDER"), &render_width, &render_height);
    const uint8_t quality = quality_of(SDL_getenv("BTBH_VOLUMES_BENCH_QUALITY"));
    const char *batch_text = SDL_getenv("BTBH_VOLUMES_BENCH_BATCH");
    const uint32_t frames_per_sample = batch_text != NULL && atoi(batch_text) > 0 ? (uint32_t)atoi(batch_text) : 8u;
    const char *rounds_text = SDL_getenv("BTBH_VOLUMES_BENCH_ROUNDS");
    const uint32_t rounds = rounds_text != NULL && atoi(rounds_text) > 4 ? (uint32_t)atoi(rounds_text) : 24u;

    (void)SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    const BTBHGPUDeviceDescriptor device_descriptor = {
        .backend = BENCH_BACKEND,
        .required_features = BTBH_GPU_REQUIRED_FEATURES,
        .debug_mode = 0,
    };
    BTBHGPUDeviceReport device_report;
    memset(&device_report, 0, sizeof(device_report));
    BTBHGPUDevice *device = btbh_gpu_device_create(&device_descriptor, &device_report);
    if (device == NULL) {
        fprintf(stderr, "skipped: no device (%s)\n", device_report.message);
        return BENCH_SKIP;
    }
    static BenchScene scene;
    memset(&scene, 0, sizeof(scene));
    scene.render_width = render_width;
    scene.render_height = render_height;
    const BTBHGPUWindowDescriptor window_descriptor = {
        .title = "BTBH volumes bench",
        .width = (int)width,
        .height = (int)height,
        .hidden = 1,
        .high_pixel_density = 0,
    };
    BTBHGPUWindowReport window_report;
    memset(&window_report, 0, sizeof(window_report));
    scene.window = btbh_gpu_window_create(&window_descriptor, &window_report);
    if (scene.window == NULL || btbh_gpu_window_claim(device, scene.window, &window_report) != BTBH_GPU_OK) {
        fprintf(stderr, "window: %s\n", window_report.message);
        return 1;
    }
    BTBHGPUTextureReport texture_report;
    scene.frame = btbh_gpu_window_render_target_create(scene.window, width, height, BTBH_GPU_TEXTURE_FILTER_LINEAR,
        &texture_report);
    BTBHGPUCustomMesh *cube = create_cube(scene.window, 8u);
    if (scene.frame == NULL || cube == NULL) {
        fprintf(stderr, "resources\n");
        return 1;
    }
    /* The city: boxes in rows, half a row a batch, the ground last. */
    const char *puffs_text = SDL_getenv("BTBH_VOLUMES_BENCH_PUFFS");
    const char *shots_text = SDL_getenv("BTBH_VOLUMES_BENCH_SHOTS");
    const char *bits_text = SDL_getenv("BTBH_VOLUMES_BENCH_PUFF_BITS");
    uint32_t puffs = puffs_text != NULL && atoi(puffs_text) > 0 ? (uint32_t)atoi(puffs_text) : 0u;
    uint32_t shots = shots_text != NULL && atoi(shots_text) > 0 ? (uint32_t)atoi(shots_text) : 0u;
    puffs = puffs < EXTRA_BATCHES ? puffs : EXTRA_BATCHES;
    shots = shots < EXTRA_BATCHES - puffs ? shots : EXTRA_BATCHES - puffs;
    const bool puff_bits = bits_text != NULL && strcmp(bits_text, "1") == 0;
    /* (0.21.x) the ground layers. */
    const char *layers_text = SDL_getenv("BTBH_VOLUMES_BENCH_LAYERS");
    const char *layer_bits_text = SDL_getenv("BTBH_VOLUMES_BENCH_LAYER_BITS");
    uint32_t layers = layers_text != NULL && atoi(layers_text) > 0 ? (uint32_t)atoi(layers_text) : 0u;
    layers = layers < LAYER_BATCHES ? layers : LAYER_BATCHES;
    scene.layer_pair = layers > 0u && strstr(layers_text, "pair") != NULL;
    scene.layer_bits = layer_bits_text != NULL && strcmp(layer_bits_text, "1") == 0;
    scene.instance_count = GRID * GRID + 1u + puffs + shots + layers;
    scene.instances = calloc((size_t)scene.instance_count * 24u, sizeof(float));
    const float spacing = 1.5f;
    const float half = 0.5f * spacing * (float)GRID;
    for (uint32_t row = 0u; row < GRID; ++row) {
        for (uint32_t column = 0u; column < GRID; ++column) {
            const uint32_t at = row * GRID + column;
            const float h = 0.5f + 5.5f * (float)(((row * 7919u + column * 104729u) % 97u)) / 96.0f;
            const float colour[4] = {0.55f + 0.1f * (float)(row % 3u), 0.5f, 0.45f + 0.1f * (float)(column % 3u),
                1.0f};
            instance(&scene.instances[(size_t)at * 24u], -half + spacing * ((float)column + 0.5f), 0.5f * h,
                -half + spacing * ((float)row + 0.5f), 1.0f, h, 1.0f, colour);
        }
    }
    /* (0.19.1) the puffs and shots: small transparent cubes over the city, in turn. */
    for (uint32_t extra = 0u; extra < puffs + shots; ++extra) {
        const float colour[4] = {0.6f, 0.58f, 0.55f, 0.5f};
        const float x = -18.0f + 1.7f * (float)(extra % 22u);
        const float z = -8.0f + 3.1f * (float)(extra / 22u);
        instance(&scene.instances[(size_t)(GRID * GRID + 1u + extra) * 24u], x, 6.5f + (float)(extra % 3u), z, 1.4f,
            1.4f, 1.4f, colour);
    }
    const float ground_colour[4] = {0.35f, 0.36f, 0.33f, 1.0f};
    instance(&scene.instances[(size_t)(GRID * GRID) * 24u], 0.0f, -0.05f, 0.0f, 4.0f * half, 0.1f, 4.0f * half,
        ground_colour);
    for (uint32_t batch = 0u; batch <= BATCHES; ++batch) {
        BTBHGPUSceneGeometryBatch *b = &scene.batches[batch];
        memset(b, 0, sizeof(*b));
        b->kind = BTBH_GPU_SCENE_GEOMETRY_CUSTOM_MESH;
        b->custom_mesh = cube;
        b->material_slot = -1;
        b->first_instance = batch < BATCHES ? batch * (GRID / 2u) : GRID * GRID;
        b->instance_count = batch < BATCHES ? GRID / 2u : 1u;
        b->albedo_red = 255u;
        b->albedo_green = 255u;
        b->albedo_blue = 255u;
        b->albedo_alpha = 255u;
        b->uv_scale_x = 1.0f;
        b->uv_scale_y = 1.0f;
        b->roughness = 0.7f;
        b->occlusion = 1.0f;
        b->depth_compare = BTBH_GPU_SCENE_DEPTH_LESS;
        b->cull_mode = BTBH_GPU_SCENE_CULL_BACK;
        b->stencil_pass = BTBH_GPU_SCENE_STENCIL_REPLACE;
    }
    scene.batch_count = BATCHES + 1u;
    uint32_t puffs_made = 0u;
    uint32_t shots_made = 0u;
    for (uint32_t extra = 0u; extra < puffs + shots; ++extra) {
        /* Puffs and shots in turn while both last. */
        const bool puff = puffs_made < puffs && (shots_made >= shots || (extra % 2u) == 0u);
        BTBHGPUSceneGeometryBatch *b = &scene.batches[scene.batch_count];
        *b = scene.batches[0];
        b->first_instance = GRID * GRID + 1u + extra;
        b->instance_count = 1u;
        b->transparency_enabled = 1u;
        b->cull_mode = BTBH_GPU_SCENE_CULL_NONE;
        if (puff) {
            b->surface_variant = BTBH_GPU_SCENE_SURFACE_LIT_PARTICLE;
            b->unlit_enabled = 0u;
            b->flags2 = puff_bits ? BTBH_GPU_SCENE_BATCH_FLAGS2_IN_VOLUMES : 0u;
            puffs_made += 1u;
        } else {
            b->unlit_enabled = 1u;
            b->blend_mode = BTBH_GPU_SCENE_BLEND_ADDITIVE;
            shots_made += 1u;
        }
        scene.batch_count += 1u;
    }
    /* (0.21.x) the ground layers: flat boxes 2 cm over the ground, sand, grass and scorch in turn. */
    scene.layer_first = scene.batch_count;
    scene.layer_count = layers;
    for (uint32_t layer = 0u; layer < layers; ++layer) {
        static const float layer_colours[3][4] = {
            {0.9f, 0.8f, 0.5f, 0.6f}, {0.35f, 0.7f, 0.3f, 0.7f}, {0.45f, 0.4f, 0.35f, 1.0f},
        };
        const uint32_t cell = layer % 16u;
        const float ring = 5.0f * (float)(layer / 16u);
        const uint32_t instance_index = GRID * GRID + 1u + puffs + shots + layer;
        instance(&scene.instances[(size_t)instance_index * 24u], -24.0f + 16.0f * (float)(cell % 4u) + ring, 0.012f,
            -24.0f + 16.0f * (float)(cell / 4u) + ring, 18.0f, 0.02f, 18.0f, layer_colours[layer % 3u]);
        BTBHGPUSceneGeometryBatch *b = &scene.batches[scene.batch_count];
        *b = scene.batches[0];
        b->first_instance = instance_index;
        b->instance_count = 1u;
        b->transparency_enabled = 1u;
        b->unlit_enabled = layer % 3u == 1u ? 0u : 1u;
        b->blend_mode = layer % 3u == 2u ? BTBH_GPU_SCENE_BLEND_MULTIPLIED : BTBH_GPU_SCENE_BLEND_ALPHA;
        scene.batch_count += 1u;
    }
    /* Light: the sun with its map, the sky, 40 lamps and 32 point lights over the city. */
    BTBHGPUSceneLighting *lighting = &scene.lighting;
    lighting->ambient_red = 0.5f;
    lighting->ambient_green = 0.6f;
    lighting->ambient_blue = 0.8f;
    lighting->ambient_energy = 0.4f;
    float sun[3] = {0.4f, 1.0f, 0.3f};
    normalize3(sun);
    lighting->directional_x = -sun[0];
    lighting->directional_y = -sun[1];
    lighting->directional_z = -sun[2];
    lighting->directional_energy = 2.5f;
    lighting->directional_red = 1.0f;
    lighting->directional_green = 0.92f;
    lighting->directional_blue = 0.8f;
    lighting->spot_range = 8.0f;
    lighting->spot_falloff = 1.0f;
    lighting->spot_inner_cutoff = 1.0f;
    const float centre[3] = {0.0f, 0.0f, 0.0f};
    const float sun_offset[3] = {sun[0] * 60.0f, sun[1] * 60.0f, sun[2] * 60.0f};
    orthographic_sun(sun_offset, centre, half + 4.0f, lighting->directional_shadow_view_projection);
    lighting->directional_shadow_enabled = 1u;
    lighting->directional_shadow_softness = 1.0f;
    lighting->lamp_count = BTBH_GPU_SCENE_MAX_LAMPS;
    lighting->lamp_core_radius = 0.6f;
    for (uint32_t lamp = 0u; lamp < BTBH_GPU_SCENE_MAX_LAMPS; ++lamp) {
        lighting->lamp_position_reach[lamp][0] = -24.0f + 6.0f * (float)(lamp % 8u) + 1.0f;
        lighting->lamp_position_reach[lamp][1] = 1.2f;
        lighting->lamp_position_reach[lamp][2] = -12.0f + 6.0f * (float)(lamp / 8u);
        lighting->lamp_position_reach[lamp][3] = 5.0f;
        lighting->lamp_color_energy[lamp][0] = 1.0f;
        lighting->lamp_color_energy[lamp][1] = 0.75f;
        lighting->lamp_color_energy[lamp][2] = 0.45f;
        lighting->lamp_color_energy[lamp][3] = 2.0f;
    }
    lighting->point_light_count = BTBH_GPU_SCENE_POINT_LIGHTS;
    for (uint32_t light = 0u; light < BTBH_GPU_SCENE_POINT_LIGHTS; ++light) {
        float *point = lighting->point_lights[light];
        point[0] = -20.0f + 5.0f * (float)(light % 8u);
        point[1] = 2.0f;
        point[2] = -10.0f + 5.0f * (float)(light / 8u);
        point[3] = 4.0f;
        point[4] = 1.0f;
        point[5] = 0.5f;
        point[6] = 0.2f;
        point[7] = 2.0f;
    }
    BTBHGPUScenePost *post = &scene.post;
    post->tonemap_white = 1.0f;
    post->exposure = 1.0f;
    post->contrast = 1.0f;
    post->saturation = 1.0f;
    post->blur_curve = 1.0f;
    post->tonemap_mode = BTBH_GPU_SCENE_TONEMAP_ACES;
    if (SDL_getenv("BTBH_VOLUMES_BENCH_BLOOM") != NULL) {
        /* (v2's presets run bloom, so the HDR composite runs anyway.) */
        post->bloom_enabled = 1u;
        post->bloom_intensity = 0.4f;
        post->bloom_threshold = 1.0f;
        post->bloom_soft_knee = 0.5f;
        post->bloom_scatter = 0.7f;
    }
    post->upscale_mode = render_width < width ? BTBH_GPU_SCENE_UPSCALE_FSR1 : BTBH_GPU_SCENE_UPSCALE_LINEAR;
    if (fsr3) {
        post->upscale_mode = BTBH_GPU_SCENE_UPSCALE_FSR3;
        post->temporal_camera_near = 0.2f;
        post->temporal_camera_far = 200.0f;
        post->temporal_vertical_fov = 0.8f;
        post->temporal_frame_seconds = 1.0f / 60.0f;
        post->temporal_meters_per_unit = 1.0f;
        post->temporal_reactive_scale = 0.3f;
    }
    /* The cameras: one, and two 16 apart split down the middle. */
    const float aspect = (float)width / (float)height;
    for (uint32_t view = 0u; view < 2u; ++view) {
        const float x = view == 0u ? -8.0f : 8.0f;
        const float eye[3] = {x, 34.0f, 28.0f};
        const float target[3] = {x, 0.0f, 0.0f};
        const BenchCamera camera = look_at(eye, target, 0.8f, aspect, NULL);
        memcpy(scene.views[view].view_projection, camera.view_projection, sizeof(camera.view_projection));
        memcpy(scene.views[view].right, camera.right, sizeof(camera.right));
        memcpy(scene.views[view].up, camera.up, sizeof(camera.up));
        memcpy(scene.views[view].position, camera.position, sizeof(camera.position));
    }
    /* (One view is view 0 over the whole frame; split, the halves.) */
    BTBHGPUSceneView split_views[2];
    memcpy(split_views, scene.views, sizeof(split_views));
    split_views[0].clip[0] = -1.0f;
    split_views[0].clip[2] = 0.5f * (float)width;
    split_views[1].clip[0] = 1.0f;
    split_views[1].clip[2] = -0.5f * (float)width;
    /* The fog of war's texture: fog over most of the city, a revealed disc and band. */
    static uint8_t fog_pixels[64u * 64u * 4u];
    for (uint32_t y = 0u; y < 64u; ++y) {
        for (uint32_t x = 0u; x < 64u; ++x) {
            const float dx = (float)x - 32.0f;
            const float dy = (float)y - 40.0f;
            const float revealed = sqrtf(dx * dx + dy * dy) < 14.0f || y > 40u ? 0.0f : 1.0f;
            fog_pixels[(y * 64u + x) * 4u + 3u] = (uint8_t)(revealed * 255.0f);
        }
    }
    scene.fog = btbh_gpu_window_texture_create_rgba8_ex(scene.window, fog_pixels, 64u, 64u, 0u,
        BTBH_GPU_TEXTURE_FILTER_LINEAR, BTBH_GPU_TEXTURE_WRAP_CLAMP, BTBH_GPU_TEXTURE_COLOR_SPACE_LINEAR,
        &texture_report);
    BTBHGPUSceneVolumes *volumes = &scene.volumes;
    volumes->quality = quality;
    volumes->near_distance = 2.0f;
    volumes->far_distance = 90.0f;
    volumes->slice_curve = 0.5f;
    volumes->temporal_blend = 0.1f;
    volumes->reactive_scale = 0.3f;
    volumes->global_albedo[0] = 0.85f;
    volumes->global_albedo[1] = 0.88f;
    volumes->global_albedo[2] = 0.92f;
    volumes->global_density = 0.008f;
    volumes->height_density = 0.06f;
    volumes->height_base = 0.5f;
    volumes->height_falloff = 0.8f;
    BTBHGPUSceneVolumeField *fog = &volumes->fields[0];
    fog->texture = scene.fog;
    fog->world_rect[0] = -half;
    fog->world_rect[1] = -half;
    fog->world_rect[2] = half;
    fog->world_rect[3] = half;
    fog->bottom = -1.0f;
    fog->top = 6.5f;
    fog->top_softness = 1.0f;
    fog->density = 0.4f;
    fog->profile_exponent = 1.0f;
    fog->emission[0] = 0.02f;
    fog->emission[1] = 0.025f;
    fog->emission[2] = 0.04f;
    /* (BTBH_VOLUMES_BENCH_NO_NOISE set: the fog of war without its noise, to see the noise's share.) */
    fog->noise_strength = SDL_getenv("BTBH_VOLUMES_BENCH_NO_NOISE") != NULL ? 0.0f : 0.3f;
    fog->noise_frequency = 0.3f;
    fog->channel = 3u;
    fog->flags = BTBH_GPU_SCENE_VOLUME_FIELD_ALONG_VIEW | BTBH_GPU_SCENE_VOLUME_FIELD_UNLIT;
    BTBHGPUSceneVolumeField *mist = &volumes->fields[1];
    mist->bottom = 0.0f;
    mist->top = 1.0f;
    mist->top_softness = 1.0f;
    mist->density = 0.15f;
    mist->albedo[0] = 0.9f;
    mist->albedo[1] = 0.9f;
    mist->albedo[2] = 0.9f;
    mist->noise_strength = 0.6f;
    mist->noise_frequency = 0.4f;
    for (uint32_t index = 0u; index < VOLUMES; ++index) {
        BTBHGPUSceneVolume *v = &scene.volume_list[index];
        v->shape = (uint8_t)(index % 3u);
        v->center[0] = -22.0f + 2.0f * (float)index;
        v->center[1] = 1.5f + (float)(index % 4u);
        v->center[2] = -10.0f + 3.0f * (float)(index % 7u);
        v->density = 0.8f;
        v->axis_x[0] = 1.5f + 0.2f * (float)(index % 5u);
        v->axis_y[1] = 1.2f;
        v->axis_z[2] = 1.5f;
        v->edge_softness = 0.5f;
        v->noise_strength = 0.6f;
        v->albedo[0] = 0.6f;
        v->albedo[1] = 0.58f;
        v->albedo[2] = 0.55f;
        v->phase_g = 0.3f;
        if (index % 6u == 0u) {
            v->emission[0] = 4.0f;
            v->emission[1] = 1.5f;
            v->emission[2] = 0.3f;
            v->emission_falloff = 1.0f;
        }
    }
    volumes->volumes = scene.volume_list;
    volumes->volume_count = VOLUMES;
    /* (0.19.1: BTBH_VOLUMES_BENCH_SET empty or typical.) */
    const char *set_text = SDL_getenv("BTBH_VOLUMES_BENCH_SET");
    const char *set_name = "full";
    if (set_text != NULL && strcmp(set_text, "empty") == 0) {
        set_name = "empty";
        volumes->global_density = 0.0f;
        volumes->height_density = 0.0f;
        SDL_zeroa(volumes->fields);
        volumes->volume_count = 0u;
    } else if (set_text != NULL && strcmp(set_text, "typical") == 0) {
        set_name = "typical";
        volumes->global_density = 0.0f;
        SDL_zeroa(volumes->fields);
        /* Every fourth volume: x -22 to 18 across the city, the first and the fourth (12) emissive. */
        for (uint32_t index = 0u; index < 6u; ++index) {
            scene.volume_list[index] = scene.volume_list[index * 4u];
        }
        volumes->volume_count = 6u;
    }
    /* (0.19.1: BTBH_VOLUMES_BENCH_FIRST, a new grid's first frames, one view.) */
    const char *first_text = SDL_getenv("BTBH_VOLUMES_BENCH_FIRST");
    const uint32_t first_trials = first_text != NULL && atoi(first_text) > 0 ? (uint32_t)atoi(first_text) : 0u;
    if (first_trials > 0u && quality >= BTBH_GPU_SCENE_VOLUME_QUALITY_LOW) {
        first_mode = true;
        const uint32_t base_width = quality == BTBH_GPU_SCENE_VOLUME_QUALITY_LOW
            ? 64u
            : (quality == BTBH_GPU_SCENE_VOLUME_QUALITY_MEDIUM ? 96u : 160u);
        SDL_zero(scene.views[0].clip);
        const char *p[11];
        for (int index = 0; index < 11; ++index) {
            p[index] = shader_paths[index];
        }
        const char *wait_text = SDL_getenv("BTBH_VOLUMES_BENCH_FIRST_WAIT");
        const uint32_t wait_every = wait_text != NULL && atoi(wait_text) > 0 ? (uint32_t)atoi(wait_text) : 0u;
        printf("BENCH first size=%ux%u render=%ux%u quality=%u set=%s trials=%u wait=%u (video memory in MiB, -1: "
            "unread)\n", width, height, render_width, render_height, quality, set_name, first_trials, wait_every);
        for (uint32_t trial = 0u; trial < first_trials && trial < 64u; ++trial) {
            const uint32_t grid_width = trial % 2u == 0u ? base_width : base_width + 8u;
            scene.volumes.grid_width = (uint16_t)grid_width;
            BTBHGPUSceneReport report;
            if (btbh_gpu_window_scene_set_volumes(scene.window, &scene.volumes, &report) != BTBH_GPU_OK) {
                fprintf(stderr, "set_volumes: %s\n", report.message);
                return 1;
            }
            const double memory_before = process_video_memory();
            if (btbh_gpu_window_scene_prewarm_views(scene.window, p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7], p[8],
                    p[9], p[10], BENCH_SHADER_FORMAT, render_width, render_height, scene.views, 1u, &scene.lighting,
                    &scene.post, scene.batches, scene.batch_count, &report) != BTBH_GPU_OK) {
                fprintf(stderr, "prewarm: %s\n", report.message);
                return 1;
            }
            (void)SDL_WaitForGPUIdle(scene.window->device->gpu);
            const double memory_prewarmed = process_video_memory();
            double encode[8];
            double memory[8];
            for (uint32_t frame = 0u; frame < 8u; ++frame) {
                if (!bench_frame(&scene, 1u)) {
                    return 1;
                }
                BTBHGPUSceneVolumeReport volume_report;
                (void)btbh_gpu_window_scene_volume_report(scene.window, &volume_report);
                encode[frame] = volume_report.cpu_encode_milliseconds;
                memory[frame] = process_video_memory();
                if (wait_every > 0u && (frame + 1u) % wait_every == 0u) {
                    (void)SDL_WaitForGPUIdle(scene.window->device->gpu);
                }
            }
            (void)SDL_WaitForGPUIdle(scene.window->device->gpu);
            const double memory_settled = process_video_memory();
            printf("BENCH first trial %u grid_width %u: prewarm %+.0f MiB (from %.0f); encode ms", trial, grid_width,
                memory_prewarmed - memory_before, memory_before);
            for (uint32_t frame = 0u; frame < 8u; ++frame) {
                printf(" %.4f", encode[frame]);
            }
            printf("; memory after each frame against the prewarm, MiB");
            for (uint32_t frame = 0u; frame < 8u; ++frame) {
                printf(" %+.0f", memory[frame] - memory_prewarmed);
            }
            printf("; settled %+.0f\n", memory_settled - memory_prewarmed);
        }
        btbh_gpu_texture_destroy(scene.fog);
        btbh_gpu_texture_destroy(scene.frame);
        btbh_gpu_custom_mesh_destroy(cube);
        free(scene.instances);
        btbh_gpu_window_destroy(scene.window);
        btbh_gpu_device_shutdown(device);
        btbh_gpu_device_destroy(device);
        return 0;
    }
    /* (0.19.1: the asks' options.) */
    const char *haze_text = SDL_getenv("BTBH_VOLUMES_BENCH_HAZE");
    if (haze_text != NULL) {
        char *end = NULL;
        const unsigned long start = strtoul(haze_text, &end, 10);
        const unsigned long ramp = end != NULL && *end == ',' ? strtoul(end + 1, NULL, 10) : 0ul;
        volumes->global_start = (uint8_t)(start < 255ul ? start : 255ul);
        volumes->global_ramp = (uint8_t)(ramp < 255ul ? ramp : 255ul);
    }
    if (SDL_getenv("BTBH_VOLUMES_BENCH_BY_HEIGHT") != NULL) {
        volumes->fields[0].flags |= BTBH_GPU_SCENE_VOLUME_FIELD_BY_HEIGHT;
    }
    const char *light_text = SDL_getenv("BTBH_VOLUMES_BENCH_LIGHT_SCALE");
    if (light_text != NULL && atoi(light_text) > 0) {
        volumes->fields[0].light_scale_256 = (uint16_t)atoi(light_text);
        volumes->fields[1].light_scale_256 = (uint16_t)atoi(light_text);
    }
    /* (0.20.0: maximum_opacity, and the global medium's own cap, alone or paired with the same volumes without it.) */
    const char *cap_text = SDL_getenv("BTBH_VOLUMES_BENCH_CAP");
    if (cap_text != NULL) {
        volumes->maximum_opacity = (float)atof(cap_text);
    }
    const char *global_cap_text = SDL_getenv("BTBH_VOLUMES_BENCH_GLOBAL_CAP");
    if (global_cap_text != NULL) {
        volumes->maximum_opacity = (float)atof(global_cap_text);
        scene.base_volumes = *volumes;
        scene.base_set = strstr(global_cap_text, "pair") != NULL;
        volumes->flags |= BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL;
    }
    /* (0.29.0: the heightfield anchor, alone or paired with the same volumes without it.) */
    const char *anchor_text = SDL_getenv("BTBH_VOLUMES_BENCH_ANCHOR");
    /* (0.32.0: the anchored slab takes the same anchor.) */
    const char *slab_text = SDL_getenv("BTBH_VOLUMES_BENCH_SLAB");
    BTBHGPUTexture *anchor_field = NULL;
    if (anchor_text != NULL || slab_text != NULL) {
        enum { ANCHOR_SIDE = 129 };
        static float anchor_heights[ANCHOR_SIDE * ANCHOR_SIDE];
        for (int j = 0; j < ANCHOR_SIDE; ++j) {
            for (int i = 0; i < ANCHOR_SIDE; ++i) {
                anchor_heights[j * ANCHOR_SIDE + i] =
                    1.5f + 1.5f * sinf(0.21f * (float)i) * cosf(0.17f * (float)j) + 0.5f * sinf(0.05f * (float)(i + j));
            }
        }
        BTBHGPUTextureReport anchor_report;
        memset(&anchor_report, 0, sizeof(anchor_report));
        anchor_field = btbh_gpu_window_heightfield_create(scene.window, anchor_heights, ANCHOR_SIDE, ANCHOR_SIDE,
            &anchor_report);
        if (anchor_field == NULL) {
            fprintf(stderr, "anchor heightfield: %s\n", anchor_report.message);
            return 1;
        }
        BTBHGPUSceneHeightLift anchor;
        memset(&anchor, 0, sizeof(anchor));
        anchor.heightfield = anchor_field;
        const float span = 2.0f * half;
        anchor.world_to_uv[0] = 1.0f / span;
        anchor.world_to_uv[1] = 1.0f / span;
        anchor.world_to_uv[2] = 0.5f;
        anchor.world_to_uv[3] = 0.5f;
        BTBHGPUSceneReport anchor_set;
        if (btbh_gpu_window_scene_set_volume_anchor(scene.window, &anchor, &anchor_set) != BTBH_GPU_OK) {
            fprintf(stderr, "set_volume_anchor: %s\n", anchor_set.message);
            return 1;
        }
    }
    if (anchor_text != NULL) {
        if (strstr(anchor_text, "lid") != NULL) {
            /* (CHIMERA's lid: the fog of war's slab from the ground up to just under the camera, so that nearly every
               froxel reads it, on and off.) */
            volumes->fields[0].top = 30.0f;
            volumes->fields[0].density *= 6.5f / 30.0f;
        }
        if (strstr(anchor_text, "two") != NULL) {
            /* (CHIMERA's two fields: the fog of war's twin, the same texture and anchor at half the density.) */
            volumes->fields[1] = volumes->fields[0];
            volumes->fields[1].density = 0.5f * volumes->fields[0].density;
        }
        scene.base_volumes = *volumes;
        scene.base_set = strstr(anchor_text, "pair") != NULL;
        volumes->fields[0].flags |= BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT;
        if (strstr(anchor_text, "two") != NULL) {
            volumes->fields[1].flags |= BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT;
        }
    }
    /* (0.32.0: the churn and the anchored slab, alone or paired with the same volumes without them.) */
    const char *churn_text = SDL_getenv("BTBH_VOLUMES_BENCH_CHURN");
    if (churn_text != NULL || slab_text != NULL) {
        const bool pair = (churn_text != NULL && strstr(churn_text, "pair") != NULL) ||
            (slab_text != NULL && strstr(slab_text, "pair") != NULL);
        if (churn_text != NULL) {
            scene.churn = true;
            scene.churn_whole = strstr(churn_text, "whole") != NULL;
            for (uint32_t index = 0u; index < VOLUMES; ++index) {
                scene.volume_list[index].flags |= BTBH_GPU_SCENE_VOLUME_CHURN;
            }
        }
        scene.base_volumes = *volumes;
        scene.base_set = pair;
        if (slab_text != NULL) {
            volumes->fields[1].flags |= BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB;
        }
        printf("BENCH churn and slab: %s%s%s\n", churn_text != NULL
            ? (scene.churn_whole ? "the churn at a whole turn" : "the churn at 0.04 turns a second")
            : "no churn", slab_text != NULL ? ", the mist over the anchor" : "",
            pair ? ", \"off\" the same volumes without them" : "");
    }
    /* (0.51.0: thin layers, alone or paired with the same volumes without them.) */
    const char *thin_text = SDL_getenv("BTBH_VOLUMES_BENCH_THIN");
    if (thin_text != NULL) {
        scene.base_volumes = *volumes;
        scene.base_set = strstr(thin_text, "pair") != NULL;
        volumes->flags |= BTBH_GPU_SCENE_VOLUMES_THIN_LAYERS;
        printf("BENCH thin layers%s\n", scene.base_set ? ", \"off\" the same volumes without them" : "");
    }
    printf("BENCH volumes: maximum_opacity %.3f, flags 0x%02x%s%s\n", (double)volumes->maximum_opacity,
        (unsigned)volumes->flags, scene.base_set ? (churn_text != NULL || slab_text != NULL
            ? ", \"off\" the same without the churn or the slab"
            : (anchor_field != NULL ? ", \"off\" the same without the anchor" :
                ", \"off\" the same without the global cap")) : "",
        anchor_text == NULL ? "" :
            (volumes->fields[1].texture != NULL ? ", two fields anchored" : ", the fog anchored"));
    if (layers > 0u) {
        printf("BENCH layers: %u on the ground, %s\n", layers, scene.layer_pair
            ? "\"on\" with BEFORE_VOLUMES and \"off\" without it, the volumes on in both"
            : (scene.layer_bits ? "with BEFORE_VOLUMES" : "without BEFORE_VOLUMES"));
    }
    /* Warm up every configuration (its pipelines and grids), then time the rounds. */
    double samples[CONFIGS][64];
    uint32_t sample_count = 0u;
    for (uint32_t round = 0u; round < rounds + 4u && round < 64u + 4u; ++round) {
        for (uint32_t step = 0u; step < CONFIGS; ++step) {
            const uint32_t config = (step + round) % CONFIGS;
            if (config >= 2u) {
                memcpy(scene.views, split_views, sizeof(split_views));
            } else {
                SDL_zero(scene.views[0].clip);
            }
            for (uint32_t warm = 0u; warm < 2u; ++warm) {
                if (!bench_frame(&scene, config)) {
                    return 1;
                }
            }
            (void)SDL_WaitForGPUIdle(scene.window->device->gpu);
            if (cost_log_mode) {
                printf("BENCH sample %s %u\n", names[config], round);
            }
            const uint64_t started = SDL_GetTicksNS();
            cpu_recording = round >= 4u;
            for (uint32_t frame = 0u; frame < frames_per_sample; ++frame) {
                if (!bench_frame(&scene, config)) {
                    return 1;
                }
            }
            cpu_recording = false;
            (void)SDL_WaitForGPUIdle(scene.window->device->gpu);
            if (cost_log_mode) {
                printf("BENCH end\n");
            }
            const double milliseconds = (double)(SDL_GetTicksNS() - started) / 1.0e6 / (double)frames_per_sample;
            if (round >= 4u) {
                samples[config][round - 4u] = milliseconds;
            }
        }
        if (round >= 4u) {
            sample_count = round - 3u;
        }
    }
    BTBHGPUSceneVolumeReport volume_report;
    (void)btbh_gpu_window_scene_volume_report(scene.window, &volume_report);
    printf("BENCH size=%ux%u render=%ux%u quality=%u set=%s grid=%ux%ux%u fallback=%u rounds=%u batch=%u%s%s\n", width,
        height, render_width, render_height, quality, set_name, volume_report.grid_width, volume_report.grid_height,
        volume_report.grid_depth, volume_report.fallback_reason, sample_count, frames_per_sample, fsr3 ? ", FSR 3" : "",
        cost_log_mode ? ", cost log (canvas presents)" : "");
    for (uint32_t config = 0u; config < CONFIGS && !cost_log_mode; ++config) {
        double sorted[64];
        memcpy(sorted, samples[config], sizeof(double) * sample_count);
        printf("BENCH %-10s median %.3f ms  p10 %.3f  p90 %.3f\n", names[config],
            percentile(sorted, sample_count, 0.5), percentile(sorted, sample_count, 0.1),
            percentile(sorted, sample_count, 0.9));
    }
    for (uint32_t pair = 0u; pair < 2u && !cost_log_mode; ++pair) {
        double differences[64];
        for (uint32_t index = 0u; index < sample_count; ++index) {
            differences[index] = samples[pair * 2u + 1u][index] - samples[pair * 2u][index];
        }
        printf("BENCH cost %-6s median %.3f ms  p10 %.3f  p90 %.3f (paired rounds)\n", pair == 0u ? "one" : "split",
            percentile(differences, sample_count, 0.5), percentile(differences, sample_count, 0.1),
            percentile(differences, sample_count, 0.9));
    }
    for (uint32_t split = 0u; split < 2u; ++split) {
        for (uint32_t reset = 0u; reset < 2u; ++reset) {
            const uint32_t count = encode_counts[split][reset];
            if (count == 0u) {
                printf("BENCH encode %-5s %-5s none\n", split != 0u ? "split" : "one", reset != 0u ? "reset" : "kept");
                continue;
            }
            printf("BENCH encode %-5s %-5s median %.4f ms  p10 %.4f  p90 %.4f  (n=%u)\n", split != 0u ? "split" : "one",
                reset != 0u ? "reset" : "kept", percentile(encode_samples[split][reset], count, 0.5),
                percentile(encode_samples[split][reset], count, 0.1),
                percentile(encode_samples[split][reset], count, 0.9), count);
        }
    }
    printf("BENCH encode first %.4f ms (history_reset %u); %u of %u \"on\" frames empty\n", first_encode,
        first_encode_reset, empty_frames, on_frames);
    if (puffs + shots > 0u || SDL_getenv("BTBH_VOLUMES_BENCH_CPU") != NULL) {
        printf("BENCH cpu (%u puffs%s, %u shots; medians, ms): config v2-sum prepare upload shadow geometry post "
            "targets volume-encode\n", puffs, puff_bits ? " with IN_VOLUMES" : "", shots);
        for (uint32_t config = 0u; config < CONFIGS; ++config) {
            printf("BENCH cpu %-10s", names[config]);
            for (uint32_t field = 0u; field < CPU_FIELDS; ++field) {
                static double column[CPU_CAPACITY];
                for (uint32_t index = 0u; index < cpu_counts[config]; ++index) {
                    column[index] = cpu_samples[config][index][field];
                }
                printf(" %.4f", cpu_counts[config] > 0u ? percentile(column, cpu_counts[config], 0.5) : 0.0);
            }
            printf(" (n=%u)\n", cpu_counts[config]);
        }
    }
    btbh_gpu_texture_destroy(scene.fog);
    if (anchor_field != NULL) {
        btbh_gpu_texture_destroy(anchor_field);
    }
    btbh_gpu_texture_destroy(scene.frame);
    btbh_gpu_custom_mesh_destroy(cube);
    free(scene.instances);
    btbh_gpu_window_destroy(scene.window);
    btbh_gpu_device_shutdown(device);
    btbh_gpu_device_destroy(device);
    return 0;
}
