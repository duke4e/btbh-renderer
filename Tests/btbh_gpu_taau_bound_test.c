/* The phone TAAU's cheap rigid bound (btbh_gpu_scene_taau_rigid_bound, since 0.27.0) against the clipped screen box it
 * bounds (btbh_gpu_scene_taau_box_of), on the CPU: the largest-body pick skips a rigid mover whose bound can't beat the
 * body kept so far, so the bound must never be smaller than the box, nor call off the screen a box that is on it. Random
 * instances (and a hill-climbing search from the worst of them) in each of these, at 600 x 270 and 1200 x 540:
 * - flat and bent worlds (k = +1/160 round the camera's target, round a point 64, 100, 150 and 250 units away, k =
 *   -1/160) under a top-down camera (pitch -88 degrees, as Be The Bullet Hell v2's) and a third-person one;
 * - translation x rotation x scale matrices, a world scale after the rotation (S x R) and v2's vertical shear by a slope
 *   (conform.rs `tilt`);
 * - partly off the screen, and straddling the near plane under a wide field of view;
 * - two of the third review's cases (a plate of its worst one's shape 150 units from the bend's centre; S = (2, 1, 1)
 *   under a 45-degree yaw).
 * Each instance is tried with to_beat -1 (the bound and its texels) and with to_beat just under the box's texels (the
 * coarse first bound must not rule it out). The pick's largest stretch (btbh_gpu_scene_taau_max_scale) is checked
 * against the matrices' stretch of random directions. Exits 1 if anything violates, after printing every scenario.
 */
#undef NDEBUG
#include "btbh_gpu/btbh_gpu.h"
#include "btbh_gpu_internal.h"

#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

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

static void look_at(const float eye[3], const float centre[3], float aspect, float fov, float near_plane,
    float far_plane, float vp[16]) {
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
    const float h = 1.0f / tanf(0.5f * fov);
    const float r = far_plane / (near_plane - far_plane);
    const float perspective[16] = {
        h / aspect, 0.0f, 0.0f, 0.0f,
        0.0f, h, 0.0f, 0.0f,
        0.0f, 0.0f, r, -1.0f,
        0.0f, 0.0f, r * near_plane, 0.0f,
    };
    multiply(perspective, view, vp);
}

static uint32_t seed = 12345u;

static float uniform(float a, float b) {
    seed = seed * 1664525u + 1013904223u;
    return a + (b - a) * (float)(seed >> 8) / 16777216.0f;
}

/* A random rotation's 3 x 3, column-major (r[column * 3 + row]). */
static void random_rotation(float r[9]) {
    float q[4];
    float length = 0.0f;
    do {
        for (int index = 0; index < 4; ++index) {
            q[index] = uniform(-1.0f, 1.0f);
        }
        length = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    } while (length < 0.1f || length > 1.0f);
    const float x = q[0] / length;
    const float y = q[1] / length;
    const float z = q[2] / length;
    const float w = q[3] / length;
    r[0] = 1 - 2 * (y * y + z * z);
    r[1] = 2 * (x * y + z * w);
    r[2] = 2 * (x * z - y * w);
    r[3] = 2 * (x * y - z * w);
    r[4] = 1 - 2 * (x * x + z * z);
    r[5] = 2 * (y * z + x * w);
    r[6] = 2 * (x * z + y * w);
    r[7] = 2 * (y * z - x * w);
    r[8] = 1 - 2 * (x * x + y * y);
}

typedef enum MatrixKind {
    MATRIX_TRS = 0,     /* translation x rotation x scale: orthogonal columns */
    MATRIX_SR,          /* a world scale after the rotation */
    MATRIX_TILT         /* v2's conform.rs tilt: y += sx x + sz z, on a TRS */
} MatrixKind;

/* An instance: its box's half extents and offset, its matrix. */
typedef struct Instance {
    float local_min[3];
    float local_max[3];
    float matrix[16];
} Instance;

typedef struct Scenario {
    const char *name;
    float eye[3];
    float target[3];
    float fov;
    float near_plane;
    float k;
    float bend_x;
    float bend_z;
    float spread_x;
    float spread_z;
    float size[2];
    MatrixKind kind;
    bool flat;
} Scenario;

static void random_instance(const Scenario *scenario, Instance *instance) {
    const float size = uniform(scenario->size[0], scenario->size[1]);
    for (int axis = 0; axis < 3; ++axis) {
        const float half = size * uniform(0.2f, 1.0f);
        const float offset = size * uniform(-0.3f, 0.3f);
        instance->local_min[axis] = offset - half;
        instance->local_max[axis] = offset + half;
    }
    if (scenario->flat) {
        instance->local_min[1] = 0.0f;
        instance->local_max[1] = 0.02f * size;
    }
    float r[9];
    random_rotation(r);
    float *m = instance->matrix;
    memset(m, 0, 16u * sizeof(float));
    const float scale[3] = {uniform(0.3f, 3.0f), uniform(0.3f, 3.0f), uniform(0.3f, 3.0f)};
    for (int column = 0; column < 3; ++column) {
        for (int row = 0; row < 3; ++row) {
            m[column * 4 + row] = scenario->kind == MATRIX_SR ? scale[row] * r[column * 3 + row]
                                                              : r[column * 3 + row] * scale[column];
        }
    }
    if (scenario->kind == MATRIX_TILT) {
        const float sx = uniform(-1.5f, 1.5f);
        const float sz = uniform(-1.5f, 1.5f);
        for (int column = 0; column < 3; ++column) {
            m[column * 4 + 1] += sx * m[column * 4 + 0] + sz * m[column * 4 + 2];
        }
    }
    m[12] = scenario->target[0] + uniform(-scenario->spread_x, scenario->spread_x);
    m[13] = uniform(0.0f, 2.0f);
    m[14] = scenario->target[2] + uniform(-scenario->spread_z, scenario->spread_z);
    m[15] = 1.0f;
}

typedef struct Outcome {
    uint32_t tested;
    uint32_t on;
    uint32_t violations;
    float worst;
} Outcome;

/* The box's texels over the bound's (0 when the box is off the screen); a violation counted (and *ratio above 1, or
   FLT_MAX where the bound called a box on the screen off it, or the coarse bound ruled it out). */
static float check_one(const float vp[16], const float curvature[4], uint32_t width, uint32_t height,
    const Instance *instance, Outcome *outcome) {
    float box[8];
    const bool on = btbh_gpu_scene_taau_box_for_test(vp, curvature, width, height, instance->local_min,
        instance->local_max, instance->matrix, box);
    float texels = 0.0f;
    const bool counted = btbh_gpu_scene_taau_rigid_bound_for_test(vp, curvature, width, height, instance->local_min,
        instance->local_max, instance->matrix, -1.0f, &texels);
    outcome->tested += 1u;
    if (!on) {
        return 0.0f;
    }
    outcome->on += 1u;
    const float area = (box[2] - box[0]) * (float)width * (box[3] - box[1]) * (float)height;
    if (!counted) {
        outcome->violations += 1u;
        return 3.4e38f;
    }
    /* (The coarse bound against a body just under the box: it must not rule the box out.) */
    float beat_texels = 0.0f;
    if (!btbh_gpu_scene_taau_rigid_bound_for_test(vp, curvature, width, height, instance->local_min,
            instance->local_max, instance->matrix, area * 0.9999f, &beat_texels)) {
        outcome->violations += 1u;
        return 3.4e38f;
    }
    const float ratio = area / texels;
    if (ratio > 1.0f) {
        outcome->violations += 1u;
    }
    return ratio;
}

static void scenario_camera(const Scenario *scenario, uint32_t width, uint32_t height, float vp[16]) {
    look_at(scenario->eye, scenario->target, (float)width / (float)height, scenario->fov, scenario->near_plane, 400.0f,
        vp);
}

/* Random instances, then a hill climb from the worst: small changes to its translation, extents and matrix that raise
   the box's share of the bound. */
static Outcome run(const Scenario *scenario, uint32_t width, uint32_t height, uint32_t count) {
    float vp[16];
    scenario_camera(scenario, width, height, vp);
    const float curvature[4] = {scenario->k, scenario->bend_x, scenario->bend_z, 0.0f};
    Outcome outcome;
    memset(&outcome, 0, sizeof(outcome));
    Instance worst;
    memset(&worst, 0, sizeof(worst));
    for (uint32_t index = 0u; index < count; ++index) {
        Instance instance;
        random_instance(scenario, &instance);
        const float ratio = check_one(vp, curvature, width, height, &instance, &outcome);
        if (ratio > outcome.worst) {
            outcome.worst = ratio;
            worst = instance;
        }
    }
    for (uint32_t step = 0u; step < 4000u && outcome.worst > 0.0f; ++step) {
        Instance trial = worst;
        const float amount = step < 2000u ? 0.05f : 0.01f;
        for (int entry = 0; entry < 15; ++entry) {
            if (entry == 3 || entry == 7 || entry == 11) {
                continue;
            }
            trial.matrix[entry] += uniform(-amount, amount) * (entry >= 12 ? 10.0f : 1.0f);
        }
        for (int axis = 0; axis < 3; ++axis) {
            trial.local_min[axis] += uniform(-amount, amount);
            trial.local_max[axis] += uniform(-amount, amount);
            if (trial.local_max[axis] < trial.local_min[axis]) {
                const float swap = trial.local_max[axis];
                trial.local_max[axis] = trial.local_min[axis];
                trial.local_min[axis] = swap;
            }
        }
        const float ratio = check_one(vp, curvature, width, height, &trial, &outcome);
        if (ratio > outcome.worst) {
            outcome.worst = ratio;
            worst = trial;
        }
    }
    if (outcome.worst > 1e30f) {
        printf("%-58s %4u x %3u: %6u tried, %6u on the screen, %u violations, a box on the screen ruled out\n",
            scenario->name, width, height, outcome.tested, outcome.on, outcome.violations);
    } else {
        printf("%-58s %4u x %3u: %6u tried, %6u on the screen, %u violations, the box at most %.3f of its bound\n",
            scenario->name, width, height, outcome.tested, outcome.on, outcome.violations, (double)outcome.worst);
    }
    return outcome;
}

/* A camera looking down at a point `distance` units along x from the bend's centre (the origin), pitched -88 degrees
   as v2's top-down, 60 units up, with a 45-degree field of view. */
static Scenario top_down(const char *name, float distance, float k, MatrixKind kind, bool flat) {
    const float pitch = 88.0f * 3.14159265f / 180.0f;
    Scenario scenario = {
        name, {distance, 60.0f * sinf(pitch), 60.0f * cosf(pitch)}, {distance, 0.0f, 0.0f}, 0.785398f, 0.5f, k, 0.0f,
        0.0f, 12.0f, 8.0f, {0.1f, 3.0f}, kind, flat,
    };
    return scenario;
}

int main(void) {
    const float bend = 1.0f / 160.0f;
    const Scenario scenarios[] = {
        top_down("top-down, flat world, TRS", 0.0f, 0.0f, MATRIX_TRS, false),
        top_down("top-down, k +1/160 at the target, TRS", 0.0f, bend, MATRIX_TRS, false),
        top_down("top-down, k +1/160, 64 from its centre, plates", 64.0f, bend, MATRIX_TRS, true),
        top_down("top-down, k +1/160, 100 from its centre, TRS", 100.0f, bend, MATRIX_TRS, false),
        top_down("top-down, k +1/160, 150 from its centre, plates", 150.0f, bend, MATRIX_TRS, true),
        top_down("top-down, k +1/160, 250 from its centre, TRS", 250.0f, bend, MATRIX_TRS, false),
        top_down("top-down, k +1/160, 150 from its centre, S x R", 150.0f, bend, MATRIX_SR, false),
        top_down("top-down, k -1/160, 150 from its centre, TRS", 150.0f, -bend, MATRIX_TRS, false),
        top_down("top-down, flat world, S x R", 0.0f, 0.0f, MATRIX_SR, false),
        top_down("top-down, flat world, v2's tilt", 0.0f, 0.0f, MATRIX_TILT, false),
        top_down("top-down, k +1/160, 100 from its centre, v2's tilt", 100.0f, bend, MATRIX_TILT, false),
        {"partly off the screen, k +1/160, S x R", {0.0f, 40.0f, 30.0f}, {0.0f, 0.0f, 0.0f}, 0.8f, 0.5f, bend, 30.0f,
            0.0f, 60.0f, 45.0f, {0.3f, 6.0f}, MATRIX_SR, false},
        {"third person, k +1/160, TRS", {0.0f, 6.0f, 20.0f}, {0.0f, 0.0f, -40.0f}, 0.9f, 0.5f, bend, 0.0f, 0.0f,
            150.0f, 160.0f, {0.3f, 12.0f}, MATRIX_TRS, false},
        {"third person, k -1/160, S x R", {0.0f, 6.0f, 20.0f}, {0.0f, 0.0f, -40.0f}, 0.9f, 0.5f, -bend, 0.0f, 0.0f,
            150.0f, 160.0f, {0.3f, 12.0f}, MATRIX_SR, false},
        {"the near plane, a 2.0 field of view, k +1/160", {0.0f, 2.0f, 5.0f}, {0.0f, 0.0f, -10.0f}, 2.0f, 0.5f, bend,
            0.0f, 0.0f, 8.0f, 9.0f, {0.3f, 4.0f}, MATRIX_SR, false},
    };
    const uint32_t sizes[2][2] = {{600u, 270u}, {1200u, 540u}};
    uint32_t violations = 0u;
    uint32_t failed_scenarios = 0u;
    for (size_t index = 0u; index < sizeof(scenarios) / sizeof(scenarios[0]); ++index) {
        for (uint32_t size = 0u; size < 2u; ++size) {
            const Outcome outcome = run(&scenarios[index], sizes[size][0], sizes[size][1], 12000u);
            assert(outcome.on > 100u);
            violations += outcome.violations;
            failed_scenarios += outcome.violations > 0u ? 1u : 0u;
        }
    }
    /* Two of the third review's cases: a plate of its worst one's shape and height (half extents 1.07, 0.02, 1.08 at y
       1.14; its rotation and place weren't given, and the runs above search such plates) under the screen's middle 150
       units from the bend's centre; and S = (2, 1, 1) under a 45-degree yaw, whose largest stretch (2) its largest
       column (1.58) misses. */
    {
        const Scenario plate = top_down("the review's plate", 150.0f, bend, MATRIX_TRS, true);
        float vp[16];
        scenario_camera(&plate, 1200u, 540u, vp);
        const float curvature[4] = {bend, 0.0f, 0.0f, 0.0f};
        Instance instance = {{-1.07f, -0.02f, -1.08f}, {1.07f, 0.02f, 1.08f},
            {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 150.0f, 1.14f, 0.0f, 1}};
        Outcome outcome;
        memset(&outcome, 0, sizeof(outcome));
        const float ratio = check_one(vp, curvature, 1200u, 540u, &instance, &outcome);
        printf("%-58s: the box %.3f of its bound, %u violations\n", "a plate of the review's shape, 150 from the centre",
            (double)ratio, outcome.violations);
        violations += outcome.violations;
        const float c = 0.70710678f;
        Instance sheared = {{-1.0f, -1.0f, -1.0f}, {1.0f, 1.0f, 1.0f},
            {2.0f * c, 0, -c, 0, 0, 1, 0, 0, 2.0f * c, 0, c, 0, 2.0f, 0.5f, 1.0f, 1}};
        const float flat_curvature[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        float flat_vp[16];
        const Scenario level = top_down("level", 0.0f, 0.0f, MATRIX_SR, false);
        scenario_camera(&level, 1200u, 540u, flat_vp);
        memset(&outcome, 0, sizeof(outcome));
        const float sheared_ratio = check_one(flat_vp, flat_curvature, 1200u, 540u, &sheared, &outcome);
        printf("%-58s: the box %.3f of its bound, %u violations\n", "the review's S = (2, 1, 1) under a 45-degree yaw",
            (double)sheared_ratio, outcome.violations);
        violations += outcome.violations;
        /* Its largest stretch: 2, where its largest column is 1.58. */
        const float stretch = btbh_gpu_scene_taau_max_scale_for_test(sheared.matrix);
        const bool short_of_it = !(stretch >= 2.0f * 0.9999f);
        printf("%-58s: %.4f, %u violations\n", "its largest stretch as the pick takes it", (double)stretch,
            short_of_it ? 1u : 0u);
        violations += short_of_it ? 1u : 0u;
    }
    /* The largest stretch against random directions. */
    uint32_t stretch_violations = 0u;
    float stretch_worst = 0.0f;
    const MatrixKind kinds[3] = {MATRIX_TRS, MATRIX_SR, MATRIX_TILT};
    for (uint32_t kind = 0u; kind < 3u; ++kind) {
        const Scenario any = top_down("any", 0.0f, 0.0f, kinds[kind], false);
        for (uint32_t index = 0u; index < 4000u; ++index) {
            Instance instance;
            random_instance(&any, &instance);
            const float stretch = btbh_gpu_scene_taau_max_scale_for_test(instance.matrix);
            for (uint32_t direction = 0u; direction < 64u; ++direction) {
                float v[3] = {uniform(-1.0f, 1.0f), uniform(-1.0f, 1.0f), uniform(-1.0f, 1.0f)};
                const float length = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
                if (length < 1e-3f) {
                    continue;
                }
                float image[3];
                for (int row = 0; row < 3; ++row) {
                    image[row] = (instance.matrix[row] * v[0] + instance.matrix[4 + row] * v[1] +
                        instance.matrix[8 + row] * v[2]) / length;
                }
                const float stretched = sqrtf(image[0] * image[0] + image[1] * image[1] + image[2] * image[2]);
                const float ratio = stretched / stretch;
                stretch_worst = ratio > stretch_worst ? ratio : stretch_worst;
                stretch_violations += ratio > 1.0f + 1e-5f ? 1u : 0u;
            }
        }
    }
    printf("the largest stretch against 768,000 directions of TRS, S x R and tilted matrices: at most %.4f of it, %u "
        "violations\n", (double)stretch_worst, stretch_violations);
    printf("%u violations in all (scenario runs with any: %u of %u)\n", violations + stretch_violations,
        failed_scenarios, (unsigned)(2u * (sizeof(scenarios) / sizeof(scenarios[0]))));
    if (violations + stretch_violations > 0u) {
        fprintf(stderr, "the rigid bound under-covers its box\n");
        return 1;
    }
    printf("TAAU bound test passed\n");
    return 0;
}
