/* Pose layers (since 0.30.0, RFC 0027): masks by node and a layer over the base, on the CPU.
 *
 * - Identity: set_samples, and set_layered_samples with NULL ids or every id 0, give the same palettes to the bit for
 *   blends of one to eight samples on every fixture with clips, also with masks set that no sample names, and the same
 *   kept-palette key.
 * - The rules, on Tests/Fixtures/layered-rig.gltf (a root, a pelvis with two legs, a spine and chest with two arms
 *   and a head; Walk and Dig move every joint differently, Wave two): a mask of 1 at strength 1 takes the layer
 *   outright and a mask of 0 keeps the base's bits; a strength of 0.5 lies halfway (translations and scales exactly,
 *   rotations by the shortest slerp); a layer weight of 1e-6 lands within 1e-5 of the base and the pose is continuous
 *   as the weight eases to 0; strengths over 1 are capped; with no base the whole list is the base; one sample ignores
 *   its mask.
 * - Refusals: each leaves the pose's samples or mask as they were. The serial: it moves when the samples (their ids
 *   included) or a named mask's bits change, and only then.
 * - The skeleton queries against cgltf's own reading of each fixture.
 * Prints the time per layered and per plain blend (a record, not a gate). */
#undef NDEBUG

#include "btbh_gpu_internal.h"
#include "cgltf.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef BTBH_GPU_FIXTURE_DIR
#error "BTBH_GPU_FIXTURE_DIR must be defined"
#endif

static unsigned check_count;

#define CHECK(condition) \
    do { \
        check_count += 1u; \
        if (!(condition)) { \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition); \
            exit(1); \
        } \
    } while (0)

/* The rig's nodes (layered-rig.gltf). */
enum {
    RIG_ROOT = 0,
    RIG_PELVIS = 1,
    RIG_THIGH_L = 2,
    RIG_SHIN_L = 3,
    RIG_THIGH_R = 4,
    RIG_SHIN_R = 5,
    RIG_SPINE = 6,
    RIG_CHEST = 7,
    RIG_ARM_L = 8,
    RIG_ARM_R = 9,
    RIG_HEAD = 10,
    RIG_BODY = 11,
    RIG_NODE_COUNT = 12
};
enum { CLIP_WALK = 0, CLIP_DIG = 1, CLIP_WAVE = 2 };

static const char *const rig_names[RIG_NODE_COUNT] = {
    "Root", "Pelvis", "ThighL", "ShinL", "ThighR", "ShinR", "Spine", "Chest", "ArmL", "ArmR", "Head", NULL
};
static const int32_t rig_parents[RIG_NODE_COUNT] = {-1, 0, 1, 2, 1, 4, 1, 6, 7, 7, 7, -1};
static const int32_t rig_joints[11] = {0, 1, 6, 7, 10, 8, 9, 2, 3, 4, 5};

static char *fixture_path(const char *name) {
    const size_t length = strlen(BTBH_GPU_FIXTURE_DIR) + 1u + strlen(name) + 1u;
    char *path = malloc(length);
    CHECK(path != NULL);
    (void)snprintf(path, length, "%s/%s", BTBH_GPU_FIXTURE_DIR, name);
    return path;
}

/* The library at the path; *clip_count its clips (when not NULL). */
static BTBHGPUAnimationLibrary *load_library(const char *path, uint32_t *clip_count) {
    BTBHGPUAnimationLibraryReport report;
    (void)memset(&report, 0, sizeof(report));
    BTBHGPUAnimationLibrary *library = btbh_gpu_animation_library_load(path, &report);
    if (library == NULL) {
        fprintf(stderr, "could not load %s: %s\n", path, report.message);
    }
    CHECK(library != NULL);
    if (clip_count != NULL) {
        *clip_count = report.animation_count;
    }
    return library;
}

static float nan_value(void) {
    const uint32_t bits = 0x7fc00000u;
    float value;
    (void)memcpy(&value, &bits, sizeof(value));
    return value;
}

static uint32_t float_bits(float value) {
    uint32_t bits;
    (void)memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static bool same_bits(const float *left, const float *right, size_t count) {
    return memcmp(left, right, count * sizeof(float)) == 0;
}

static void fill_sentinel(float *values, size_t count) {
    for (size_t index = 0u; index < count; index += 1u) {
        values[index] = -12345.0f;
    }
}

/* ------------------------------------------------------------------ palettes, locals, keys */

typedef struct Locals {
    float translations[RIG_NODE_COUNT * 3];
    float rotations[RIG_NODE_COUNT * 4];
    float scales[RIG_NODE_COUNT * 3];
} Locals;

static void pose_locals(const BTBHGPUAnimationPose *pose, Locals *locals) {
    CHECK(btbh_gpu_animation_pose_sample_local_transforms(
        pose,
        locals->translations,
        locals->rotations,
        locals->scales,
        RIG_NODE_COUNT
    ));
}

static bool same_locals_at(const Locals *left, const Locals *right, uint32_t node) {
    return same_bits(&left->translations[node * 3u], &right->translations[node * 3u], 3u) &&
        same_bits(&left->rotations[node * 4u], &right->rotations[node * 4u], 4u) &&
        same_bits(&left->scales[node * 3u], &right->scales[node * 3u], 3u);
}

/* The largest difference between two nodes' transforms, a rotation's sign ignored (q and -q are one rotation). */
static float locals_distance_at(const Locals *left, const Locals *right, uint32_t node) {
    float distance = 0.0f;
    for (uint32_t component = 0u; component < 3u; component += 1u) {
        distance = fmaxf(distance, fabsf(left->translations[node * 3u + component] -
                                         right->translations[node * 3u + component]));
        distance = fmaxf(distance, fabsf(left->scales[node * 3u + component] - right->scales[node * 3u + component]));
    }
    float same = 0.0f;
    float opposite = 0.0f;
    for (uint32_t component = 0u; component < 4u; component += 1u) {
        same = fmaxf(same, fabsf(left->rotations[node * 4u + component] - right->rotations[node * 4u + component]));
        opposite = fmaxf(opposite,
                         fabsf(left->rotations[node * 4u + component] + right->rotations[node * 4u + component]));
    }
    return fmaxf(distance, fminf(same, opposite));
}

/* The pose's palette for the skin (true when it could be sampled), over a sentinel. */
static bool pose_palette(const BTBHGPUAnimationPose *pose, uint32_t skin, float *matrices, uint32_t joint_count) {
    fill_sentinel(matrices, (size_t)joint_count * 16u);
    return btbh_gpu_animation_pose_sample_skin(pose, skin, matrices, joint_count);
}

static uint64_t pose_serial(const BTBHGPUAnimationPose *pose) {
    BTBHGPUBonePaletteKey key;
    CHECK(btbh_gpu_bone_palette_key(NULL, pose, 0u, 0.0f, 0u, 1u, &key));
    return key.serial;
}

static float max_difference(const float *left, const float *right, size_t count) {
    float largest = 0.0f;
    for (size_t index = 0u; index < count; index += 1u) {
        largest = fmaxf(largest, fabsf(left[index] - right[index]));
    }
    return largest;
}

/* A plain pose of the samples (set_samples). */
static BTBHGPUAnimationPose *plain_pose(
    const BTBHGPUAnimationLibrary *library,
    const uint32_t *clips,
    const float *times,
    const float *weights,
    uint32_t count
) {
    BTBHGPUAnimationPose *pose = btbh_gpu_animation_pose_create(library);
    CHECK(pose != NULL);
    CHECK(btbh_gpu_animation_pose_set_samples(pose, clips, times, weights, count) == 1u);
    return pose;
}

/* ------------------------------------------------------------------ identity */

/* Blends of one to eight samples through set_samples, set_layered_samples with NULL ids and with every id 0, and the
   last again after setting masks 1..7 that no sample names: the same palettes to the bit for every skin, the same key.
   Returns the palettes compared. */
static uint32_t test_identity(const char *name) {
    char *path = fixture_path(name);
    uint32_t clip_count = 0u;
    BTBHGPUAnimationLibrary *library = load_library(path, &clip_count);
    const uint32_t node_count = btbh_gpu_animation_library_node_count(library);
    const uint32_t skin_count = btbh_gpu_animation_library_skin_count(library);
    CHECK(clip_count > 0u && node_count > 0u && skin_count > 0u);
    float *mask = malloc((size_t)node_count * sizeof(float));
    CHECK(mask != NULL);
    uint32_t compared = 0u;
    for (uint32_t count = 1u; count <= 8u; count += 1u) {
        uint32_t clips[8];
        float times[8];
        float weights[8];
        const uint32_t zeros[8] = {0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u};
        for (uint32_t sample = 0u; sample < count; sample += 1u) {
            clips[sample] = (sample * 5u + count) % clip_count;
            times[sample] = 0.07f + 0.31f * (float)sample + 0.113f * (float)count;
            /* A zero weight among them from three samples on. */
            weights[sample] = sample == 2u ? 0.0f : 0.15f + 0.21f * (float)((sample * 3u + count) % 5u);
        }
        BTBHGPUAnimationPose *plain = btbh_gpu_animation_pose_create(library);
        BTBHGPUAnimationPose *null_ids = btbh_gpu_animation_pose_create(library);
        BTBHGPUAnimationPose *zero_ids = btbh_gpu_animation_pose_create(library);
        CHECK(plain != NULL && null_ids != NULL && zero_ids != NULL);
        CHECK(btbh_gpu_animation_pose_set_samples(plain, clips, times, weights, count) == 1u);
        CHECK(btbh_gpu_animation_pose_set_layered_samples(null_ids, clips, times, weights, NULL, count) == 1u);
        CHECK(btbh_gpu_animation_pose_set_layered_samples(zero_ids, clips, times, weights, zeros, count) == 1u);
        for (uint32_t pass = 0u; pass < 2u; pass += 1u) {
            if (pass == 1u) {
                /* Masks set, none named: nothing changes, the serial included. */
                const uint64_t serial = pose_serial(zero_ids);
                for (uint32_t mask_id = 1u; mask_id < BTBH_GPU_ANIMATION_POSE_MASK_CAPACITY; mask_id += 1u) {
                    for (uint32_t node = 0u; node < node_count; node += 1u) {
                        mask[node] = (float)((node * 7u + mask_id * 3u) % 5u) * 0.25f;
                    }
                    CHECK(btbh_gpu_animation_pose_set_mask(zero_ids, mask_id, mask, node_count) == 1u);
                }
                CHECK(pose_serial(zero_ids) == serial);
                CHECK(btbh_gpu_animation_pose_set_layered_samples(zero_ids, clips, times, weights, zeros, count) ==
                      1u);
                CHECK(pose_serial(zero_ids) == serial);
            }
            for (uint32_t skin = 0u; skin < skin_count; skin += 1u) {
                const uint32_t joint_count = btbh_gpu_animation_library_skin_joint_count(library, skin);
                if (joint_count == 0u) {
                    continue;
                }
                float *expected = malloc((size_t)joint_count * 16u * sizeof(float));
                float *actual = malloc((size_t)joint_count * 16u * sizeof(float));
                CHECK(expected != NULL && actual != NULL);
                const bool expected_ok = pose_palette(plain, skin, expected, joint_count);
                CHECK(pose_palette(null_ids, skin, actual, joint_count) == expected_ok);
                CHECK(same_bits(expected, actual, (size_t)joint_count * 16u));
                CHECK(pose_palette(zero_ids, skin, actual, joint_count) == expected_ok);
                CHECK(same_bits(expected, actual, (size_t)joint_count * 16u));
                if (count == 1u) {
                    /* One sample is the library's palette. */
                    float *library_palette = malloc((size_t)joint_count * 16u * sizeof(float));
                    CHECK(library_palette != NULL);
                    fill_sentinel(library_palette, (size_t)joint_count * 16u);
                    CHECK(btbh_gpu_animation_library_sample_skin(
                              library, clips[0], times[0], skin, library_palette, joint_count) == expected_ok);
                    CHECK(same_bits(expected, library_palette, (size_t)joint_count * 16u));
                    free(library_palette);
                }
                compared += 3u;
                free(actual);
                free(expected);
            }
            BTBHGPUBonePaletteKey plain_key;
            BTBHGPUBonePaletteKey zero_key;
            CHECK(btbh_gpu_bone_palette_key(NULL, plain, 0u, 0.0f, 0u, 1u, &plain_key));
            CHECK(btbh_gpu_bone_palette_key(NULL, zero_ids, 0u, 0.0f, 0u, 1u, &zero_key));
            CHECK(plain_key.animation_index == zero_key.animation_index);
            CHECK(plain_key.time_bits == zero_key.time_bits);
            CHECK((count == 1u) == (plain_key.serial == zero_key.serial));
        }
        /* The same samples again through each call: the serial stays (ids NULL and ids 0 are one blend). */
        const uint64_t serial = pose_serial(plain);
        CHECK(btbh_gpu_animation_pose_set_layered_samples(plain, clips, times, weights, zeros, count) == 1u);
        CHECK(pose_serial(plain) == serial);
        CHECK(btbh_gpu_animation_pose_set_layered_samples(plain, clips, times, weights, NULL, count) == 1u);
        CHECK(pose_serial(plain) == serial);
        btbh_gpu_animation_pose_destroy(zero_ids);
        btbh_gpu_animation_pose_destroy(null_ids);
        btbh_gpu_animation_pose_destroy(plain);
    }
    free(mask);
    btbh_gpu_animation_library_destroy(library);
    free(path);
    return compared;
}

/* ------------------------------------------------------------------ the rules */

/* Mask ids on the rig's pose. */
enum {
    MASK_UPPER = 1, /* 1 from the chest up, 0.5 on the spine, 0 on the root, pelvis and legs */
    MASK_ALL = 2,   /* every node 1 */
    MASK_NONE = 3,  /* every node 0 */
    MASK_HALF = 4   /* every node 0.5 */
};

static const float upper_mask[RIG_NODE_COUNT] = {
    0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.5f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f
};

static void set_rig_masks(BTBHGPUAnimationPose *pose) {
    float all[RIG_NODE_COUNT];
    float none[RIG_NODE_COUNT];
    float half[RIG_NODE_COUNT];
    for (uint32_t node = 0u; node < RIG_NODE_COUNT; node += 1u) {
        all[node] = 1.0f;
        none[node] = 0.0f;
        half[node] = 0.5f;
    }
    CHECK(btbh_gpu_animation_pose_set_mask(pose, MASK_UPPER, upper_mask, RIG_NODE_COUNT) == 1u);
    CHECK(btbh_gpu_animation_pose_set_mask(pose, MASK_ALL, all, RIG_NODE_COUNT) == 1u);
    CHECK(btbh_gpu_animation_pose_set_mask(pose, MASK_NONE, none, RIG_NODE_COUNT) == 1u);
    CHECK(btbh_gpu_animation_pose_set_mask(pose, MASK_HALF, half, RIG_NODE_COUNT) == 1u);
}

/* True when the node and every ancestor have the upper mask's 0: its world matrix is the base's. */
static bool below_the_seam(uint32_t node) {
    for (int32_t at = (int32_t)node; at >= 0; at = rig_parents[at]) {
        if (upper_mask[at] != 0.0f) {
            return false;
        }
    }
    return true;
}

static BTBHGPUAnimationPose *rig_pose(
    const BTBHGPUAnimationLibrary *library,
    const uint32_t *clips,
    const float *times,
    const float *weights,
    const uint32_t *mask_ids,
    uint32_t count
) {
    BTBHGPUAnimationPose *pose = btbh_gpu_animation_pose_create(library);
    CHECK(pose != NULL);
    set_rig_masks(pose);
    CHECK(btbh_gpu_animation_pose_set_layered_samples(pose, clips, times, weights, mask_ids, count) == 1u);
    return pose;
}

static void test_rules(const BTBHGPUAnimationLibrary *library) {
    CHECK(btbh_gpu_animation_library_node_count(library) == RIG_NODE_COUNT);
    const uint32_t joint_count = btbh_gpu_animation_library_skin_joint_count(library, 0u);
    CHECK(joint_count == 11u);
    float expected[11 * 16];
    float actual[11 * 16];
    Locals base;
    Locals layer;
    Locals layered;

    /* The gait on mask 0, the dig over the upper body at strength 1. */
    const uint32_t clips[2] = {CLIP_WALK, CLIP_DIG};
    const float times[2] = {0.3f, 0.7f};
    const float full[2] = {1.0f, 1.0f};
    const uint32_t upper_ids[2] = {0u, MASK_UPPER};
    BTBHGPUAnimationPose *walk = plain_pose(library, &clips[0], &times[0], &full[0], 1u);
    BTBHGPUAnimationPose *dig = plain_pose(library, &clips[1], &times[1], &full[1], 1u);
    pose_locals(walk, &base);
    pose_locals(dig, &layer);
    BTBHGPUAnimationPose *pose = rig_pose(library, clips, times, full, upper_ids, 2u);
    pose_locals(pose, &layered);
    uint32_t differs = 0u;
    for (uint32_t node = 0u; node < RIG_NODE_COUNT; node += 1u) {
        if (upper_mask[node] == 1.0f) {
            CHECK(same_locals_at(&layered, &layer, node));
        } else if (upper_mask[node] == 0.0f) {
            CHECK(same_locals_at(&layered, &base, node));
        }
        differs += same_locals_at(&base, &layer, node) ? 0u : 1u;
    }
    /* Every node but the unanimated body differs between the clips. */
    CHECK(differs == RIG_NODE_COUNT - 1u);
    /* The palettes: the joints below the seam are the gait's to the bit, the others aren't. */
    CHECK(pose_palette(walk, 0u, expected, joint_count));
    CHECK(pose_palette(pose, 0u, actual, joint_count));
    for (uint32_t joint = 0u; joint < joint_count; joint += 1u) {
        const uint32_t node = (uint32_t)btbh_gpu_animation_library_skin_joint_node(library, 0u, joint);
        CHECK(same_bits(&expected[joint * 16u], &actual[joint * 16u], 16u) == below_the_seam(node));
    }
    btbh_gpu_animation_pose_destroy(pose);

    /* Mask 1 everywhere: the whole palette is the layer's; mask 0 everywhere: the base's. */
    const uint32_t all_ids[2] = {0u, MASK_ALL};
    pose = rig_pose(library, clips, times, full, all_ids, 2u);
    CHECK(pose_palette(dig, 0u, expected, joint_count));
    CHECK(pose_palette(pose, 0u, actual, joint_count));
    CHECK(same_bits(expected, actual, 11u * 16u));
    btbh_gpu_animation_pose_destroy(pose);
    const uint32_t none_ids[2] = {0u, MASK_NONE};
    pose = rig_pose(library, clips, times, full, none_ids, 2u);
    CHECK(pose_palette(walk, 0u, expected, joint_count));
    CHECK(pose_palette(pose, 0u, actual, joint_count));
    CHECK(same_bits(expected, actual, 11u * 16u));
    btbh_gpu_animation_pose_destroy(pose);

    /* Strength 0.5 at every node (the seam everywhere): halfway. */
    const uint32_t half_ids[2] = {0u, MASK_HALF};
    pose = rig_pose(library, clips, times, full, half_ids, 2u);
    pose_locals(pose, &layered);
    uint32_t slerped = 0u;
    for (uint32_t node = 0u; node < RIG_NODE_COUNT; node += 1u) {
        const float a = 1.0f * 0.5f;
        for (uint32_t component = 0u; component < 3u; component += 1u) {
            const float b = base.translations[node * 3u + component];
            const float l = layer.translations[node * 3u + component];
            CHECK(float_bits(layered.translations[node * 3u + component]) == float_bits(b + (l - b) * a));
            const float bs = base.scales[node * 3u + component];
            const float ls = layer.scales[node * 3u + component];
            CHECK(float_bits(layered.scales[node * 3u + component]) == float_bits(bs + (ls - bs) * a));
        }
        float rotation[4];
        btbh_gpu_animation_slerp_shortest(&base.rotations[node * 4u], &layer.rotations[node * 4u], a, rotation);
        CHECK(same_bits(&layered.rotations[node * 4u], rotation, 4u));
        const float *q = &base.rotations[node * 4u];
        const float *r = &layer.rotations[node * 4u];
        const float dot = fabsf(q[0] * r[0] + q[1] * r[1] + q[2] * r[2] + q[3] * r[3]);
        slerped += dot < 0.95f ? 1u : 0u;
    }
    /* Every animated node takes the slerp's sine branch, not its near-parallel lerp. */
    CHECK(slerped == RIG_NODE_COUNT - 1u);
    /* The translations at the root and pelvis and the scales at the chest and head are animated and differ. */
    CHECK(base.translations[RIG_PELVIS * 3u + 1u] != layer.translations[RIG_PELVIS * 3u + 1u]);
    CHECK(base.scales[RIG_HEAD * 3u] != layer.scales[RIG_HEAD * 3u]);
    btbh_gpu_animation_pose_destroy(pose);

    /* The upper mask's seam (the spine at 0.5) with the dig at 1: halfway there too. */
    pose = rig_pose(library, clips, times, full, upper_ids, 2u);
    pose_locals(pose, &layered);
    {
        float rotation[4];
        btbh_gpu_animation_slerp_shortest(&base.rotations[RIG_SPINE * 4u], &layer.rotations[RIG_SPINE * 4u], 0.5f,
                                          rotation);
        CHECK(same_bits(&layered.rotations[RIG_SPINE * 4u], rotation, 4u));
    }
    btbh_gpu_animation_pose_destroy(pose);

    /* The layer's weight eases to 0: continuous, no snap. */
    float walk_palette[11 * 16];
    float dig_strength_one[11 * 16];
    float previous[11 * 16];
    CHECK(pose_palette(walk, 0u, walk_palette, joint_count));
    pose = btbh_gpu_animation_pose_create(library);
    CHECK(pose != NULL);
    set_rig_masks(pose);
    float largest_step = 0.0f;
    const uint32_t steps = 256u;
    for (uint32_t step = 0u; step <= steps; step += 1u) {
        const float weights[2] = {1.0f, 1.0f - (float)step / (float)steps};
        CHECK(btbh_gpu_animation_pose_set_layered_samples(pose, clips, times, weights, upper_ids, 2u) == 1u);
        CHECK(pose_palette(pose, 0u, actual, joint_count));
        if (step == 0u) {
            (void)memcpy(dig_strength_one, actual, sizeof(actual));
        } else {
            largest_step = fmaxf(largest_step, max_difference(previous, actual, 11u * 16u));
        }
        (void)memcpy(previous, actual, sizeof(actual));
    }
    /* At weight 0 the base's bits. */
    CHECK(same_bits(previous, walk_palette, 11u * 16u));
    const float range = max_difference(dig_strength_one, walk_palette, 11u * 16u);
    CHECK(range > 0.1f);
    CHECK(largest_step <= 4.0f * range / (float)steps + 1e-5f);
    {
        const float weights[2] = {1.0f, 1e-6f};
        CHECK(btbh_gpu_animation_pose_set_layered_samples(pose, clips, times, weights, upper_ids, 2u) == 1u);
        CHECK(pose_palette(pose, 0u, actual, joint_count));
        CHECK(max_difference(actual, walk_palette, 11u * 16u) < 1e-5f);
        CHECK(!same_bits(actual, walk_palette, 11u * 16u));
        pose_locals(pose, &layered);
        for (uint32_t node = 0u; node < RIG_NODE_COUNT; node += 1u) {
            CHECK(locals_distance_at(&layered, &base, node) < 1e-5f);
        }
    }
    printf("ease to 0 over %u steps: largest palette step %.6f of a range %.6f; at 1e-6 within %.3g of the base\n",
           steps, (double)largest_step, (double)range, (double)max_difference(actual, walk_palette, 11u * 16u));
    btbh_gpu_animation_pose_destroy(pose);

    /* Strengths over 1 are capped: the dig at 1.5 is the dig outright where the mask is 1; two masked samples summing
       to 1.5 everywhere are their own blend's palette. */
    {
        const float heavy[2] = {1.0f, 1.5f};
        pose = rig_pose(library, clips, times, heavy, upper_ids, 2u);
        pose_locals(pose, &layered);
        for (uint32_t node = 0u; node < RIG_NODE_COUNT; node += 1u) {
            if (upper_mask[node] == 1.0f) {
                CHECK(same_locals_at(&layered, &layer, node));
            } else if (upper_mask[node] == 0.0f) {
                CHECK(same_locals_at(&layered, &base, node));
            }
        }
        /* The spine: 1.5 * 0.5 = 0.75 of the way. */
        float rotation[4];
        btbh_gpu_animation_slerp_shortest(&base.rotations[RIG_SPINE * 4u], &layer.rotations[RIG_SPINE * 4u], 0.75f,
                                          rotation);
        CHECK(same_bits(&layered.rotations[RIG_SPINE * 4u], rotation, 4u));
        btbh_gpu_animation_pose_destroy(pose);

        const uint32_t three_clips[3] = {CLIP_WALK, CLIP_DIG, CLIP_WAVE};
        const float three_times[3] = {0.3f, 0.7f, 0.2f};
        const float three_weights[3] = {1.0f, 0.8f, 0.7f};
        const uint32_t three_ids[3] = {0u, MASK_ALL, MASK_ALL};
        pose = rig_pose(library, three_clips, three_times, three_weights, three_ids, 3u);
        BTBHGPUAnimationPose *pair = plain_pose(library, &three_clips[1], &three_times[1], &three_weights[1], 2u);
        CHECK(pose_palette(pair, 0u, expected, joint_count));
        CHECK(pose_palette(pose, 0u, actual, joint_count));
        CHECK(same_bits(expected, actual, 11u * 16u));
        btbh_gpu_animation_pose_destroy(pair);
        btbh_gpu_animation_pose_destroy(pose);
    }

    /* No base: only masked samples. The base is the whole list's blend; where the mask is 0 its bits, nowhere the rest
       pose. The same with a sample on mask 0 whose weight is 0. */
    {
        const uint32_t pair_clips[2] = {CLIP_DIG, CLIP_WAVE};
        const float pair_times[2] = {0.7f, 0.2f};
        const float pair_weights[2] = {0.6f, 0.3f};
        const uint32_t pair_ids[2] = {MASK_UPPER, MASK_UPPER};
        BTBHGPUAnimationPose *whole = plain_pose(library, pair_clips, pair_times, pair_weights, 2u);
        Locals whole_locals;
        pose_locals(whole, &whole_locals);
        pose = rig_pose(library, pair_clips, pair_times, pair_weights, pair_ids, 2u);
        pose_locals(pose, &layered);
        for (uint32_t node = 0u; node < RIG_NODE_COUNT; node += 1u) {
            if (upper_mask[node] == 0.0f) {
                CHECK(same_locals_at(&layered, &whole_locals, node));
            }
            /* Where the layer reaches, it is the same blend. */
            CHECK(locals_distance_at(&layered, &whole_locals, node) < 1e-6f);
            if (node != RIG_BODY) {
                const float *q = &layered.rotations[node * 4u];
                CHECK(fabsf(q[3]) < 0.9999f);
            }
        }
        CHECK(pose_palette(whole, 0u, expected, joint_count));
        CHECK(pose_palette(pose, 0u, actual, joint_count));
        for (uint32_t joint = 0u; joint < joint_count; joint += 1u) {
            const uint32_t node = (uint32_t)btbh_gpu_animation_library_skin_joint_node(library, 0u, joint);
            if (below_the_seam(node)) {
                CHECK(same_bits(&expected[joint * 16u], &actual[joint * 16u], 16u));
            }
        }
        CHECK(max_difference(expected, actual, 11u * 16u) < 1e-5f);
        btbh_gpu_animation_pose_destroy(pose);
        btbh_gpu_animation_pose_destroy(whole);

        const float zero_base[2] = {0.0f, 0.6f};
        BTBHGPUAnimationPose *whole_list = plain_pose(library, clips, times, zero_base, 2u);
        pose_locals(whole_list, &whole_locals);
        pose = rig_pose(library, clips, times, zero_base, upper_ids, 2u);
        pose_locals(pose, &layered);
        for (uint32_t node = 0u; node < RIG_NODE_COUNT; node += 1u) {
            if (upper_mask[node] == 0.0f) {
                CHECK(same_locals_at(&layered, &whole_locals, node));
            }
            CHECK(locals_distance_at(&layered, &layer, node) < 1e-6f);
        }
        btbh_gpu_animation_pose_destroy(pose);
        btbh_gpu_animation_pose_destroy(whole_list);
    }

    /* One sample ignores its mask: the library's palette and key. */
    {
        pose = rig_pose(library, &clips[1], &times[1], &full[1], &upper_ids[1], 1u);
        CHECK(pose_palette(dig, 0u, expected, joint_count));
        CHECK(pose_palette(pose, 0u, actual, joint_count));
        CHECK(same_bits(expected, actual, 11u * 16u));
        BTBHGPUBonePaletteKey key;
        BTBHGPUBonePaletteKey library_key;
        CHECK(btbh_gpu_bone_palette_key(NULL, pose, 0u, 0.0f, 0u, 11u, &key));
        CHECK(btbh_gpu_bone_palette_key(library, NULL, CLIP_DIG, times[1], 0u, 11u, &library_key));
        CHECK(memcmp(&key, &library_key, sizeof(key)) == 0);
        pose_locals(pose, &layered);
        for (uint32_t node = 0u; node < RIG_NODE_COUNT; node += 1u) {
            CHECK(same_locals_at(&layered, &layer, node));
        }
        btbh_gpu_animation_pose_destroy(pose);
    }

    /* The locals the test reads are the palettes' own: a plain pose's through the layered code, to the bit. */
    {
        Locals walk_again;
        pose = rig_pose(library, clips, times, full, NULL, 2u);
        BTBHGPUAnimationPose *both = plain_pose(library, clips, times, full, 2u);
        pose_locals(pose, &layered);
        pose_locals(both, &walk_again);
        for (uint32_t node = 0u; node < RIG_NODE_COUNT; node += 1u) {
            CHECK(same_locals_at(&layered, &walk_again, node));
        }
        btbh_gpu_animation_pose_destroy(both);
        btbh_gpu_animation_pose_destroy(pose);
    }

    btbh_gpu_animation_pose_destroy(dig);
    btbh_gpu_animation_pose_destroy(walk);
}

/* ------------------------------------------------------------------ refusals and the serial */

static void test_refusals_and_serial(const BTBHGPUAnimationLibrary *library) {
    const uint32_t joint_count = 11u;
    float before[11 * 16];
    float after[11 * 16];
    BTBHGPUAnimationPose *pose = btbh_gpu_animation_pose_create(library);
    CHECK(pose != NULL);
    set_rig_masks(pose);
    const uint32_t clips[2] = {CLIP_WALK, CLIP_DIG};
    const float times[2] = {0.3f, 0.7f};
    const float weights[2] = {1.0f, 0.6f};
    const uint32_t ids[2] = {0u, MASK_UPPER};
    CHECK(btbh_gpu_animation_pose_set_layered_samples(pose, clips, times, weights, ids, 2u) == 1u);
    CHECK(pose_palette(pose, 0u, before, joint_count));
    uint64_t serial = pose_serial(pose);

    /* set_mask's refusals: the mask as it was (the same palette, the serial still; then its old bits set again
       change nothing). */
    float mask[RIG_NODE_COUNT + 1];
    float good[RIG_NODE_COUNT + 1];
    for (uint32_t node = 0u; node <= RIG_NODE_COUNT; node += 1u) {
        good[node] = node < RIG_NODE_COUNT ? upper_mask[node] : 0.0f;
        mask[node] = 0.25f;
    }
    CHECK(btbh_gpu_animation_pose_set_mask(NULL, MASK_UPPER, mask, RIG_NODE_COUNT) == 0u);
    CHECK(btbh_gpu_animation_pose_set_mask(NULL, MASK_UPPER, NULL, 0u) == 0u);
    CHECK(btbh_gpu_animation_pose_set_mask(pose, 0u, mask, RIG_NODE_COUNT) == 0u);
    CHECK(btbh_gpu_animation_pose_set_mask(pose, 0u, NULL, 0u) == 0u);
    CHECK(btbh_gpu_animation_pose_set_mask(pose, BTBH_GPU_ANIMATION_POSE_MASK_CAPACITY, mask, RIG_NODE_COUNT) == 0u);
    CHECK(btbh_gpu_animation_pose_set_mask(pose, BTBH_GPU_ANIMATION_POSE_MASK_CAPACITY, NULL, 0u) == 0u);
    CHECK(btbh_gpu_animation_pose_set_mask(pose, UINT32_MAX, mask, RIG_NODE_COUNT) == 0u);
    CHECK(btbh_gpu_animation_pose_set_mask(pose, MASK_UPPER, mask, RIG_NODE_COUNT - 1u) == 0u);
    CHECK(btbh_gpu_animation_pose_set_mask(pose, MASK_UPPER, mask, RIG_NODE_COUNT + 1u) == 0u);
    CHECK(btbh_gpu_animation_pose_set_mask(pose, MASK_UPPER, mask, 0u) == 0u);
    const float bad[] = {nan_value(), INFINITY, -INFINITY, -0.1f, 1.1f, 1.0000001f, -1e-30f};
    for (uint32_t index = 0u; index < sizeof(bad) / sizeof(bad[0]); index += 1u) {
        mask[RIG_CHEST] = bad[index];
        CHECK(btbh_gpu_animation_pose_set_mask(pose, MASK_UPPER, mask, RIG_NODE_COUNT) == 0u);
    }
    CHECK(pose_serial(pose) == serial);
    CHECK(pose_palette(pose, 0u, after, joint_count));
    CHECK(same_bits(before, after, 11u * 16u));
    CHECK(btbh_gpu_animation_pose_set_mask(pose, MASK_UPPER, good, RIG_NODE_COUNT) == 1u);
    CHECK(pose_serial(pose) == serial);

    /* set_layered_samples's refusals: the samples as they were. */
    {
        const uint32_t past_capacity[2] = {0u, BTBH_GPU_ANIMATION_POSE_MASK_CAPACITY};
        const uint32_t unset[2] = {0u, 5u};
        const uint32_t huge[2] = {UINT32_MAX, 0u};
        const uint32_t past_clips[2] = {CLIP_WALK, 3u};
        const float nan_time[2] = {0.3f, nan_value()};
        const float infinite_time[2] = {INFINITY, 0.7f};
        const float nan_weight[2] = {1.0f, nan_value()};
        const float infinite_weight[2] = {INFINITY, 0.6f};
        const float negative_weight[2] = {1.0f, -0.1f};
        const float zero_weights[2] = {0.0f, 0.0f};
        const float overflowing[2] = {3e38f, 3e38f};
        CHECK(btbh_gpu_animation_pose_set_layered_samples(NULL, clips, times, weights, ids, 2u) == 0u);
        CHECK(btbh_gpu_animation_pose_set_layered_samples(pose, clips, times, weights, past_capacity, 2u) == 0u);
        CHECK(btbh_gpu_animation_pose_set_layered_samples(pose, clips, times, weights, unset, 2u) == 0u);
        CHECK(btbh_gpu_animation_pose_set_layered_samples(pose, clips, times, weights, huge, 2u) == 0u);
        CHECK(btbh_gpu_animation_pose_set_layered_samples(pose, past_clips, times, weights, ids, 2u) == 0u);
        CHECK(btbh_gpu_animation_pose_set_layered_samples(pose, clips, nan_time, weights, ids, 2u) == 0u);
        CHECK(btbh_gpu_animation_pose_set_layered_samples(pose, clips, infinite_time, weights, ids, 2u) == 0u);
        CHECK(btbh_gpu_animation_pose_set_layered_samples(pose, clips, times, nan_weight, ids, 2u) == 0u);
        CHECK(btbh_gpu_animation_pose_set_layered_samples(pose, clips, times, infinite_weight, ids, 2u) == 0u);
        CHECK(btbh_gpu_animation_pose_set_layered_samples(pose, clips, times, negative_weight, ids, 2u) == 0u);
        CHECK(btbh_gpu_animation_pose_set_layered_samples(pose, clips, times, zero_weights, ids, 2u) == 0u);
        CHECK(btbh_gpu_animation_pose_set_layered_samples(pose, clips, times, overflowing, ids, 2u) == 0u);
        CHECK(btbh_gpu_animation_pose_set_layered_samples(pose, NULL, times, weights, ids, 2u) == 0u);
        CHECK(btbh_gpu_animation_pose_set_layered_samples(pose, clips, NULL, weights, ids, 2u) == 0u);
        CHECK(btbh_gpu_animation_pose_set_layered_samples(pose, clips, times, NULL, ids, 2u) == 0u);
        CHECK(btbh_gpu_animation_pose_set_layered_samples(pose, clips, times, weights, ids, 0u) == 0u);
        CHECK(btbh_gpu_animation_pose_set_samples(pose, clips, times, negative_weight, 2u) == 0u);
        CHECK(pose_serial(pose) == serial);
        CHECK(pose_palette(pose, 0u, after, joint_count));
        CHECK(same_bits(before, after, 11u * 16u));
    }

    /* The serial. The same samples and ids: it stays. */
    CHECK(btbh_gpu_animation_pose_set_layered_samples(pose, clips, times, weights, ids, 2u) == 1u);
    CHECK(pose_serial(pose) == serial);
    /* A mask set to the same bits, an unnamed mask changed or cleared: it stays. */
    CHECK(btbh_gpu_animation_pose_set_mask(pose, MASK_UPPER, upper_mask, RIG_NODE_COUNT) == 1u);
    CHECK(pose_serial(pose) == serial);
    CHECK(btbh_gpu_animation_pose_set_mask(pose, MASK_HALF, mask, RIG_NODE_COUNT) == 0u); /* mask[chest] is bad */
    mask[RIG_CHEST] = 0.75f;
    CHECK(btbh_gpu_animation_pose_set_mask(pose, MASK_HALF, mask, RIG_NODE_COUNT) == 1u);
    CHECK(pose_serial(pose) == serial);
    CHECK(btbh_gpu_animation_pose_set_mask(pose, 7u, NULL, 0u) == 1u); /* never set */
    CHECK(btbh_gpu_animation_pose_set_mask(pose, MASK_NONE, NULL, 0u) == 1u);
    CHECK(pose_serial(pose) == serial);
    CHECK(btbh_gpu_animation_pose_set_mask(pose, MASK_NONE, NULL, 5u) == 1u); /* cleared again */
    CHECK(pose_serial(pose) == serial);
    /* The named mask's bits change: it moves, and the palette with it. */
    float moved_mask[RIG_NODE_COUNT];
    (void)memcpy(moved_mask, upper_mask, sizeof(moved_mask));
    moved_mask[RIG_SPINE] = 0.25f;
    CHECK(btbh_gpu_animation_pose_set_mask(pose, MASK_UPPER, moved_mask, RIG_NODE_COUNT) == 1u);
    CHECK(pose_serial(pose) != serial);
    serial = pose_serial(pose);
    CHECK(pose_palette(pose, 0u, after, joint_count));
    CHECK(!same_bits(before, after, 11u * 16u));
    /* A bit only: -0 for +0 at the root. */
    moved_mask[RIG_ROOT] = -0.0f;
    CHECK(btbh_gpu_animation_pose_set_mask(pose, MASK_UPPER, moved_mask, RIG_NODE_COUNT) == 1u);
    CHECK(pose_serial(pose) != serial);
    serial = pose_serial(pose);
    /* The ids change, the rest the same: it moves. */
    const uint32_t other_ids[2] = {0u, MASK_HALF};
    CHECK(btbh_gpu_animation_pose_set_layered_samples(pose, clips, times, weights, other_ids, 2u) == 1u);
    CHECK(pose_serial(pose) != serial);
    serial = pose_serial(pose);
    /* Now MASK_UPPER isn't named: its change leaves the serial. */
    CHECK(btbh_gpu_animation_pose_set_mask(pose, MASK_UPPER, upper_mask, RIG_NODE_COUNT) == 1u);
    CHECK(pose_serial(pose) == serial);
    /* set_samples with the same samples: every id 0 now, so it moves; again, it stays. */
    CHECK(btbh_gpu_animation_pose_set_samples(pose, clips, times, weights, 2u) == 1u);
    CHECK(pose_serial(pose) != serial);
    serial = pose_serial(pose);
    CHECK(btbh_gpu_animation_pose_set_samples(pose, clips, times, weights, 2u) == 1u);
    CHECK(pose_serial(pose) == serial);
    /* No sample names a mask: none of them moves it. */
    CHECK(btbh_gpu_animation_pose_set_mask(pose, MASK_HALF, good, RIG_NODE_COUNT) == 1u);
    CHECK(pose_serial(pose) == serial);

    /* Clearing a named mask keeps the samples and moves the serial; the sample leaves the layer (its mask as 0
       everywhere: the base's palette); naming the cleared mask is refused. */
    CHECK(btbh_gpu_animation_pose_set_layered_samples(pose, clips, times, weights, ids, 2u) == 1u);
    serial = pose_serial(pose);
    CHECK(btbh_gpu_animation_pose_set_mask(pose, MASK_UPPER, NULL, 0u) == 1u);
    CHECK(pose_serial(pose) != serial);
    serial = pose_serial(pose);
    {
        BTBHGPUAnimationPose *walk = plain_pose(library, &clips[0], &times[0], &weights[0], 1u);
        CHECK(pose_palette(walk, 0u, before, joint_count));
        CHECK(pose_palette(pose, 0u, after, joint_count));
        CHECK(same_bits(before, after, 11u * 16u));
        btbh_gpu_animation_pose_destroy(walk);
    }
    CHECK(btbh_gpu_animation_pose_set_layered_samples(pose, clips, times, weights, ids, 2u) == 0u);
    CHECK(pose_serial(pose) == serial);
    CHECK(btbh_gpu_animation_pose_set_mask(pose, MASK_UPPER, upper_mask, RIG_NODE_COUNT) == 1u);
    CHECK(pose_serial(pose) != serial);
    CHECK(btbh_gpu_animation_pose_set_layered_samples(pose, clips, times, weights, ids, 2u) == 1u);

    btbh_gpu_animation_pose_destroy(pose);
    btbh_gpu_animation_pose_destroy(NULL);
}

/* ------------------------------------------------------------------ the skeleton queries */

static cgltf_data *parse_reference(const char *path) {
    cgltf_options options;
    (void)memset(&options, 0, sizeof(options));
    cgltf_data *data = NULL;
    cgltf_result result = cgltf_parse_file(&options, path, &data);
    if (result == cgltf_result_success) {
        result = cgltf_load_buffers(&options, data, path);
    }
    CHECK(result == cgltf_result_success);
    return data;
}

static void test_queries(const char *name) {
    char *path = fixture_path(name);
    BTBHGPUAnimationLibrary *library = load_library(path, NULL);
    cgltf_data *data = parse_reference(path);
    const uint32_t node_count = btbh_gpu_animation_library_node_count(library);
    CHECK(node_count == data->nodes_count);
    for (uint32_t node = 0u; node < node_count; node += 1u) {
        const char *node_name = btbh_gpu_animation_library_node_name(library, node);
        const char *expected_name = data->nodes[node].name;
        CHECK((node_name == NULL) == (expected_name == NULL));
        CHECK(node_name == NULL || strcmp(node_name, expected_name) == 0);
        const cgltf_node *parent = data->nodes[node].parent;
        const int32_t expected_parent = parent != NULL ? (int32_t)(parent - data->nodes) : -1;
        CHECK(btbh_gpu_animation_library_node_parent(library, node) == expected_parent);
    }
    CHECK(btbh_gpu_animation_library_node_name(library, node_count) == NULL);
    CHECK(btbh_gpu_animation_library_node_name(library, UINT32_MAX) == NULL);
    CHECK(btbh_gpu_animation_library_node_parent(library, node_count) == -1);
    CHECK(btbh_gpu_animation_library_node_parent(library, UINT32_MAX) == -1);
    const uint32_t skin_count = btbh_gpu_animation_library_skin_count(library);
    CHECK(skin_count == data->skins_count);
    for (uint32_t skin = 0u; skin < skin_count; skin += 1u) {
        const uint32_t joint_count = btbh_gpu_animation_library_skin_joint_count(library, skin);
        CHECK(joint_count == data->skins[skin].joints_count);
        for (uint32_t joint = 0u; joint < joint_count; joint += 1u) {
            const int32_t expected = (int32_t)(data->skins[skin].joints[joint] - data->nodes);
            CHECK(btbh_gpu_animation_library_skin_joint_node(library, skin, joint) == expected);
        }
        CHECK(btbh_gpu_animation_library_skin_joint_node(library, skin, joint_count) == -1);
    }
    CHECK(btbh_gpu_animation_library_skin_joint_count(library, skin_count) == 0u);
    CHECK(btbh_gpu_animation_library_skin_joint_node(library, skin_count, 0u) == -1);
    if (strcmp(name, "layered-rig.gltf") == 0) {
        /* The rig, as its generator wrote it. */
        CHECK(node_count == RIG_NODE_COUNT && skin_count == 1u);
        for (uint32_t node = 0u; node < RIG_NODE_COUNT; node += 1u) {
            const char *node_name = btbh_gpu_animation_library_node_name(library, node);
            CHECK(rig_names[node] == NULL ? node_name == NULL : strcmp(node_name, rig_names[node]) == 0);
            CHECK(btbh_gpu_animation_library_node_parent(library, node) == rig_parents[node]);
        }
        for (uint32_t joint = 0u; joint < 11u; joint += 1u) {
            CHECK(btbh_gpu_animation_library_skin_joint_node(library, 0u, joint) == rig_joints[joint]);
        }
    }
    cgltf_free(data);
    btbh_gpu_animation_library_destroy(library);
    free(path);
}

/* ------------------------------------------------------------------ the time per blend (a record) */

static void time_blends(const BTBHGPUAnimationLibrary *library) {
    const uint32_t clips[4] = {CLIP_WALK, CLIP_WALK, CLIP_DIG, CLIP_WAVE};
    const float times[4] = {0.3f, 0.8f, 0.7f, 0.2f};
    const float weights[4] = {0.7f, 0.3f, 0.6f, 0.4f};
    const uint32_t ids[4] = {0u, 0u, MASK_UPPER, MASK_UPPER};
    BTBHGPUAnimationPose *plain = btbh_gpu_animation_pose_create(library);
    BTBHGPUAnimationPose *layered = btbh_gpu_animation_pose_create(library);
    CHECK(plain != NULL && layered != NULL);
    set_rig_masks(layered);
    CHECK(btbh_gpu_animation_pose_set_samples(plain, clips, times, weights, 4u) == 1u);
    CHECK(btbh_gpu_animation_pose_set_layered_samples(layered, clips, times, weights, ids, 4u) == 1u);
    float palette[11 * 16];
    const uint32_t rounds = 10u;
    const uint32_t blends = 4000u;
    double best[2] = {1e30, 1e30};
    for (uint32_t round = 0u; round < rounds; round += 1u) {
        for (uint32_t turn = 0u; turn < 2u; turn += 1u) {
            /* Each first in every other round. */
            const uint32_t which = (round + turn) % 2u;
            const BTBHGPUAnimationPose *pose = which == 0u ? plain : layered;
            bool sampled = true;
            const uint64_t start = SDL_GetPerformanceCounter();
            for (uint32_t blend = 0u; blend < blends; blend += 1u) {
                sampled = btbh_gpu_animation_pose_sample_skin(pose, 0u, palette, 11u) && sampled;
            }
            const uint64_t elapsed = SDL_GetPerformanceCounter() - start;
            CHECK(sampled);
            const double microseconds =
                (double)elapsed * 1e6 / (double)SDL_GetPerformanceFrequency() / (double)blends;
            best[which] = microseconds < best[which] ? microseconds : best[which];
        }
    }
    printf("time per blend (layered-rig, 12 nodes, 4 samples, the palette of 11 joints; best of %u rounds of %u; a "
           "record, not a gate): plain %.3f us, layered (2 on mask 0, 2 on the upper mask) %.3f us\n",
           rounds, blends, best[0], best[1]);
    btbh_gpu_animation_pose_destroy(layered);
    btbh_gpu_animation_pose_destroy(plain);
}

int main(void) {
    /* A NULL library. */
    CHECK(btbh_gpu_animation_library_node_count(NULL) == 0u);
    CHECK(btbh_gpu_animation_library_node_name(NULL, 0u) == NULL);
    CHECK(btbh_gpu_animation_library_node_parent(NULL, 0u) == -1);
    CHECK(btbh_gpu_animation_library_skin_count(NULL) == 0u);
    CHECK(btbh_gpu_animation_library_skin_joint_count(NULL, 0u) == 0u);
    CHECK(btbh_gpu_animation_library_skin_joint_node(NULL, 0u, 0u) == -1);
#if !defined(BTBH_GPU_HAS_ANIMATION_POSE_LAYERS) || BTBH_GPU_HAS_ANIMATION_POSE_LAYERS != 1 || \
    BTBH_GPU_ANIMATION_POSE_MASK_CAPACITY != 8u
#error "BTBH_GPU_HAS_ANIMATION_POSE_LAYERS and a mask capacity of 8"
#endif

    static const char *const fixtures[] = {
        "layered-rig.gltf",
        "blended-animation.gltf",
        "root-after-children-skin.gltf",
        "skinned-quad.gltf",
        "skinned-two-part.gltf",
        "winding-cube-skinned.gltf",
        "animation-samplers.gltf",
    };
    uint32_t palettes = 0u;
    for (uint32_t index = 0u; index < sizeof(fixtures) / sizeof(fixtures[0]); index += 1u) {
        palettes += test_identity(fixtures[index]);
        test_queries(fixtures[index]);
    }
    printf("identity: %u palettes bit for bit over %u fixtures (1 to 8 samples, ids NULL and 0, masks set unnamed)\n",
           palettes, (unsigned)(sizeof(fixtures) / sizeof(fixtures[0])));

    char *path = fixture_path("layered-rig.gltf");
    uint32_t clip_count = 0u;
    BTBHGPUAnimationLibrary *library = load_library(path, &clip_count);
    CHECK(clip_count == 3u);
    test_rules(library);
    test_refusals_and_serial(library);
    time_blends(library);
    btbh_gpu_animation_library_destroy(library);
    free(path);

    printf("btbh_gpu_animation_layers_test: %u checks passed\n", check_count);
    return 0;
}
