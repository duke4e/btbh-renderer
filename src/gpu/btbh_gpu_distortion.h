#ifndef BTBH_GPU_DISTORTION_H
#define BTBH_GPU_DISTORTION_H

/* Screen-space distortion on the CPU (RFC 0018, since 0.18.0): the reference the shaders (production_distortion.hlsli,
   production_distortion.vert and .frag, production_hdr_composite.frag's BTBH_DISTORTION blocks; since 0.32.0
   production_distortion_lift.vert) follow, used by the renderer (a setter's checks, each view's culling, the clamps,
   the records the source pass draws, the survey of a lifted source's ground) and by the tests (the field and the
   composite against the GPU's). Header only, no SDL. */

#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_height_lift.h"

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* The BTBHGPUSceneDistortionSource.flags bits the renderer knows (BTBH_GPU_SCENE_DISTORTION_LIFT since 0.32.0). */
#define BTBH_DISTORTION_KNOWN_FLAGS \
    ((uint32_t)BTBH_GPU_SCENE_DISTORTION_FLAT | (uint32_t)BTBH_GPU_SCENE_DISTORTION_LIFT)

/* strength is in pixels of a frame this many lines high. */
#define BTBH_DISTORTION_REFERENCE_LINES 1080.0f
/* The sources' summed displacement is clamped to this many pixels of a 1080-line frame. */
#define BTBH_DISTORTION_SUM_LIMIT 64.0f
/* A PUSH source's fold clamp keeps the Jacobian of p -> p - k d(p) positive over the whole shape for every colour
   (k = 1 + BTBH_DISTORTION_CHROMA_SPLIT * chroma, red's), at this share of the limit. With the shape's projection
   locally A (singular values a >= b, render pixels per world unit) and d = m(r) along r's gradient on screen, the
   Jacobian's determinant is det(A) (1 - k m'(r) / l)(1 - k (m(r) / r) l^3 / (a b)^2) for l = a b / |A^-T r^| in [b, a]:
   one-to-one while k m' < b and k (m / r) < b^2 / a everywhere (a pull: k (-m') < b). btbh_distortion_pack takes a, b
   over the shape (perspective: its thinnest place) and m's steepest slopes (btbh_distortion_profile_slopes). */
#define BTBH_DISTORTION_FOLD_MARGIN 0.9f
/* 1 / max(u (1 - u^2)^2), at u = 1 / sqrt(5): the disc's profile peaks at 1. */
#define BTBH_DISTORTION_DISC_PEAK 3.4938562f
/* Chroma: red displaced by 1 + this * chroma, blue by 1 - this * chroma (REFRACT's dispersion). */
#define BTBH_DISTORTION_CHROMA_SPLIT 0.35f
/* The reactive mask: fully reactive at this many render pixels of displacement (REFRACT's rule). */
#define BTBH_DISTORTION_REACTIVE_PIXELS 6.0f
/* The haze's lattice repeats every this many cells (its hash takes the low 8 bits), so the drift wraps there. */
#define BTBH_DISTORTION_HAZE_PERIOD 256.0
/* Scene views: the displacement fades to nothing within this many render pixels of a view's edge. */
#define BTBH_DISTORTION_VIEW_FADE_PIXELS 8.0f
/* The sources one draw of the source pass takes (its vertex block: 128 bytes and 64 a source, under SDL's 4 KiB). */
#define BTBH_DISTORTION_SOURCES_PER_DRAW 60u

/* One source as the source pass draws it in one view: production_distortion.vert's four float4. 64 bytes. */
typedef struct BTBHDistortionRecord {
    float origin[3];       /* world: position */
    float radius;          /* world units */
    float axis_u[3];       /* the shape's plane: unit vectors in the world (a strip: along its segment, then across) */
    float span;            /* RING: its width; STRIP: its segment's length; DISC: 0 */
    float axis_v[3];
    float strength;        /* render pixels: PUSH signed and clamped at the fold, HAZE its size */
    float chroma;
    float haze_scale;      /* cells per world unit (HAZE; 0 for PUSH) */
    float haze_drift;      /* cells, wrapped to the lattice's period (HAZE; 0 for PUSH) */
    float kind;            /* shape + 3 * mode */
} BTBHDistortionRecord;

static inline float btbh_distortion_dot3(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static inline void btbh_distortion_cross3(const float a[3], const float b[3], float out[3]) {
    const float x = a[1] * b[2] - a[2] * b[1];
    const float y = a[2] * b[0] - a[0] * b[2];
    const float z = a[0] * b[1] - a[1] * b[0];
    out[0] = x;
    out[1] = y;
    out[2] = z;
}

/* Normalises v in place; false (v left as it was) when it is shorter than `shortest`. */
static inline bool btbh_distortion_normalize3(float v[3], float shortest) {
    const float length = sqrtf(btbh_distortion_dot3(v, v));
    if (!(length > shortest)) {
        return false;
    }
    v[0] /= length;
    v[1] /= length;
    v[2] /= length;
    return true;
}

/* A setter's checks of one source (btbh_gpu_window_scene_set_distortion): true, or false with `message` naming the
   source and the field. */
static inline bool btbh_distortion_source_check(
    const BTBHGPUSceneDistortionSource *source,
    uint32_t index,
    char *message,
    size_t capacity
) {
    const struct {
        const char *name;
        float value;
    } floats[] = {
        {"position[0]", source->position[0]}, {"position[1]", source->position[1]},
        {"position[2]", source->position[2]}, {"radius", source->radius}, {"end[0]", source->end[0]},
        {"end[1]", source->end[1]}, {"end[2]", source->end[2]}, {"width", source->width},
        {"strength", source->strength}, {"chroma", source->chroma}, {"haze_scale", source->haze_scale},
        {"haze_speed", source->haze_speed},
    };
    for (size_t field = 0u; field < sizeof(floats) / sizeof(floats[0]); ++field) {
        if (!isfinite(floats[field].value)) {
            (void)snprintf(message, capacity, "Distortion source %u: %s is not finite", index, floats[field].name);
            return false;
        }
    }
    const char *problem = NULL;
    if (source->shape >= (uint32_t)BTBH_GPU_SCENE_DISTORTION_SHAPE_COUNT) {
        problem = "shape is unknown";
    } else if (source->mode >= (uint32_t)BTBH_GPU_SCENE_DISTORTION_MODE_COUNT) {
        problem = "mode is unknown";
    } else if ((source->flags & ~BTBH_DISTORTION_KNOWN_FLAGS) != 0u) {
        problem = "flags has an unknown bit";
    } else if ((source->flags & (uint32_t)BTBH_GPU_SCENE_DISTORTION_LIFT) != 0u &&
               (source->flags & (uint32_t)BTBH_GPU_SCENE_DISTORTION_FLAT) == 0u) {
        problem = "flags has LIFT without FLAT (a facing shape doesn't lie on the ground)";
    } else if (source->reserved != 0u) {
        problem = "reserved is not 0";
    } else if (source->radius < 0.0f) {
        problem = "radius is below 0";
    } else if (source->width < 0.0f) {
        problem = "width is below 0";
    } else if (source->haze_scale < 0.0f) {
        problem = "haze_scale is below 0";
    } else if (source->chroma < 0.0f || source->chroma > 1.0f) {
        problem = "chroma is outside 0..1";
    } else if (source->shape != (uint32_t)BTBH_GPU_SCENE_DISTORTION_STRIP &&
               (source->end[0] != 0.0f || source->end[1] != 0.0f || source->end[2] != 0.0f)) {
        problem = "end is not 0 (a ring or a disc has none)";
    } else if (source->shape != (uint32_t)BTBH_GPU_SCENE_DISTORTION_RING && source->width != 0.0f) {
        problem = "width is not 0 (a disc or a strip has none)";
    } else if (source->mode == (uint32_t)BTBH_GPU_SCENE_DISTORTION_PUSH &&
               (source->haze_scale != 0.0f || source->haze_speed != 0.0f)) {
        problem = "haze_scale or haze_speed is not 0 (PUSH has no haze)";
    }
    if (problem != NULL) {
        (void)snprintf(message, capacity, "Distortion source %u: %s", index, problem);
        return false;
    }
    return true;
}

/* A source that draws nothing: its radius or strength 0, or a ring's width 0 (not drawn, not counted). */
static inline bool btbh_distortion_source_skipped(const BTBHGPUSceneDistortionSource *source) {
    return source->radius == 0.0f ||
        source->strength == 0.0f ||
        (source->shape == (uint32_t)BTBH_GPU_SCENE_DISTORTION_RING && source->width == 0.0f);
}

/* The shape's plane in one view (right and up: the view's camera): its origin (position), its unit axes, and span. */
static inline void btbh_distortion_axes(
    const BTBHGPUSceneDistortionSource *source,
    const float right[3],
    const float up[3],
    float axis_u[3],
    float axis_v[3],
    float *span
) {
    const bool flat = (source->flags & (uint32_t)BTBH_GPU_SCENE_DISTORTION_FLAT) != 0u;
    const float world_up[3] = {0.0f, 1.0f, 0.0f};
    float frame_u[3];
    float frame_v[3];
    if (flat) {
        /* u: the camera's right laid flat; v: across it, up the screen (the side the camera's up, or else its forward,
           points to on the ground). */
        frame_u[0] = right[0];
        frame_u[1] = 0.0f;
        frame_u[2] = right[2];
        if (!btbh_distortion_normalize3(frame_u, 1.0e-6f)) {
            frame_u[0] = 1.0f;
            frame_u[1] = 0.0f;
            frame_u[2] = 0.0f;
        }
        btbh_distortion_cross3(world_up, frame_u, frame_v);
        float toward[3] = {up[0], 0.0f, up[2]};
        if (btbh_distortion_dot3(toward, toward) < 1.0e-8f) {
            float forward[3];
            btbh_distortion_cross3(up, right, forward);
            toward[0] = forward[0];
            toward[2] = forward[2];
        }
        if (btbh_distortion_dot3(frame_v, toward) < 0.0f) {
            frame_v[0] = -frame_v[0];
            frame_v[2] = -frame_v[2];
        }
    } else {
        frame_u[0] = right[0];
        frame_u[1] = right[1];
        frame_u[2] = right[2];
        if (!btbh_distortion_normalize3(frame_u, 1.0e-12f)) {
            frame_u[0] = 1.0f;
            frame_u[1] = 0.0f;
            frame_u[2] = 0.0f;
        }
        const float along = btbh_distortion_dot3(up, frame_u);
        frame_v[0] = up[0] - along * frame_u[0];
        frame_v[1] = up[1] - along * frame_u[1];
        frame_v[2] = up[2] - along * frame_u[2];
        if (!btbh_distortion_normalize3(frame_v, 1.0e-12f)) {
            btbh_distortion_cross3(frame_u, world_up, frame_v);
            (void)btbh_distortion_normalize3(frame_v, 0.0f);
        }
    }
    memcpy(axis_u, frame_u, sizeof(frame_u));
    memcpy(axis_v, frame_v, sizeof(frame_v));
    *span = 0.0f;
    if (source->shape == (uint32_t)BTBH_GPU_SCENE_DISTORTION_RING) {
        *span = source->width;
    } else if (source->shape == (uint32_t)BTBH_GPU_SCENE_DISTORTION_STRIP) {
        float segment[3] = {
            source->end[0] - source->position[0],
            source->end[1] - source->position[1],
            source->end[2] - source->position[2],
        };
        const float length = sqrtf(btbh_distortion_dot3(segment, segment));
        if (!(length > 1.0e-6f)) {
            return;   /* a point: the frame's axes, a disc-like capsule */
        }
        segment[0] /= length;
        segment[1] /= length;
        segment[2] /= length;
        float across[3];
        if (flat) {
            btbh_distortion_cross3(world_up, segment, across);
        } else {
            float forward[3];
            btbh_distortion_cross3(up, right, forward);
            btbh_distortion_cross3(forward, segment, across);
        }
        if (!btbh_distortion_normalize3(across, 1.0e-6f)) {
            /* Along the view (or upright, flat): across in the frame's plane. */
            const float along = btbh_distortion_dot3(frame_v, segment);
            across[0] = frame_v[0] - along * segment[0];
            across[1] = frame_v[1] - along * segment[1];
            across[2] = frame_v[2] - along * segment[2];
            if (!btbh_distortion_normalize3(across, 1.0e-6f)) {
                memcpy(across, frame_u, sizeof(across));
            }
        }
        memcpy(axis_u, segment, sizeof(segment));
        memcpy(axis_v, across, sizeof(across));
        *span = length;
    }
}

/* The source's bounding sphere (world). */
static inline void btbh_distortion_bounds(const BTBHGPUSceneDistortionSource *source, float centre[3], float *radius) {
    centre[0] = source->position[0];
    centre[1] = source->position[1];
    centre[2] = source->position[2];
    if (source->shape == (uint32_t)BTBH_GPU_SCENE_DISTORTION_RING) {
        *radius = source->radius + 0.5f * source->width;
    } else if (source->shape == (uint32_t)BTBH_GPU_SCENE_DISTORTION_STRIP) {
        const float segment[3] = {
            source->end[0] - source->position[0],
            source->end[1] - source->position[1],
            source->end[2] - source->position[2],
        };
        centre[0] += 0.5f * segment[0];
        centre[1] += 0.5f * segment[1];
        centre[2] += 0.5f * segment[2];
        *radius = 0.5f * sqrtf(btbh_distortion_dot3(segment, segment)) + source->radius;
    } else {
        *radius = source->radius;
    }
}

/* Whether a sphere lies at least partly on the drawn side of a view's half (RFC 0014): clip_plane is its clip-space
   plane (btbh_gpu_scene_view_planes: a point is drawn where a x + b y + c w >= 0), a world plane through the camera;
   NULL or zero: the whole frame. */
static inline bool btbh_distortion_in_half(const float m[16], const float clip_plane[4], const float centre[3],
    float radius) {
    if (clip_plane == NULL || (clip_plane[0] == 0.0f && clip_plane[1] == 0.0f && clip_plane[2] == 0.0f)) {
        return true;
    }
    float plane[4];
    for (int column = 0; column < 4; ++column) {
        plane[column] = clip_plane[0] * m[column * 4 + 0] + clip_plane[1] * m[column * 4 + 1] +
            clip_plane[2] * m[column * 4 + 3];
    }
    const float length = sqrtf(plane[0] * plane[0] + plane[1] * plane[1] + plane[2] * plane[2]);
    const float distance = plane[0] * centre[0] + plane[1] * centre[1] + plane[2] * centre[2] + plane[3];
    return distance >= -radius * length;
}

/* Whether a sphere meets the frustum of a view-projection (column-major; clip x, y in -w..w, z in 0..w). */
static inline bool btbh_distortion_in_frustum(const float m[16], const float centre[3], float radius) {
    float rows[4][4];
    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column) {
            rows[row][column] = m[column * 4 + row];
        }
    }
    const float planes[6][4] = {
        {rows[3][0] + rows[0][0], rows[3][1] + rows[0][1], rows[3][2] + rows[0][2], rows[3][3] + rows[0][3]},
        {rows[3][0] - rows[0][0], rows[3][1] - rows[0][1], rows[3][2] - rows[0][2], rows[3][3] - rows[0][3]},
        {rows[3][0] + rows[1][0], rows[3][1] + rows[1][1], rows[3][2] + rows[1][2], rows[3][3] + rows[1][3]},
        {rows[3][0] - rows[1][0], rows[3][1] - rows[1][1], rows[3][2] - rows[1][2], rows[3][3] - rows[1][3]},
        {rows[2][0], rows[2][1], rows[2][2], rows[2][3]},
        {rows[3][0] - rows[2][0], rows[3][1] - rows[2][1], rows[3][2] - rows[2][2], rows[3][3] - rows[2][3]},
    };
    for (int plane = 0; plane < 6; ++plane) {
        const float length = sqrtf(
            planes[plane][0] * planes[plane][0] + planes[plane][1] * planes[plane][1] +
            planes[plane][2] * planes[plane][2]
        );
        const float distance = planes[plane][0] * centre[0] + planes[plane][1] * centre[1] +
            planes[plane][2] * centre[2] + planes[plane][3];
        if (distance < -radius * length) {
            return false;
        }
    }
    return true;
}

/* The plane's projection at a point: the most (a) and the fewest (b) render pixels a world unit of it spans on screen
   (A's singular values, A the derivative of the screen position by the plane's coordinates). False behind the camera. */
static inline bool btbh_distortion_plane_scales(
    const float m[16],
    const float point[3],
    const float axis_u[3],
    const float axis_v[3],
    uint32_t render_width,
    uint32_t render_height,
    float *a,
    float *b
) {
    float clip[4];
    float du[4];
    float dv[4];
    for (int row = 0; row < 4; ++row) {
        clip[row] = m[0 * 4 + row] * point[0] + m[1 * 4 + row] * point[1] + m[2 * 4 + row] * point[2] +
            m[3 * 4 + row];
        du[row] = m[0 * 4 + row] * axis_u[0] + m[1 * 4 + row] * axis_u[1] + m[2 * 4 + row] * axis_u[2];
        dv[row] = m[0 * 4 + row] * axis_v[0] + m[1 * 4 + row] * axis_v[1] + m[2 * 4 + row] * axis_v[2];
    }
    if (!(clip[3] > 1.0e-6f)) {
        return false;
    }
    const float w2 = clip[3] * clip[3];
    const float sx = 0.5f * (float)render_width / w2;
    const float sy = 0.5f * (float)render_height / w2;
    const float ux = (du[0] * clip[3] - clip[0] * du[3]) * sx;
    const float uy = (du[1] * clip[3] - clip[1] * du[3]) * sy;
    const float vx = (dv[0] * clip[3] - clip[0] * dv[3]) * sx;
    const float vy = (dv[1] * clip[3] - clip[1] * dv[3]) * sy;
    const float p = ux * ux + uy * uy;
    const float q = vx * vx + vy * vy;
    const float c = ux * vx + uy * vy;
    const float spread = sqrtf((p - q) * (p - q) + 4.0f * c * c);
    *a = sqrtf(0.5f * (p + q + spread));
    *b = *a > 0.0f ? fabsf(ux * vy - uy * vx) / *a : 0.0f;
    return *b > 0.0f;
}

/* A PUSH profile's steepest slopes, per world unit of r: the most m'(r) / strength rises (rise) and falls (fall), and the
   largest m(r) / (r strength) (ratio). A disc's and a strip's are 3.4939 / radius, 2.7951 / radius and 3.4939 / radius
   (at the centre and at u = 0.775); a ring's are sampled over its band (1.5396 / (width / 2) each way for a ring whose
   radius is past its width, more by its centre for a newborn one). */
static inline void btbh_distortion_profile_slopes(
    const BTBHGPUSceneDistortionSource *source,
    float *rise,
    float *fall,
    float *ratio
) {
    if (source->shape != (uint32_t)BTBH_GPU_SCENE_DISTORTION_RING) {
        *rise = BTBH_DISTORTION_DISC_PEAK / source->radius;
        *fall = 0.8f * BTBH_DISTORTION_DISC_PEAK / source->radius;
        *ratio = BTBH_DISTORTION_DISC_PEAK / source->radius;
        return;
    }
    const float half = 0.5f * source->width;
    const float inner = source->radius > half ? source->radius - half : 0.0f;
    const float outer = source->radius + half;
    *rise = 0.0f;
    *fall = 0.0f;
    *ratio = 0.0f;
    for (int sample = 0; sample < 64; ++sample) {
        const float r = inner + ((float)sample + 0.5f) / 64.0f * (outer - inner);
        const float x = (r - source->radius) / half;
        const float band = (1.0f - x * x) * (1.0f - x * x);
        const float band_slope = -4.0f * x * (1.0f - x * x) / half;
        float slope;
        float per_r;
        if (r < half) {
            slope = band / half + (r / half) * band_slope;
            per_r = band / half;
        } else {
            slope = band_slope;
            per_r = band / r;
        }
        *rise = slope > *rise ? slope : *rise;
        *fall = -slope > *fall ? -slope : *fall;
        *ratio = per_r > *ratio ? per_r : *ratio;
    }
}

/* One source's record in one view, or false where it draws nothing there: skipped, outside the view's frustum or its
   half (clip_plane, NULL or zero for the whole frame), or a PUSH source whose centre is behind the camera.
   view_projection: the matrix the view's geometry is drawn with; right, up: its camera's; time_seconds: the setter's
   clock. */
static inline bool btbh_distortion_pack(
    const BTBHGPUSceneDistortionSource *source,
    const float view_projection[16],
    const float clip_plane[4],
    const float right[3],
    const float up[3],
    uint32_t render_width,
    uint32_t render_height,
    double time_seconds,
    BTBHDistortionRecord *record
) {
    memset(record, 0, sizeof(*record));
    if (btbh_distortion_source_skipped(source)) {
        return false;
    }
    float centre[3];
    float bound = 0.0f;
    btbh_distortion_bounds(source, centre, &bound);
    if (!btbh_distortion_in_frustum(view_projection, centre, bound) ||
        !btbh_distortion_in_half(view_projection, clip_plane, centre, bound)) {
        return false;
    }
    btbh_distortion_axes(source, right, up, record->axis_u, record->axis_v, &record->span);
    memcpy(record->origin, source->position, sizeof(record->origin));
    record->radius = source->radius;
    float strength = source->strength * (float)render_height / BTBH_DISTORTION_REFERENCE_LINES;
    if (source->mode == (uint32_t)BTBH_GPU_SCENE_DISTORTION_PUSH) {
        /* The fold clamp (BTBH_DISTORTION_FOLD_MARGIN): the projection's scales at the shape's centre and over its
           quad's corners and edges (perspective makes the far side thinner), behind the camera skipped. */
        float scale_a = 0.0f;
        float scale_b = 0.0f;
        if (!btbh_distortion_plane_scales(view_projection, centre, record->axis_u, record->axis_v, render_width,
                render_height, &scale_a, &scale_b)) {
            return false;   /* its centre behind the camera */
        }
        float thinnest = scale_b;
        float tangential = scale_b * scale_b / scale_a;
        const float extent = source->shape == (uint32_t)BTBH_GPU_SCENE_DISTORTION_RING
            ? source->radius + 0.5f * source->width
            : source->radius;
        const float low[2] = {-extent, -extent};
        const float high[2] = {
            (source->shape == (uint32_t)BTBH_GPU_SCENE_DISTORTION_STRIP ? record->span : 0.0f) + extent, extent,
        };
        for (int row = 0; row < 3; ++row) {
            for (int column = 0; column < 3; ++column) {
                const float u = low[0] + 0.5f * (float)column * (high[0] - low[0]);
                const float v = low[1] + 0.5f * (float)row * (high[1] - low[1]);
                const float point[3] = {
                    source->position[0] + record->axis_u[0] * u + record->axis_v[0] * v,
                    source->position[1] + record->axis_u[1] * u + record->axis_v[1] * v,
                    source->position[2] + record->axis_u[2] * u + record->axis_v[2] * v,
                };
                float a = 0.0f;
                float b = 0.0f;
                if (!btbh_distortion_plane_scales(view_projection, point, record->axis_u, record->axis_v, render_width,
                        render_height, &a, &b)) {
                    continue;
                }
                thinnest = b < thinnest ? b : thinnest;
                tangential = b * b / a < tangential ? b * b / a : tangential;
            }
        }
        float rise = 0.0f;
        float fall = 0.0f;
        float ratio = 0.0f;
        btbh_distortion_profile_slopes(source, &rise, &fall, &ratio);
        const float k = 1.0f + BTBH_DISTORTION_CHROMA_SPLIT * source->chroma;
        if (strength > 0.0f) {
            const float by_rise = thinnest / (k * rise);
            const float by_ratio = tangential / (k * ratio);
            const float limit = BTBH_DISTORTION_FOLD_MARGIN * (by_rise < by_ratio ? by_rise : by_ratio);
            strength = strength > limit ? limit : strength;
        } else {
            const float limit = BTBH_DISTORTION_FOLD_MARGIN * thinnest / (k * fall);
            strength = strength < -limit ? -limit : strength;
        }
    } else {
        strength = fabsf(strength);
        record->haze_scale = source->haze_scale > 0.0f ? source->haze_scale : 1.0f;
        double drift = fmod(time_seconds * (double)source->haze_speed, BTBH_DISTORTION_HAZE_PERIOD);
        if (drift < 0.0) {
            drift += BTBH_DISTORTION_HAZE_PERIOD;
        }
        record->haze_drift = (float)drift;
    }
    record->strength = strength;
    record->chroma = source->chroma;
    record->kind = (float)(source->shape + 3u * source->mode);
    return true;
}

/* The haze's lattice: an integer hash of a cell (its coordinates' low 8 bits) and a seed (production_distortion.hlsli's
   distortion_hash). */
static inline uint32_t btbh_distortion_hash(int32_t x, int32_t y, uint32_t seed) {
    uint32_t h = ((uint32_t)x & 255u) * 0x8DA6B343u ^ ((uint32_t)y & 255u) * 0xD8163841u ^ seed * 0xCB1AB31Fu;
    h ^= h >> 16;
    h *= 0x7FEB352Du;
    h ^= h >> 15;
    h *= 0x846CA68Bu;
    h ^= h >> 16;
    return h;
}

static inline float btbh_distortion_lattice(int32_t x, int32_t y, uint32_t seed) {
    return (float)(btbh_distortion_hash(x, y, seed) & 0xFFFFu) * (2.0f / 65535.0f) - 1.0f;
}

/* Value noise in -1..1 with a smoothstep between the lattice's values. */
static inline float btbh_distortion_value_noise(float x, float y, uint32_t seed) {
    const float fx = floorf(x);
    const float fy = floorf(y);
    const int32_t ix = (int32_t)fx;
    const int32_t iy = (int32_t)fy;
    const float tx = x - fx;
    const float ty = y - fy;
    const float wx = tx * tx * (3.0f - 2.0f * tx);
    const float wy = ty * ty * (3.0f - 2.0f * ty);
    const float a = btbh_distortion_lattice(ix, iy, seed);
    const float b = btbh_distortion_lattice(ix + 1, iy, seed);
    const float c = btbh_distortion_lattice(ix, iy + 1, seed);
    const float d = btbh_distortion_lattice(ix + 1, iy + 1, seed);
    const float top = a + (b - a) * wx;
    const float bottom = c + (d - c) * wx;
    return top + (bottom - top) * wy;
}

/* The haze's two noises at a point of the shape's plane (cells): the first octave drifts `drift` cells along the
   shape's v (a strip: its u), the second, at twice the frequency and turned by half a radian, three cells for each of
   the first's (so both repeat when the drift wraps at the lattice's period). */
static inline void btbh_distortion_haze_noise(float hx, float hy, float drift, bool along_u, float out[2]) {
    const float c = 0.87758256f;
    const float s = 0.47942554f;
    const float x1 = along_u ? hx - drift : hx;
    const float y1 = along_u ? hy : hy - drift;
    const float rx = 2.0f * (c * hx - s * hy);
    const float ry = 2.0f * (s * hx + c * hy);
    const float x2 = along_u ? rx - 3.0f * drift : rx;
    const float y2 = along_u ? ry : ry - 3.0f * drift;
    out[0] = (btbh_distortion_value_noise(x1, y1, 0u) + 0.5f * btbh_distortion_value_noise(x2, y2, 1u)) / 1.5f;
    out[1] = (btbh_distortion_value_noise(x1, y1, 2u) + 0.5f * btbh_distortion_value_noise(x2, y2, 3u)) / 1.5f;
}

/* A source's displacement at a point of its plane (production_distortion.frag): local, the point (world units from
   origin along axis_u and axis_v); dl_dx and dl_dy, local's change across one field pixel right and down. out: the
   displacement in render pixels (x right, y down: the pixel shows the scene that far back), its length times chroma,
   its length. */
static inline void btbh_distortion_displacement(
    const BTBHDistortionRecord *record,
    const float local[2],
    const float dl_dx[2],
    const float dl_dy[2],
    float out[4]
) {
    out[0] = 0.0f;
    out[1] = 0.0f;
    out[2] = 0.0f;
    out[3] = 0.0f;
    const uint32_t kind = (uint32_t)(record->kind + 0.5f);
    const uint32_t shape = kind % 3u;
    const uint32_t mode = kind / 3u;
    float q[2] = {local[0], local[1]};
    if (shape == (uint32_t)BTBH_GPU_SCENE_DISTORTION_STRIP) {
        const float along = local[0] < 0.0f ? 0.0f : (local[0] > record->span ? record->span : local[0]);
        q[0] -= along;
    }
    const float r = sqrtf(q[0] * q[0] + q[1] * q[1]);
    float push = 0.0f;
    float envelope = 0.0f;
    if (shape == (uint32_t)BTBH_GPU_SCENE_DISTORTION_RING) {
        const float half = 0.5f * record->span;
        const float x = (r - record->radius) / half;
        if (!(fabsf(x) < 1.0f)) {
            return;
        }
        const float band = (1.0f - x * x) * (1.0f - x * x);
        const float ramp = r / half < 1.0f ? r / half : 1.0f;
        push = band * ramp;
        envelope = push;
    } else {
        const float u = r / record->radius;
        if (!(u < 1.0f)) {
            return;
        }
        const float edge = (1.0f - u * u) * (1.0f - u * u);
        push = BTBH_DISTORTION_DISC_PEAK * u * edge;
        envelope = edge;
    }
    float d[2];
    if (mode == (uint32_t)BTBH_GPU_SCENE_DISTORTION_PUSH) {
        if (!(r > 1.0e-12f)) {
            return;
        }
        const float gx = (q[0] * dl_dx[0] + q[1] * dl_dx[1]) / r;
        const float gy = (q[0] * dl_dy[0] + q[1] * dl_dy[1]) / r;
        const float length = sqrtf(gx * gx + gy * gy);
        if (!(length > 1.0e-20f)) {
            return;
        }
        const float magnitude = record->strength * push / length;
        d[0] = gx * magnitude;
        d[1] = gy * magnitude;
    } else {
        float noise[2];
        btbh_distortion_haze_noise(
            local[0] * record->haze_scale,
            local[1] * record->haze_scale,
            record->haze_drift,
            shape == (uint32_t)BTBH_GPU_SCENE_DISTORTION_STRIP,
            noise
        );
        const float magnitude = record->strength * envelope;
        d[0] = magnitude * noise[0];
        d[1] = -magnitude * noise[1];
    }
    const float length = sqrtf(d[0] * d[0] + d[1] * d[1]);
    out[0] = d[0];
    out[1] = d[1];
    out[2] = record->chroma * length;
    out[3] = length;
}

/* Where a pixel of the field (x, y: its continuous coordinates, a texel's centre at +0.5; y down) sees the record's
   plane, in its local coordinates; false when the ray misses it. inverse_view_projection: the view's. */
static inline bool btbh_distortion_local_at(
    const BTBHDistortionRecord *record,
    const float inverse_view_projection[16],
    uint32_t field_width,
    uint32_t field_height,
    float x,
    float y,
    float local[2]
) {
    const float ndc_x = 2.0f * x / (float)field_width - 1.0f;
    const float ndc_y = 1.0f - 2.0f * y / (float)field_height;
    float points[2][3];
    for (int which = 0; which < 2; ++which) {
        const float depth = which == 0 ? 0.0f : 0.5f;
        float h[4];
        for (int row = 0; row < 4; ++row) {
            h[row] = inverse_view_projection[0 * 4 + row] * ndc_x + inverse_view_projection[1 * 4 + row] * ndc_y +
                inverse_view_projection[2 * 4 + row] * depth + inverse_view_projection[3 * 4 + row];
        }
        if (h[3] == 0.0f) {
            return false;
        }
        points[which][0] = h[0] / h[3];
        points[which][1] = h[1] / h[3];
        points[which][2] = h[2] / h[3];
    }
    float normal[3];
    btbh_distortion_cross3(record->axis_u, record->axis_v, normal);
    const float direction[3] = {
        points[1][0] - points[0][0], points[1][1] - points[0][1], points[1][2] - points[0][2],
    };
    const float facing = btbh_distortion_dot3(normal, direction);
    if (fabsf(facing) < 1.0e-12f) {
        return false;
    }
    const float to_origin[3] = {
        record->origin[0] - points[0][0], record->origin[1] - points[0][1], record->origin[2] - points[0][2],
    };
    const float t = btbh_distortion_dot3(normal, to_origin) / facing;
    const float hit[3] = {
        points[0][0] + t * direction[0] - record->origin[0],
        points[0][1] + t * direction[1] - record->origin[1],
        points[0][2] + t * direction[2] - record->origin[2],
    };
    local[0] = btbh_distortion_dot3(hit, record->axis_u);
    local[1] = btbh_distortion_dot3(hit, record->axis_v);
    return true;
}

/* The field one record writes at a field pixel (as btbh_distortion_local_at), its derivatives by central differences
   across one pixel. */
static inline void btbh_distortion_field_at(
    const BTBHDistortionRecord *record,
    const float inverse_view_projection[16],
    uint32_t field_width,
    uint32_t field_height,
    float x,
    float y,
    float out[4]
) {
    float centre[2];
    float left[2];
    float right[2];
    float above[2];
    float below[2];
    out[0] = 0.0f;
    out[1] = 0.0f;
    out[2] = 0.0f;
    out[3] = 0.0f;
    if (!btbh_distortion_local_at(record, inverse_view_projection, field_width, field_height, x, y, centre) ||
        !btbh_distortion_local_at(record, inverse_view_projection, field_width, field_height, x - 0.5f, y, left) ||
        !btbh_distortion_local_at(record, inverse_view_projection, field_width, field_height, x + 0.5f, y, right) ||
        !btbh_distortion_local_at(record, inverse_view_projection, field_width, field_height, x, y - 0.5f, above) ||
        !btbh_distortion_local_at(record, inverse_view_projection, field_width, field_height, x, y + 0.5f, below)) {
        return;
    }
    const float dl_dx[2] = {right[0] - left[0], right[1] - left[1]};
    const float dl_dy[2] = {below[0] - above[0], below[1] - above[1]};
    btbh_distortion_displacement(record, centre, dl_dx, dl_dy, out);
}

/* The composite's view rules (scene views): uv_plane is the view's half in UV units (yzw, as
   btbh_gpu_scene_view_planes gives it; all zero with one view). The fade of the displacement at uv by the view's
   edge, and a displaced read moved back to the reflections' margin inside it. */
static inline float btbh_distortion_view_fade(const float uv_plane[4], float u, float v, float inverse_width,
    float inverse_height) {
    if (uv_plane[1] == 0.0f && uv_plane[2] == 0.0f) {
        return 1.0f;
    }
    const float nx = uv_plane[1] * inverse_width;
    const float ny = uv_plane[2] * inverse_height;
    float scale = sqrtf(nx * nx + ny * ny);
    scale = scale > 1.0e-30f ? scale : 1.0e-30f;
    const float line_pixels = (uv_plane[1] * u + uv_plane[2] * v + uv_plane[3]) / scale;
    const float margin = 0.5f + 2.0f * (fabsf(nx) + fabsf(ny)) / scale;
    const float fade = (line_pixels - margin) / (BTBH_DISTORTION_VIEW_FADE_PIXELS - margin);
    return fade < 0.0f ? 0.0f : (fade > 1.0f ? 1.0f : fade);
}

static inline void btbh_distortion_view_clamp(const float uv_plane[4], float inverse_width, float inverse_height,
    float uv[2]) {
    if (uv_plane[1] == 0.0f && uv_plane[2] == 0.0f) {
        return;
    }
    const float nx = uv_plane[1] * inverse_width;
    const float ny = uv_plane[2] * inverse_height;
    float scale = sqrtf(nx * nx + ny * ny);
    scale = scale > 1.0e-30f ? scale : 1.0e-30f;
    const float line_pixels = (uv_plane[1] * uv[0] + uv_plane[2] * uv[1] + uv_plane[3]) / scale;
    const float margin = 0.5f + (fabsf(nx) + fabsf(ny)) / scale;
    if (line_pixels < margin) {
        const float push = margin - line_pixels;
        uv[0] += push * (nx / scale) * inverse_width;
        uv[1] += push * (ny / scale) * inverse_height;
    }
}

/* ---- Sources on the height lift (RFC 0018 phase 2, since 0.32.0) ---- */

/* A source with BTBH_GPU_SCENE_DISTORTION_LIFT on uneven ground is drawn as a grid of this many cells each way over its
   quad (production_distortion_lift.vert's DISTORTION_LIFT_GRID), each vertex lifted at its own x and z. */
#define BTBH_DISTORTION_LIFT_GRID 16u
/* The most heightfield samples the survey of one source reads (btbh_distortion_lift_survey); past it the source is
   drawn on the grid, bounded by the heightfield's lowest and highest sample. */
#define BTBH_DISTORTION_LIFT_SURVEY_LIMIT 4096u
/* The most points of a shape where the fold clamp of a source on the grid takes the lifted surface's projection
   (btbh_distortion_lift_clamp_points). */
#define BTBH_DISTORTION_LIFT_CLAMP_POINTS 33u

/* The window's distortion lift as the CPU reads it (btbh_distortion_lift_of): a BTBHGPUSceneHeightLift whose checks
   passed, with a heightfield, and that heightfield's CPU heights (width x height, row by row along u) and its lowest
   and highest sample as the GPU holds them (halves: BTBHGPUTexture's height_low and height_high). */
typedef struct BTBHDistortionLift {
    const float *heights;
    uint32_t width;
    uint32_t height;
    float world_to_uv[4];
    float scale;          /* height_scale, 0 taken as 1 */
    float offset;         /* height_offset */
    float sample_low;
    float sample_high;
} BTBHDistortionLift;

static inline void btbh_distortion_lift_of(
    const BTBHGPUSceneHeightLift *lift,
    const float *heights,
    uint32_t width,
    uint32_t height,
    float sample_low,
    float sample_high,
    BTBHDistortionLift *out
) {
    out->heights = heights;
    out->width = width;
    out->height = height;
    memcpy(out->world_to_uv, lift->world_to_uv, sizeof(out->world_to_uv));
    out->scale = lift->height_scale == 0.0f ? 1.0f : lift->height_scale;
    out->offset = lift->height_offset;
    out->sample_low = sample_low;
    out->sample_high = sample_high;
}

/* A height as the GPU holds it: rounded to a half. */
static inline float btbh_distortion_lift_half(float value) {
    return btbh_gpu_height_lift_from_half(btbh_gpu_height_lift_half(value));
}

/* The lift at a flat world (x, z): scale * h + offset, h read bilinearly with clamped edges (sample (i, j) at the texel
   centre ((i + 0.5) / width, (j + 0.5) / height)) from the samples as the GPU holds them (`rounded`: halves) or as
   given. production_distortion_lift.vert's read, without the GPU's fixed-point filter weights. */
static inline float btbh_distortion_lift_at(const BTBHDistortionLift *lift, float x, float z, bool rounded) {
    const float max_i = (float)(lift->width - 1u);
    const float max_j = (float)(lift->height - 1u);
    /* (Far off the field its edges carry on: clamped first, so that the floor of a huge coordinate stays in range.) */
    const float sx = fminf(fmaxf((x * lift->world_to_uv[0] + lift->world_to_uv[2]) * (float)lift->width - 0.5f, -1.0f),
        max_i + 1.0f);
    const float sy = fminf(fmaxf((z * lift->world_to_uv[1] + lift->world_to_uv[3]) * (float)lift->height - 0.5f,
        -1.0f), max_j + 1.0f);
    const float fx = floorf(sx);
    const float fy = floorf(sy);
    const float tx = sx - fx;
    const float ty = sy - fy;
    const size_t i0 = (size_t)fminf(fmaxf(fx, 0.0f), max_i);
    const size_t i1 = (size_t)fminf(fmaxf(fx + 1.0f, 0.0f), max_i);
    const size_t j0 = (size_t)fminf(fmaxf(fy, 0.0f), max_j);
    const size_t j1 = (size_t)fminf(fmaxf(fy + 1.0f, 0.0f), max_j);
    float a = lift->heights[j0 * lift->width + i0];
    float b = lift->heights[j0 * lift->width + i1];
    float d = lift->heights[j1 * lift->width + i0];
    float e = lift->heights[j1 * lift->width + i1];
    if (rounded) {
        a = btbh_distortion_lift_half(a);
        b = btbh_distortion_lift_half(b);
        d = btbh_distortion_lift_half(d);
        e = btbh_distortion_lift_half(e);
    }
    const float top = a + (b - a) * tx;
    const float bottom = d + (e - d) * tx;
    return (top + (bottom - top) * ty) * lift->scale + lift->offset;
}

/* The x-z box where a source can displace: a ring's or a disc's square of radius (+ width / 2) about position, a
   strip's box about its segment widened by its radius. box: x low, z low, x high, z high. */
static inline void btbh_distortion_footprint(const BTBHGPUSceneDistortionSource *source, float box[4]) {
    const float reach = source->shape == (uint32_t)BTBH_GPU_SCENE_DISTORTION_RING
        ? source->radius + 0.5f * source->width
        : source->radius;
    float x0 = source->position[0];
    float x1 = source->position[0];
    float z0 = source->position[2];
    float z1 = source->position[2];
    if (source->shape == (uint32_t)BTBH_GPU_SCENE_DISTORTION_STRIP) {
        x0 = fminf(x0, source->end[0]);
        x1 = fmaxf(x1, source->end[0]);
        z0 = fminf(z0, source->end[2]);
        z1 = fmaxf(z1, source->end[2]);
    }
    box[0] = x0 - reach;
    box[1] = z0 - reach;
    box[2] = x1 + reach;
    box[3] = z1 + reach;
}

/* How a source is drawn on the lift in a frame (btbh_distortion_lift_survey). */
enum {
    /* Without BTBH_GPU_SCENE_DISTORTION_LIFT, or without a lift: as without the flag. */
    BTBH_DISTORTION_LIFT_NONE = 0,
    /* Every sample under its footprint the same (level ground): as without the flag, raised by the lift there. */
    BTBH_DISTORTION_LIFT_LEVEL = 1,
    /* Uneven ground: on the grid (production_distortion_lift.vert, btbh_distortion_pack_lifted). */
    BTBH_DISTORTION_LIFT_UNEVEN = 2
};

/* A source's survey: its form; the lift on its level ground (LEVEL); the lowest and highest lift under its footprint
   (UNEVEN: the heightfield's lowest and highest past BTBH_DISTORTION_LIFT_SURVEY_LIMIT samples; LEVEL: level). */
typedef struct BTBHDistortionSurvey {
    uint32_t form;
    float level;
    float low;
    float high;
} BTBHDistortionSurvey;

/* The samples a bilinear read takes over texture coordinates low..high along one axis of `count` samples: floor(s)
   and the next for s = coordinate * count - 0.5, one more each way for the GPU's filter's rounding, clamped to the
   field. */
static inline void btbh_distortion_lift_span(float low, float high, uint32_t count, uint32_t *first, uint32_t *last) {
    const float top = (float)(count - 1u);
    const float a = floorf(fminf(fmaxf(low * (float)count - 0.5f, -4.0f), top + 4.0f)) - 1.0f;
    const float b = floorf(fminf(fmaxf(high * (float)count - 0.5f, -4.0f), top + 4.0f)) + 2.0f;
    *first = (uint32_t)fminf(fmaxf(a, 0.0f), top);
    *last = (uint32_t)fminf(fmaxf(b, 0.0f), top);
}

/* A source's survey for a frame: NONE without the flag or without a lift (NULL); else the samples a bilinear read takes
   under its footprint (btbh_distortion_footprint), up to BTBH_DISTORTION_LIFT_SURVEY_LIMIT of them, as halves: LEVEL
   where they are all the same, UNEVEN otherwise (or past the limit). */
static inline void btbh_distortion_lift_survey(
    const BTBHGPUSceneDistortionSource *source,
    const BTBHDistortionLift *lift,
    BTBHDistortionSurvey *survey
) {
    memset(survey, 0, sizeof(*survey));
    if (lift == NULL || (source->flags & (uint32_t)BTBH_GPU_SCENE_DISTORTION_LIFT) == 0u) {
        return;
    }
    float box[4];
    btbh_distortion_footprint(source, box);
    const float u0 = box[0] * lift->world_to_uv[0] + lift->world_to_uv[2];
    const float u1 = box[2] * lift->world_to_uv[0] + lift->world_to_uv[2];
    const float v0 = box[1] * lift->world_to_uv[1] + lift->world_to_uv[3];
    const float v1 = box[3] * lift->world_to_uv[1] + lift->world_to_uv[3];
    uint32_t i0 = 0u;
    uint32_t i1 = 0u;
    uint32_t j0 = 0u;
    uint32_t j1 = 0u;
    btbh_distortion_lift_span(fminf(u0, u1), fmaxf(u0, u1), lift->width, &i0, &i1);
    btbh_distortion_lift_span(fminf(v0, v1), fmaxf(v0, v1), lift->height, &j0, &j1);
    float lowest = lift->sample_low;
    float highest = lift->sample_high;
    if ((uint64_t)(i1 - i0 + 1u) * (uint64_t)(j1 - j0 + 1u) <= (uint64_t)BTBH_DISTORTION_LIFT_SURVEY_LIMIT) {
        float low = lift->heights[(size_t)j0 * lift->width + i0];
        float high = low;
        for (uint32_t j = j0; j <= j1; ++j) {
            const float *row = &lift->heights[(size_t)j * lift->width];
            for (uint32_t i = i0; i <= i1; ++i) {
                low = fminf(low, row[i]);
                high = fmaxf(high, row[i]);
            }
        }
        /* (Rounding to halves keeps the order: every sample's half lies between these two.) */
        lowest = btbh_distortion_lift_half(low);
        highest = btbh_distortion_lift_half(high);
        if (lowest == highest) {
            survey->form = BTBH_DISTORTION_LIFT_LEVEL;
            survey->level = lowest * lift->scale + lift->offset;
            survey->low = survey->level;
            survey->high = survey->level;
            return;
        }
    }
    const float a = lowest * lift->scale + lift->offset;
    const float b = highest * lift->scale + lift->offset;
    survey->form = BTBH_DISTORTION_LIFT_UNEVEN;
    survey->low = fminf(a, b);
    survey->high = fmaxf(a, b);
}

/* The source as it is drawn where its survey found level ground: position[1] (and a strip's end[1]) raised by the lift
   there. Any other survey, or a lift of 0, leaves it as it is, to the bit. */
static inline void btbh_distortion_lift_place(BTBHGPUSceneDistortionSource *source,
    const BTBHDistortionSurvey *survey) {
    if (survey->form != BTBH_DISTORTION_LIFT_LEVEL || survey->level == 0.0f) {
        return;
    }
    source->position[1] += survey->level;
    if (source->shape == (uint32_t)BTBH_GPU_SCENE_DISTORTION_STRIP) {
        source->end[1] += survey->level;
    }
}

/* The lifted surface's projection at a point of the shape's plane (btbh_distortion_plane_scales's a and b): the point
   raised by the lift at its x and z, the plane's axes tilted by the lift's slope there (central differences across a
   sample, the samples as given). False behind the camera. */
static inline bool btbh_distortion_lift_scales(
    const float m[16],
    const BTBHDistortionLift *lift,
    const float point[3],
    const float axis_u[3],
    const float axis_v[3],
    uint32_t render_width,
    uint32_t render_height,
    float *a,
    float *b
) {
    const float step_x = 0.5f / fabsf(lift->world_to_uv[0] * (float)lift->width);
    const float step_z = 0.5f / fabsf(lift->world_to_uv[1] * (float)lift->height);
    const float slope_x = (btbh_distortion_lift_at(lift, point[0] + step_x, point[2], false) -
        btbh_distortion_lift_at(lift, point[0] - step_x, point[2], false)) / (2.0f * step_x);
    const float slope_z = (btbh_distortion_lift_at(lift, point[0], point[2] + step_z, false) -
        btbh_distortion_lift_at(lift, point[0], point[2] - step_z, false)) / (2.0f * step_z);
    const float lifted[3] = {
        point[0], point[1] + btbh_distortion_lift_at(lift, point[0], point[2], false), point[2],
    };
    const float tilted_u[3] = {
        axis_u[0], axis_u[1] + slope_x * axis_u[0] + slope_z * axis_u[2], axis_u[2],
    };
    const float tilted_v[3] = {
        axis_v[0], axis_v[1] + slope_x * axis_v[0] + slope_z * axis_v[2], axis_v[2],
    };
    return btbh_distortion_plane_scales(m, lifted, tilted_u, tilted_v, render_width, render_height, a, b);
}

/* The points of a shape's plane (local coordinates) where its profile is steep, so where a fold would begin: a ring's
   band at radius -+ width / 4 (where it is steepest), a disc's centre and 0.45 and 0.9 of its radius, each in 16
   directions; a strip's segment at 9 places, on it and 0.45 of its radius either side, and its caps 0.45 of its radius
   past its ends. span: the record's (a strip's length). Returns the count, at most BTBH_DISTORTION_LIFT_CLAMP_POINTS.
   (The lifted surface's slope varies over the shape, so the clamp takes it where it matters, not over the quad's
   corners, which a ring or a disc doesn't reach.) */
static inline uint32_t btbh_distortion_lift_clamp_points(const BTBHGPUSceneDistortionSource *source, float span,
    float points[BTBH_DISTORTION_LIFT_CLAMP_POINTS][2]) {
    uint32_t count = 0u;
    if (source->shape == (uint32_t)BTBH_GPU_SCENE_DISTORTION_STRIP) {
        const float across = 0.45f * source->radius;
        for (int along = 0; along < 9; ++along) {
            for (int side = -1; side <= 1; ++side) {
                points[count][0] = span * (float)along / 8.0f;
                points[count][1] = (float)side * across;
                count += 1u;
            }
        }
        points[count][0] = -across;
        points[count][1] = 0.0f;
        points[count + 1u][0] = span + across;
        points[count + 1u][1] = 0.0f;
        return count + 2u;
    }
    float radii[2];
    if (source->shape == (uint32_t)BTBH_GPU_SCENE_DISTORTION_RING) {
        radii[0] = fmaxf(source->radius - 0.25f * source->width, 0.0f);
        radii[1] = source->radius + 0.25f * source->width;
    } else {
        radii[0] = 0.45f * source->radius;
        radii[1] = 0.9f * source->radius;
        points[count][0] = 0.0f;
        points[count][1] = 0.0f;
        count += 1u;
    }
    for (int direction = 0; direction < 16; ++direction) {
        const float angle = (float)direction * (6.2831853f / 16.0f);
        const float c = cosf(angle);
        const float s = sinf(angle);
        for (int which = 0; which < 2; ++which) {
            points[count][0] = radii[which] * c;
            points[count][1] = radii[which] * s;
            count += 1u;
        }
    }
    return count;
}

/* A record's quad in its plane, as production_distortion.vert and _lift.vert lay it: low and high corners. */
static inline void btbh_distortion_quad(const BTBHDistortionRecord *record, float low[2], float high[2]) {
    const uint32_t shape = (uint32_t)(record->kind + 0.5f) % 3u;
    const float extent = shape == (uint32_t)BTBH_GPU_SCENE_DISTORTION_RING
        ? record->radius + 0.5f * record->span
        : record->radius;
    low[0] = -extent;
    low[1] = -extent;
    high[0] = (shape == (uint32_t)BTBH_GPU_SCENE_DISTORTION_STRIP ? record->span : 0.0f) + extent;
    high[1] = extent;
}

/* The projection at a world point of two world directions (btbh_distortion_plane_scales's): its largest singular
   value a (render pixels a unit) and its signed determinant (a * b, b the smallest, its sign the orientation on
   screen). False behind the camera. */
static inline bool btbh_distortion_projection(
    const float m[16],
    const float point[3],
    const float axis_u[3],
    const float axis_v[3],
    uint32_t render_width,
    uint32_t render_height,
    float *a,
    float *det
) {
    float clip[4];
    float du[4];
    float dv[4];
    for (int row = 0; row < 4; ++row) {
        clip[row] = m[0 * 4 + row] * point[0] + m[1 * 4 + row] * point[1] + m[2 * 4 + row] * point[2] +
            m[3 * 4 + row];
        du[row] = m[0 * 4 + row] * axis_u[0] + m[1 * 4 + row] * axis_u[1] + m[2 * 4 + row] * axis_u[2];
        dv[row] = m[0 * 4 + row] * axis_v[0] + m[1 * 4 + row] * axis_v[1] + m[2 * 4 + row] * axis_v[2];
    }
    if (!(clip[3] > 1.0e-6f)) {
        return false;
    }
    const float w2 = clip[3] * clip[3];
    const float sx = 0.5f * (float)render_width / w2;
    const float sy = 0.5f * (float)render_height / w2;
    const float ux = (du[0] * clip[3] - clip[0] * du[3]) * sx;
    const float uy = (du[1] * clip[3] - clip[1] * du[3]) * sy;
    const float vx = (dv[0] * clip[3] - clip[0] * dv[3]) * sx;
    const float vy = (dv[1] * clip[3] - clip[1] * dv[3]) * sy;
    const float p = ux * ux + uy * uy;
    const float q = vx * vx + vy * vy;
    const float c = ux * vx + uy * vy;
    const float spread = sqrtf((p - q) * (p - q) + 4.0f * c * c);
    *a = sqrtf(0.5f * (p + q + spread));
    *det = ux * vy - uy * vx;
    return true;
}

/* A point of a shape's plane (local u, v) against its support, the band where its profile has a slope (a ring's
   radius -+ width / 2, a disc's or a strip's radius): whether a region `reach` round it (local units) meets the
   band. */
static inline bool btbh_distortion_lift_in_band(const BTBHDistortionRecord *record, float u, float v, float reach) {
    const uint32_t shape = (uint32_t)(record->kind + 0.5f) % 3u;
    float q = u;
    if (shape == (uint32_t)BTBH_GPU_SCENE_DISTORTION_STRIP) {
        q -= u < 0.0f ? 0.0f : (u > record->span ? record->span : u);
    }
    const float r = sqrtf(q * q + v * v);
    const float inner = shape == (uint32_t)BTBH_GPU_SCENE_DISTORTION_RING
        ? fmaxf(record->radius - 0.5f * record->span, 0.0f)
        : 0.0f;
    const float outer = shape == (uint32_t)BTBH_GPU_SCENE_DISTORTION_RING
        ? record->radius + 0.5f * record->span
        : record->radius;
    return r - reach < outer && r + reach > inner;
}

/* A world point's local coordinates in a FLAT shape's plane (its axes' x and z; false where they are parallel
   there). */
static inline bool btbh_distortion_lift_local_xz(const BTBHDistortionRecord *record, float x, float z, float local[2]) {
    const float det = record->axis_u[0] * record->axis_v[2] - record->axis_v[0] * record->axis_u[2];
    if (fabsf(det) < 1.0e-12f) {
        return false;
    }
    const float dx = x - record->origin[0];
    const float dz = z - record->origin[2];
    local[0] = (dx * record->axis_v[2] - record->axis_v[0] * dz) / det;
    local[1] = (record->axis_u[0] * dz - dx * record->axis_u[2]) / det;
    return true;
}

/* Takes a place's projection on the lifted surface (a, |determinant|) into the clamp's least b (thinnest) and least
   b^2 / a (tangential), each where it is thinner than the same place's projection untilted (a_flat, magnitude_flat).
   The untilted plane's thinness is the plane's points' to take (btbh_distortion_pack's rule, which the lifted pack
   takes too), so a place the slope makes no thinner adds nothing, and level ground keeps the plane's clamp (to the bit
   for rings and discs; a rising strip's axis is raised before and after its ends' difference on the two paths, within
   rounding). (A hundred-thousandth spares the float's rounding.) */
static inline void btbh_distortion_clamp_take(float a, float magnitude, float a_flat, float magnitude_flat,
    float *thinnest, float *tangential) {
    if (!(a > 0.0f)) {
        /* (A projection collapsed to a point: nothing may displace.) */
        *thinnest = 0.0f;
        *tangential = 0.0f;
        return;
    }
    const float b = magnitude / a;
    const float t = b * b / a;
    const float b_flat = a_flat > 0.0f ? magnitude_flat / a_flat : INFINITY;
    const float t_flat = a_flat > 0.0f ? b_flat * b_flat / a_flat : INFINITY;
    if (b < b_flat * (1.0f - 1.0e-5f) && b < *thinnest) {
        *thinnest = b;
    }
    if (t < t_flat * (1.0f - 1.0e-5f) && t < *tangential) {
        *tangential = t;
    }
}

/* The most heightfield cells btbh_distortion_lift_cells takes under one shape's footprint; past it the cells are not
   taken (the grid's triangles and the steep points still are). */
#define BTBH_DISTORTION_LIFT_CELL_LIMIT 4096

/* The clamp over the heightfield's cells where a source drawn on the grid has its band (btbh_distortion_lift_in_band),
   on the lift's own bilinear surface (the samples as halves). In a cell the surface's gradient (along x and z) lies in
   the box its four corners' one-sided differences span; over that box the projection's determinant is affine and its
   largest singular value convex, so |det| is least and a greatest at the box's corners: b >= least |det| / greatest a,
   b^2 / a >= least |det|^2 / greatest a^3, and 0 where the determinant changes sign (the surface seen edge-on). Each
   cell is taken at its middle, raised by the lift there; past the heightfield's edge (where it carries on, clamped) a
   cell has no slope across the edge. False (nothing taken) past BTBH_DISTORTION_LIFT_CELL_LIMIT cells. */
static inline bool btbh_distortion_lift_cells(
    const BTBHGPUSceneDistortionSource *source,
    const BTBHDistortionRecord *record,
    const BTBHDistortionLift *lift,
    const float m[16],
    uint32_t render_width,
    uint32_t render_height,
    float *thinnest,
    float *tangential
) {
    float box[4];
    btbh_distortion_footprint(source, box);
    const float width = (float)lift->width;
    const float height = (float)lift->height;
    /* (Texel coordinates s = u * width - 0.5: sample i at s = i, cell i between samples i and i + 1. The cells are
       visited where the footprint is, however far past the field's edge (each reads its samples clamped, so a cell past
       the edge has no slope across it and the edge's along it); the coordinates are held within a billion only so
       that they stay whole numbers an int holds, where the cell limit refuses them anyway.) */
    const float far = 1.0e9f;
    const float s0 = (box[0] * lift->world_to_uv[0] + lift->world_to_uv[2]) * width - 0.5f;
    const float s1 = (box[2] * lift->world_to_uv[0] + lift->world_to_uv[2]) * width - 0.5f;
    const float t0 = (box[1] * lift->world_to_uv[1] + lift->world_to_uv[3]) * height - 0.5f;
    const float t1 = (box[3] * lift->world_to_uv[1] + lift->world_to_uv[3]) * height - 0.5f;
    const float i_low = floorf(fminf(fmaxf(fminf(s0, s1), -far), far)) - 1.0f;
    const float i_high = floorf(fminf(fmaxf(fmaxf(s0, s1), -far), far)) + 1.0f;
    const float j_low = floorf(fminf(fmaxf(fminf(t0, t1), -far), far)) - 1.0f;
    const float j_high = floorf(fminf(fmaxf(fmaxf(t0, t1), -far), far)) + 1.0f;
    if ((i_high - i_low + 1.0f) * (j_high - j_low + 1.0f) > (float)BTBH_DISTORTION_LIFT_CELL_LIMIT) {
        return false;
    }
    /* World units a sample along x and z (signed: a negative scale runs the field the other way). */
    const float step_x = 1.0f / (width * lift->world_to_uv[0]);
    const float step_z = 1.0f / (height * lift->world_to_uv[1]);
    const float reach = 0.5f * sqrtf(step_x * step_x + step_z * step_z) /
        fmaxf(sqrtf(record->axis_u[0] * record->axis_u[0] + record->axis_u[2] * record->axis_u[2]), 1.0e-6f);
    const int last_i = (int)lift->width - 1;
    const int last_j = (int)lift->height - 1;
    for (int j = (int)j_low; j <= (int)j_high; ++j) {
        const int j0 = j < 0 ? 0 : (j > last_j ? last_j : j);
        const int j1 = j + 1 < 0 ? 0 : (j + 1 > last_j ? last_j : j + 1);
        const float z = (((float)j + 1.0f) / height - lift->world_to_uv[3]) / lift->world_to_uv[1];
        for (int i = (int)i_low; i <= (int)i_high; ++i) {
            const float x = (((float)i + 1.0f) / width - lift->world_to_uv[2]) / lift->world_to_uv[0];
            float local[2];
            if (!btbh_distortion_lift_local_xz(record, x, z, local) ||
                !btbh_distortion_lift_in_band(record, local[0], local[1], reach)) {
                continue;
            }
            const int i0 = i < 0 ? 0 : (i > last_i ? last_i : i);
            const int i1 = i + 1 < 0 ? 0 : (i + 1 > last_i ? last_i : i + 1);
            const float h00 = btbh_distortion_lift_half(lift->heights[(size_t)j0 * lift->width + (size_t)i0]);
            const float h10 = btbh_distortion_lift_half(lift->heights[(size_t)j0 * lift->width + (size_t)i1]);
            const float h01 = btbh_distortion_lift_half(lift->heights[(size_t)j1 * lift->width + (size_t)i0]);
            const float h11 = btbh_distortion_lift_half(lift->heights[(size_t)j1 * lift->width + (size_t)i1]);
            const float gx[2] = {(h10 - h00) * lift->scale / step_x, (h11 - h01) * lift->scale / step_x};
            const float gz[2] = {(h01 - h00) * lift->scale / step_z, (h11 - h10) * lift->scale / step_z};
            const float point[3] = {
                x,
                record->origin[1] + record->axis_u[1] * local[0] + record->axis_v[1] * local[1] +
                    btbh_distortion_lift_at(lift, x, z, true),
                z,
            };
            float least = INFINITY;
            float most = 0.0f;
            bool positive = false;
            bool negative = false;
            bool seen = false;
            for (int corner = 0; corner < 4; ++corner) {
                const float sx = gx[corner & 1];
                const float sz = gz[corner >> 1];
                const float tilted_u[3] = {
                    record->axis_u[0], record->axis_u[1] + sx * record->axis_u[0] + sz * record->axis_u[2],
                    record->axis_u[2],
                };
                const float tilted_v[3] = {
                    record->axis_v[0], record->axis_v[1] + sx * record->axis_v[0] + sz * record->axis_v[2],
                    record->axis_v[2],
                };
                float a = 0.0f;
                float det = 0.0f;
                if (!btbh_distortion_projection(m, point, tilted_u, tilted_v, render_width, render_height, &a, &det)) {
                    continue;
                }
                seen = true;
                least = fminf(least, fabsf(det));
                most = fmaxf(most, a);
                positive = positive || det > 0.0f;
                negative = negative || det < 0.0f;
            }
            float a_flat = 0.0f;
            float det_flat = 0.0f;
            if (!seen || !btbh_distortion_projection(m, point, record->axis_u, record->axis_v, render_width,
                    render_height, &a_flat, &det_flat)) {
                continue;
            }
            btbh_distortion_clamp_take(most, positive && negative ? 0.0f : least, a_flat, fabsf(det_flat), thinnest,
                tangential);
        }
    }
    return true;
}

/* The clamp over the grid's triangles where a source drawn on the grid has its band, as production_distortion_lift.vert
   lays them (the lift read at each vertex from the halves, without the GPU's fixed-point filter weights): each
   triangle's own plane (its legs along the shape's axes), taken at its middle. */
static inline void btbh_distortion_lift_triangles(
    const BTBHDistortionRecord *record,
    const BTBHDistortionLift *lift,
    const float m[16],
    uint32_t render_width,
    uint32_t render_height,
    float *thinnest,
    float *tangential
) {
    enum { SIDE = (int)BTBH_DISTORTION_LIFT_GRID + 1 };
    float low[2];
    float high[2];
    btbh_distortion_quad(record, low, high);
    float lifted[SIDE][SIDE][3];
    float lifts[SIDE][SIDE];
    float locals[SIDE][2];
    for (int k = 0; k < SIDE; ++k) {
        const float t = (float)k * (1.0f / (float)BTBH_DISTORTION_LIFT_GRID);
        locals[k][0] = low[0] + t * (high[0] - low[0]);
        locals[k][1] = low[1] + t * (high[1] - low[1]);
    }
    for (int l = 0; l < SIDE; ++l) {
        for (int k = 0; k < SIDE; ++k) {
            const float u = locals[k][0];
            const float v = locals[l][1];
            float *p = lifted[l][k];
            p[0] = record->origin[0] + record->axis_u[0] * u + record->axis_v[0] * v;
            p[1] = record->origin[1] + record->axis_u[1] * u + record->axis_v[1] * v;
            p[2] = record->origin[2] + record->axis_u[2] * u + record->axis_v[2] * v;
            lifts[l][k] = btbh_distortion_lift_at(lift, p[0], p[2], true);
            p[1] += lifts[l][k];
        }
    }
    const float du = (high[0] - low[0]) / (float)BTBH_DISTORTION_LIFT_GRID;
    const float dv = (high[1] - low[1]) / (float)BTBH_DISTORTION_LIFT_GRID;
    const float reach = 0.5f * sqrtf(du * du + dv * dv);
    for (int l = 0; l < (int)BTBH_DISTORTION_LIFT_GRID; ++l) {
        for (int k = 0; k < (int)BTBH_DISTORTION_LIFT_GRID; ++k) {
            if (!btbh_distortion_lift_in_band(record, 0.5f * (locals[k][0] + locals[k + 1][0]),
                    0.5f * (locals[l][1] + locals[l + 1][1]), reach)) {
                continue;
            }
            /* The cell's two triangles (the shader's corners 0, 1, 2 and 3, 4, 5): (k, l), (k + 1, l), (k, l + 1) and
               (k, l + 1), (k + 1, l), (k + 1, l + 1). */
            /* (Each corner as its grid indices, column then row.) */
            const int corners[2][3][2] = {
                {{k, l}, {k + 1, l}, {k, l + 1}},
                {{k, l + 1}, {k + 1, l}, {k + 1, l + 1}},
            };
            for (int which = 0; which < 2; ++which) {
                /* The legs along u and along v: the first triangle's from its corner 0, the second's to its
                   corner 2. */
                const int *base_u = which == 0 ? corners[0][0] : corners[1][0];
                const int *end_u = which == 0 ? corners[0][1] : corners[1][2];
                const int *base_v = which == 0 ? corners[0][0] : corners[1][1];
                const int *end_v = which == 0 ? corners[0][2] : corners[1][2];
                float axis_u[3];
                float axis_v[3];
                float middle[3];
                for (int c = 0; c < 3; ++c) {
                    axis_u[c] = (lifted[end_u[1]][end_u[0]][c] - lifted[base_u[1]][base_u[0]][c]) / du;
                    axis_v[c] = (lifted[end_v[1]][end_v[0]][c] - lifted[base_v[1]][base_v[0]][c]) / dv;
                    middle[c] = (lifted[corners[which][0][1]][corners[which][0][0]][c] +
                        lifted[corners[which][1][1]][corners[which][1][0]][c] +
                        lifted[corners[which][2][1]][corners[which][2][0]][c]) / 3.0f;
                }
                /* The same legs without the lift: the triangle's untilted plane. */
                const float flat_u[3] = {
                    axis_u[0],
                    axis_u[1] - (lifts[end_u[1]][end_u[0]] - lifts[base_u[1]][base_u[0]]) / du,
                    axis_u[2],
                };
                const float flat_v[3] = {
                    axis_v[0],
                    axis_v[1] - (lifts[end_v[1]][end_v[0]] - lifts[base_v[1]][base_v[0]]) / dv,
                    axis_v[2],
                };
                float a = 0.0f;
                float det = 0.0f;
                float a_flat = 0.0f;
                float det_flat = 0.0f;
                if (btbh_distortion_projection(m, middle, axis_u, axis_v, render_width, render_height, &a, &det) &&
                    btbh_distortion_projection(m, middle, flat_u, flat_v, render_width, render_height, &a_flat,
                        &det_flat)) {
                    btbh_distortion_clamp_take(a, fabsf(det), a_flat, fabsf(det_flat), thinnest, tangential);
                }
            }
        }
    }
}

/* One source's record in one view where its survey found uneven ground (drawn on the grid), or false where it draws
   nothing there: btbh_distortion_pack's, with its bounds lifted by the survey's lowest and highest lift and the fold
   clamp taken (its centre, lifted, behind the camera: not drawn) at the least of:
   - the plane's points (btbh_distortion_pack's centre and 3 x 3 over the quad), raised by the lift there and not
     tilted, so that on level ground the clamp is the plane's and a source keeps its strength between the two paths;
   - the steep points (btbh_distortion_lift_clamp_points, the slope by central differences);
   - the heightfield's cells under the band (btbh_distortion_lift_cells: the bilinear surface's every slope there);
   - the grid's triangles under the band (btbh_distortion_lift_triangles: the surface the GPU draws).
   One strength for the whole source in a view: a steep place dims all of it. The record's origin stays the source's
   position: the vertex shader lifts each vertex. */
static inline bool btbh_distortion_pack_lifted(
    const BTBHGPUSceneDistortionSource *source,
    const BTBHDistortionLift *lift,
    const BTBHDistortionSurvey *survey,
    const float view_projection[16],
    const float clip_plane[4],
    const float right[3],
    const float up[3],
    uint32_t render_width,
    uint32_t render_height,
    double time_seconds,
    BTBHDistortionRecord *record
) {
    memset(record, 0, sizeof(*record));
    if (btbh_distortion_source_skipped(source)) {
        return false;
    }
    float centre[3];
    float bound = 0.0f;
    btbh_distortion_bounds(source, centre, &bound);
    const float lifted_centre[3] = {centre[0], centre[1] + 0.5f * (survey->low + survey->high), centre[2]};
    const float lifted_bound = bound + 0.5f * (survey->high - survey->low);
    if (!btbh_distortion_in_frustum(view_projection, lifted_centre, lifted_bound) ||
        !btbh_distortion_in_half(view_projection, clip_plane, lifted_centre, lifted_bound)) {
        return false;
    }
    btbh_distortion_axes(source, right, up, record->axis_u, record->axis_v, &record->span);
    memcpy(record->origin, source->position, sizeof(record->origin));
    record->radius = source->radius;
    record->kind = (float)(source->shape + 3u * source->mode);   /* (the band's and the quad's shape, for the clamp) */
    float strength = source->strength * (float)render_height / BTBH_DISTORTION_REFERENCE_LINES;
    if (source->mode == (uint32_t)BTBH_GPU_SCENE_DISTORTION_PUSH) {
        float scale_a = 0.0f;
        float scale_b = 0.0f;
        if (!btbh_distortion_lift_scales(view_projection, lift, centre, record->axis_u, record->axis_v, render_width,
                render_height, &scale_a, &scale_b)) {
            return false;   /* its centre behind the camera */
        }
        float thinnest = INFINITY;
        float tangential = INFINITY;
        /* The plane's points (btbh_distortion_pack's centre, then 3 x 3 over the quad), raised by the lift (as the GPU
           holds it) and not tilted. */
        const float extent = source->shape == (uint32_t)BTBH_GPU_SCENE_DISTORTION_RING
            ? source->radius + 0.5f * source->width
            : source->radius;
        const float quad_low[2] = {-extent, -extent};
        const float quad_high[2] = {
            (source->shape == (uint32_t)BTBH_GPU_SCENE_DISTORTION_STRIP ? record->span : 0.0f) + extent, extent,
        };
        for (int index = -1; index < 9; ++index) {
            float point[3] = {centre[0], centre[1], centre[2]};
            if (index >= 0) {
                const float u = quad_low[0] + 0.5f * (float)(index % 3) * (quad_high[0] - quad_low[0]);
                const float v = quad_low[1] + 0.5f * (float)(index / 3) * (quad_high[1] - quad_low[1]);
                point[0] = source->position[0] + record->axis_u[0] * u + record->axis_v[0] * v;
                point[1] = source->position[1] + record->axis_u[1] * u + record->axis_v[1] * v;
                point[2] = source->position[2] + record->axis_u[2] * u + record->axis_v[2] * v;
            }
            point[1] += btbh_distortion_lift_at(lift, point[0], point[2], true);
            float a = 0.0f;
            float b = 0.0f;
            if (btbh_distortion_plane_scales(view_projection, point, record->axis_u, record->axis_v, render_width,
                    render_height, &a, &b)) {
                thinnest = b < thinnest ? b : thinnest;
                tangential = b * b / a < tangential ? b * b / a : tangential;
            }
        }
        /* The steep points, the heightfield's cells and the grid's triangles under the band. */
        float points[BTBH_DISTORTION_LIFT_CLAMP_POINTS][2];
        const uint32_t point_count = btbh_distortion_lift_clamp_points(source, record->span, points);
        (void)btbh_distortion_lift_cells(source, record, lift, view_projection, render_width, render_height,
            &thinnest, &tangential);
        btbh_distortion_lift_triangles(record, lift, view_projection, render_width, render_height, &thinnest,
            &tangential);
        for (uint32_t index = 0u; index < point_count; ++index) {
            const float u = points[index][0];
            const float v = points[index][1];
            const float point[3] = {
                source->position[0] + record->axis_u[0] * u + record->axis_v[0] * v,
                source->position[1] + record->axis_u[1] * u + record->axis_v[1] * v,
                source->position[2] + record->axis_u[2] * u + record->axis_v[2] * v,
            };
            const float raised[3] = {
                point[0], point[1] + btbh_distortion_lift_at(lift, point[0], point[2], false), point[2],
            };
            float a = 0.0f;
            float b = 0.0f;
            float a_flat = 0.0f;
            float b_flat = 0.0f;
            if (!btbh_distortion_lift_scales(view_projection, lift, point, record->axis_u, record->axis_v,
                    render_width, render_height, &a, &b) ||
                !btbh_distortion_plane_scales(view_projection, raised, record->axis_u, record->axis_v, render_width,
                    render_height, &a_flat, &b_flat)) {
                continue;
            }
            btbh_distortion_clamp_take(a, a * b, a_flat, a_flat * b_flat, &thinnest, &tangential);
        }
        if (!(thinnest < INFINITY)) {
            /* (Every point behind the camera: the centre's.) */
            thinnest = scale_b;
            tangential = scale_b * scale_b / scale_a;
        }
        float rise = 0.0f;
        float fall = 0.0f;
        float ratio = 0.0f;
        btbh_distortion_profile_slopes(source, &rise, &fall, &ratio);
        const float k = 1.0f + BTBH_DISTORTION_CHROMA_SPLIT * source->chroma;
        if (strength > 0.0f) {
            const float by_rise = thinnest / (k * rise);
            const float by_ratio = tangential / (k * ratio);
            const float limit = BTBH_DISTORTION_FOLD_MARGIN * (by_rise < by_ratio ? by_rise : by_ratio);
            strength = strength > limit ? limit : strength;
        } else {
            const float limit = BTBH_DISTORTION_FOLD_MARGIN * thinnest / (k * fall);
            strength = strength < -limit ? -limit : strength;
        }
    } else {
        strength = fabsf(strength);
        record->haze_scale = source->haze_scale > 0.0f ? source->haze_scale : 1.0f;
        double drift = fmod(time_seconds * (double)source->haze_speed, BTBH_DISTORTION_HAZE_PERIOD);
        if (drift < 0.0) {
            drift += BTBH_DISTORTION_HAZE_PERIOD;
        }
        record->haze_drift = (float)drift;
    }
    record->strength = strength;
    record->chroma = source->chroma;
    record->kind = (float)(source->shape + 3u * source->mode);
    return true;
}

/* How far a point of the ray (x, y, z) lies above a record's shape lifted by `lift` (the lift's own bilinear surface,
   the samples as halves): its height less the plane's over its x and z less the lift there; its plane coordinates.
   det: axis_u's and axis_v's x-z determinant. */
static inline float btbh_distortion_lift_above(const BTBHDistortionRecord *record, const BTBHDistortionLift *lift,
    float det, const float point[3], float local[2]) {
    const float dx = point[0] - record->origin[0];
    const float dz = point[2] - record->origin[2];
    local[0] = (dx * record->axis_v[2] - record->axis_v[0] * dz) / det;
    local[1] = (record->axis_u[0] * dz - dx * record->axis_u[2]) / det;
    const float plane = record->origin[1] + record->axis_u[1] * local[0] + record->axis_v[1] * local[1];
    return point[1] - plane - btbh_distortion_lift_at(lift, point[0], point[2], true);
}

/* (The tests' reference.) Where a pixel of the field (x, y as btbh_distortion_local_at) sees a record drawn on the
   grid: the first point along its ray that passes under the shape lifted by `lift` (btbh_distortion_lift_above: the
   lift's own bilinear surface, not the grid's triangles), found by 192 even steps over the heights the shape takes over
   its quad (its plane's, plus the survey's lowest and highest lift) and 32 bisections; its local coordinates. False
   when the ray runs level or upward, misses the quad's x-z box, or never passes under the shape. */
static inline bool btbh_distortion_lift_local_at(
    const BTBHDistortionRecord *record,
    const BTBHDistortionLift *lift,
    const BTBHDistortionSurvey *survey,
    const float inverse_view_projection[16],
    uint32_t field_width,
    uint32_t field_height,
    float x,
    float y,
    float local[2]
) {
    const float ndc_x = 2.0f * x / (float)field_width - 1.0f;
    const float ndc_y = 1.0f - 2.0f * y / (float)field_height;
    float points[2][3];
    for (int which = 0; which < 2; ++which) {
        const float depth = which == 0 ? 0.0f : 0.5f;
        float h[4];
        for (int row = 0; row < 4; ++row) {
            h[row] = inverse_view_projection[0 * 4 + row] * ndc_x + inverse_view_projection[1 * 4 + row] * ndc_y +
                inverse_view_projection[2 * 4 + row] * depth + inverse_view_projection[3 * 4 + row];
        }
        if (h[3] == 0.0f) {
            return false;
        }
        points[which][0] = h[0] / h[3];
        points[which][1] = h[1] / h[3];
        points[which][2] = h[2] / h[3];
    }
    const float direction[3] = {
        points[1][0] - points[0][0], points[1][1] - points[0][1], points[1][2] - points[0][2],
    };
    const float det = record->axis_u[0] * record->axis_v[2] - record->axis_v[0] * record->axis_u[2];
    if (!(direction[1] < 0.0f) || fabsf(det) < 1.0e-12f) {
        return false;
    }
    float low[2];
    float high[2];
    btbh_distortion_quad(record, low, high);
    float box[4] = {INFINITY, INFINITY, -INFINITY, -INFINITY};
    float plane_low = INFINITY;
    float plane_high = -INFINITY;
    for (int corner = 0; corner < 4; ++corner) {
        const float u = (corner & 1) != 0 ? high[0] : low[0];
        const float v = (corner & 2) != 0 ? high[1] : low[1];
        const float p[3] = {
            record->origin[0] + record->axis_u[0] * u + record->axis_v[0] * v,
            record->origin[1] + record->axis_u[1] * u + record->axis_v[1] * v,
            record->origin[2] + record->axis_u[2] * u + record->axis_v[2] * v,
        };
        box[0] = fminf(box[0], p[0]);
        box[1] = fminf(box[1], p[2]);
        box[2] = fmaxf(box[2], p[0]);
        box[3] = fmaxf(box[3], p[2]);
        plane_low = fminf(plane_low, p[1]);
        plane_high = fmaxf(plane_high, p[1]);
    }
    const float top = plane_high + survey->high;
    const float bottom = plane_low + survey->low;
    const float margin = 1.0e-3f + 1.0e-4f * fmaxf(fabsf(top), fabsf(bottom));
    float t_top = (top + margin - points[0][1]) / direction[1];
    const float t_bottom = (bottom - margin - points[0][1]) / direction[1];
    t_top = t_top > 0.0f ? t_top : 0.0f;
    if (!(t_bottom > t_top)) {
        return false;
    }
    const float ax = points[0][0] + direction[0] * t_top;
    const float az = points[0][2] + direction[2] * t_top;
    const float bx = points[0][0] + direction[0] * t_bottom;
    const float bz = points[0][2] + direction[2] * t_bottom;
    if (fmaxf(ax, bx) < box[0] || fminf(ax, bx) > box[2] || fmaxf(az, bz) < box[1] || fminf(az, bz) > box[3]) {
        return false;
    }
    float t_above = t_top;
    float t_under = -1.0f;
    for (int step = 0; step <= 192; ++step) {
        const float t = t_top + (t_bottom - t_top) * (float)step / 192.0f;
        const float p[3] = {
            points[0][0] + direction[0] * t, points[0][1] + direction[1] * t, points[0][2] + direction[2] * t,
        };
        float at[2];
        if (btbh_distortion_lift_above(record, lift, det, p, at) <= 0.0f) {
            t_under = t;
            break;
        }
        t_above = t;
    }
    if (t_under < 0.0f) {
        return false;
    }
    for (int step = 0; step < 32 && t_under > t_above; ++step) {
        const float t = 0.5f * (t_above + t_under);
        const float p[3] = {
            points[0][0] + direction[0] * t, points[0][1] + direction[1] * t, points[0][2] + direction[2] * t,
        };
        float at[2];
        if (btbh_distortion_lift_above(record, lift, det, p, at) > 0.0f) {
            t_above = t;
        } else {
            t_under = t;
        }
    }
    const float t = 0.5f * (t_above + t_under);
    const float p[3] = {
        points[0][0] + direction[0] * t, points[0][1] + direction[1] * t, points[0][2] + direction[2] * t,
    };
    (void)btbh_distortion_lift_above(record, lift, det, p, local);
    return true;
}

/* (The tests' reference.) The field a record drawn on the grid writes at a field pixel, as btbh_distortion_field_at
   with btbh_distortion_lift_local_at. */
static inline void btbh_distortion_lift_field_at(
    const BTBHDistortionRecord *record,
    const BTBHDistortionLift *lift,
    const BTBHDistortionSurvey *survey,
    const float inverse_view_projection[16],
    uint32_t field_width,
    uint32_t field_height,
    float x,
    float y,
    float out[4]
) {
    float centre[2];
    float left[2];
    float right[2];
    float above[2];
    float below[2];
    out[0] = 0.0f;
    out[1] = 0.0f;
    out[2] = 0.0f;
    out[3] = 0.0f;
    if (!btbh_distortion_lift_local_at(record, lift, survey, inverse_view_projection, field_width, field_height, x, y,
            centre) ||
        !btbh_distortion_lift_local_at(record, lift, survey, inverse_view_projection, field_width, field_height,
            x - 0.5f, y, left) ||
        !btbh_distortion_lift_local_at(record, lift, survey, inverse_view_projection, field_width, field_height,
            x + 0.5f, y, right) ||
        !btbh_distortion_lift_local_at(record, lift, survey, inverse_view_projection, field_width, field_height, x,
            y - 0.5f, above) ||
        !btbh_distortion_lift_local_at(record, lift, survey, inverse_view_projection, field_width, field_height, x,
            y + 0.5f, below)) {
        return;
    }
    const float dl_dx[2] = {right[0] - left[0], right[1] - left[1]};
    const float dl_dy[2] = {below[0] - above[0], below[1] - above[1]};
    btbh_distortion_displacement(record, centre, dl_dx, dl_dy, out);
}

#endif
