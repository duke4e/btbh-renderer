/* Pose layers (since 0.30.0, RFC 0027): masks by node and a layer over the base, on the CPU.
 *
 * - Identity: set_samples, and set_layered_samples with NULL ids or every id 0, give the same palettes to the bit for
 *   blends of one to eight samples on every fixture with clips, also with masks set that no sample names, and the same
 *   kept-palette key. Through the layered code, with a mask of 0 at every node: every sample on it (no base), or one to
 *   eight on mask 0 and one more on it, give set_samples's palettes of the list, or of the one to eight, to the bit.
 *   Every palette compared is made: the blends use only clips and skins the library samples (animation-samplers.gltf
 *   refuses some); the refusals are checked apart, every pose refusing what set_samples refuses. A node with a matrix
 *   that a clip animates keeps the base's mark where the layer doesn't reach it.
 * - The rules, on Tests/Fixtures/layered-rig.gltf (a root, a pelvis with two legs, a spine and chest with two arms
 *   and a head; Walk and Dig move every joint differently, Wave two): a mask of 1 at strength 1 takes the layer
 *   outright and a mask of 0 keeps the base's bits; a strength of 0.5 lies halfway (translations and scales exactly,
 *   rotations by the shortest slerp); a layer weight of 1e-6 lands within 1e-5 of the base and the pose is continuous
 *   as the weight eases to 0; strengths over 1 are capped; with no base the whole list is the base; one sample ignores
 *   its mask.
 * - The base rule: the base never fades, so a base eased to 0 under a layer is flat and then jumps to the whole-list
 *   fallback; v2's composition (the base's sum w0 + d + h) eases every channel with no jump.
 * - The hemisphere: Tests/Fixtures/layered-rig-negated-dig.gltf (Dig's rotation keys as -q) gives the first file's
 *   palettes to the bit, its blends through the shortest slerp's flip.
 * - Refusals: each leaves the pose's samples or mask as they were. The serial: it moves when the samples (their ids
 *   included) or a named mask's bits change, and only then.
 * - The skeleton queries against cgltf's own reading of each fixture.
 * - Node overrides (since 0.46.0, Tests/Fixtures/layered-rig-bent.gltf): one sample with constants as a node's
 *   overrides gives the palettes, world matrices and local transforms of the clip whose channels hold them, to the bit
 *   (every part of two nodes, a rotation alone); the key (one sample's library key, its own serial with overrides, the
 *   same bits keeping it, samples and masks leaving the overrides), the refusals, clearing back to the plain pose's
 *   palette and key, overrides over a layered blend, and a matrix node posed from its parts.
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
    ) != 0u);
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
    return btbh_gpu_animation_pose_sample_skin(pose, skin, matrices, joint_count) != 0u;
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

/* What a fixture's library can sample. animation-samplers.gltf is a refusal fixture: some of its clips and skins give
   no palette (sample_skin refuses them). The identity checks blend only the clips that give a palette and compare only
   the skins that take one, so each comparison is of two palettes that were made; test_refusals_agree checks the
   refusals apart. */
typedef struct Samplable {
    uint32_t clips[16];    /* the clips that give some skin a palette, in order */
    uint32_t clip_count;
    uint32_t refused_clip; /* a clip that gives no skin a palette, or UINT32_MAX */
    bool skins[16];        /* the skins with joints that take a palette from such a clip */
    uint32_t refused_skin; /* the first skin with joints that takes none, or UINT32_MAX */
} Samplable;

static Samplable samplable(const BTBHGPUAnimationLibrary *library, uint32_t clip_count) {
    Samplable result;
    (void)memset(&result, 0, sizeof(result));
    result.refused_clip = UINT32_MAX;
    result.refused_skin = UINT32_MAX;
    const uint32_t skin_count = btbh_gpu_animation_library_skin_count(library);
    CHECK(clip_count <= 16u && skin_count <= 16u);
    for (uint32_t clip = 0u; clip < clip_count; clip += 1u) {
        bool any = false;
        for (uint32_t skin = 0u; skin < skin_count; skin += 1u) {
            const uint32_t joint_count = btbh_gpu_animation_library_skin_joint_count(library, skin);
            if (joint_count == 0u) {
                continue;
            }
            float *palette = malloc((size_t)joint_count * 16u * sizeof(float));
            CHECK(palette != NULL);
            any = btbh_gpu_animation_library_sample_skin(library, clip, 0.5f, skin, palette, joint_count) || any;
            free(palette);
        }
        if (any) {
            result.clips[result.clip_count] = clip;
            result.clip_count += 1u;
        } else if (result.refused_clip == UINT32_MAX) {
            result.refused_clip = clip;
        }
    }
    CHECK(result.clip_count > 0u);
    for (uint32_t skin = 0u; skin < skin_count; skin += 1u) {
        const uint32_t joint_count = btbh_gpu_animation_library_skin_joint_count(library, skin);
        if (joint_count == 0u) {
            continue;
        }
        float *palette = malloc((size_t)joint_count * 16u * sizeof(float));
        CHECK(palette != NULL);
        result.skins[skin] =
            btbh_gpu_animation_library_sample_skin(library, result.clips[0], 0.5f, skin, palette, joint_count);
        free(palette);
        if (!result.skins[skin] && result.refused_skin == UINT32_MAX) {
            result.refused_skin = skin;
        }
    }
    return result;
}

/* The identity checks' blend of `count` samples over the clips that give a palette (all of them on every fixture but
   animation-samplers.gltf): a zero weight among them from three samples on. */
static void identity_samples(
    uint32_t count,
    const Samplable *usable,
    uint32_t *clips,
    float *times,
    float *weights
) {
    for (uint32_t sample = 0u; sample < count; sample += 1u) {
        clips[sample] = usable->clips[(sample * 5u + count) % usable->clip_count];
        times[sample] = 0.07f + 0.31f * (float)sample + 0.113f * (float)count;
        weights[sample] = sample == 2u ? 0.0f : 0.15f + 0.21f * (float)((sample * 3u + count) % 5u);
    }
}

/* Blends of one to eight samples through set_samples, set_layered_samples with NULL ids and with every id 0, and the
   last again after setting masks 1..7 that no sample names: the same palettes to the bit for every skin, the same key.
   These poses name no mask, so they all run the plain blend: this pins the API's routing, not the layered code (see
   test_layered_identity). Every palette compared was made (each call returns 1). Returns the palettes compared. */
static uint32_t test_identity(const char *name) {
    char *path = fixture_path(name);
    uint32_t clip_count = 0u;
    BTBHGPUAnimationLibrary *library = load_library(path, &clip_count);
    const uint32_t node_count = btbh_gpu_animation_library_node_count(library);
    const uint32_t skin_count = btbh_gpu_animation_library_skin_count(library);
    CHECK(clip_count > 0u && node_count > 0u && skin_count > 0u);
    const Samplable usable = samplable(library, clip_count);
    float *mask = malloc((size_t)node_count * sizeof(float));
    CHECK(mask != NULL);
    uint32_t compared = 0u;
    for (uint32_t count = 1u; count <= 8u; count += 1u) {
        uint32_t clips[8];
        float times[8];
        float weights[8];
        const uint32_t zeros[8] = {0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u};
        identity_samples(count, &usable, clips, times, weights);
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
                if (joint_count == 0u || !usable.skins[skin]) {
                    continue;
                }
                float *expected = malloc((size_t)joint_count * 16u * sizeof(float));
                float *actual = malloc((size_t)joint_count * 16u * sizeof(float));
                CHECK(expected != NULL && actual != NULL);
                CHECK(pose_palette(plain, skin, expected, joint_count));
                CHECK(pose_palette(null_ids, skin, actual, joint_count));
                CHECK(same_bits(expected, actual, (size_t)joint_count * 16u));
                CHECK(pose_palette(zero_ids, skin, actual, joint_count));
                CHECK(same_bits(expected, actual, (size_t)joint_count * 16u));
                if (count == 1u) {
                    /* One sample is the library's palette. */
                    float *library_palette = malloc((size_t)joint_count * 16u * sizeof(float));
                    CHECK(library_palette != NULL);
                    fill_sentinel(library_palette, (size_t)joint_count * 16u);
                    CHECK(btbh_gpu_animation_library_sample_skin(
                        library, clips[0], times[0], skin, library_palette, joint_count));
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

/* The identity through the layered code. A pose with a masked sample and two or more samples runs it
   (btbh_gpu_animation_pose_sample_skin), so these name a mask of 0 at every node, and match set_samples's palettes to
   the bit for every skin:
   (a) two to eight samples, every one on that mask: no base (the whole list is the base) and the layer's strength 0 at
       every node; against set_samples of the same list;
   (b) one to eight samples on mask 0 and one more (clip, time and weight of its own) on that mask, in the middle of the
       list: the base is theirs and the layer's strength 0 at every node; against set_samples of the one to eight.
   Every palette compared was made (each call returns 1). Returns the palettes compared. */
static uint32_t test_layered_identity(const char *name) {
    enum { ZERO_MASK = 1 };
    char *path = fixture_path(name);
    uint32_t clip_count = 0u;
    BTBHGPUAnimationLibrary *library = load_library(path, &clip_count);
    const uint32_t node_count = btbh_gpu_animation_library_node_count(library);
    const uint32_t skin_count = btbh_gpu_animation_library_skin_count(library);
    const Samplable usable = samplable(library, clip_count);
    float *zero_mask = calloc(node_count, sizeof(float));
    CHECK(zero_mask != NULL);
    uint32_t compared = 0u;
    for (uint32_t count = 1u; count <= 8u; count += 1u) {
        uint32_t clips[8];
        float times[8];
        float weights[8];
        identity_samples(count, &usable, clips, times, weights);
        BTBHGPUAnimationPose *plain = plain_pose(library, clips, times, weights, count);

        /* (a) Every sample on the zero mask. */
        BTBHGPUAnimationPose *no_base = NULL;
        if (count >= 2u) {
            uint32_t ids[8];
            for (uint32_t sample = 0u; sample < count; sample += 1u) {
                ids[sample] = ZERO_MASK;
            }
            no_base = btbh_gpu_animation_pose_create(library);
            CHECK(no_base != NULL);
            CHECK(btbh_gpu_animation_pose_set_mask(no_base, ZERO_MASK, zero_mask, node_count) == 1u);
            CHECK(btbh_gpu_animation_pose_set_layered_samples(no_base, clips, times, weights, ids, count) == 1u);
        }

        /* (b) The samples on mask 0, and one more on the zero mask at `extra` (the first for one sample). */
        const uint32_t extra = count / 2u;
        uint32_t based_clips[9];
        float based_times[9];
        float based_weights[9];
        uint32_t based_ids[9];
        for (uint32_t sample = 0u, from = 0u; sample <= count; sample += 1u) {
            if (sample == extra) {
                based_clips[sample] = usable.clips[(count + 1u) % usable.clip_count];
                based_times[sample] = 0.5f;
                based_weights[sample] = 0.8f;
                based_ids[sample] = ZERO_MASK;
            } else {
                based_clips[sample] = clips[from];
                based_times[sample] = times[from];
                based_weights[sample] = weights[from];
                based_ids[sample] = 0u;
                from += 1u;
            }
        }
        BTBHGPUAnimationPose *based = btbh_gpu_animation_pose_create(library);
        CHECK(based != NULL);
        CHECK(btbh_gpu_animation_pose_set_mask(based, ZERO_MASK, zero_mask, node_count) == 1u);
        CHECK(btbh_gpu_animation_pose_set_layered_samples(
                  based, based_clips, based_times, based_weights, based_ids, count + 1u) == 1u);

        for (uint32_t skin = 0u; skin < skin_count; skin += 1u) {
            const uint32_t joint_count = btbh_gpu_animation_library_skin_joint_count(library, skin);
            if (joint_count == 0u || !usable.skins[skin]) {
                continue;
            }
            float *expected = malloc((size_t)joint_count * 16u * sizeof(float));
            float *actual = malloc((size_t)joint_count * 16u * sizeof(float));
            CHECK(expected != NULL && actual != NULL);
            CHECK(pose_palette(plain, skin, expected, joint_count));
            if (no_base != NULL) {
                CHECK(pose_palette(no_base, skin, actual, joint_count));
                CHECK(same_bits(expected, actual, (size_t)joint_count * 16u));
                compared += 1u;
            }
            CHECK(pose_palette(based, skin, actual, joint_count));
            CHECK(same_bits(expected, actual, (size_t)joint_count * 16u));
            compared += 1u;
            free(actual);
            free(expected);
        }
        btbh_gpu_animation_pose_destroy(based);
        btbh_gpu_animation_pose_destroy(no_base);
        btbh_gpu_animation_pose_destroy(plain);
    }
    free(zero_mask);
    btbh_gpu_animation_library_destroy(library);
    free(path);
    return compared;
}

/* A node with a matrix that a clip animates (not valid glTF; animation-samplers.gltf's arm, node 3, which only its
   "step" clip, 1, animates): the matrix poses it where no sample in the blend animates it. A masked sample the layer
   doesn't reach there leaves it to the base, its animated-node mark included: the base's palette to the bit. Where the
   layer reaches it, the clip's mark counts and the palette differs. */
static void test_matrix_node(void) {
    enum { ARM = 3, CLIP_LINEAR = 0, CLIP_STEP = 1, ARM_MASK = 1 };
    char *path = fixture_path("animation-samplers.gltf");
    BTBHGPUAnimationLibrary *library = load_library(path, NULL);
    const uint32_t node_count = btbh_gpu_animation_library_node_count(library);
    const uint32_t joint_count = btbh_gpu_animation_library_skin_joint_count(library, 0u);
    CHECK(joint_count == 5u && node_count == 7u);
    float none[7] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    float arm_only[7] = {0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f};
    const uint32_t clips[2] = {CLIP_LINEAR, CLIP_STEP};
    const float times[2] = {0.3f, 0.5f};
    const float weights[2] = {1.0f, 0.8f};
    const uint32_t ids[2] = {0u, ARM_MASK};
    float expected[5 * 16];
    float actual[5 * 16];
    BTBHGPUAnimationPose *base = plain_pose(library, clips, times, weights, 1u);
    CHECK(pose_palette(base, 0u, expected, joint_count));
    BTBHGPUAnimationPose *pose = btbh_gpu_animation_pose_create(library);
    CHECK(pose != NULL);
    CHECK(btbh_gpu_animation_pose_set_mask(pose, ARM_MASK, none, node_count) == 1u);
    CHECK(btbh_gpu_animation_pose_set_layered_samples(pose, clips, times, weights, ids, 2u) == 1u);
    CHECK(pose_palette(pose, 0u, actual, joint_count));
    CHECK(same_bits(expected, actual, 5u * 16u));
    CHECK(btbh_gpu_animation_pose_set_mask(pose, ARM_MASK, arm_only, node_count) == 1u);
    CHECK(pose_palette(pose, 0u, actual, joint_count));
    CHECK(max_difference(expected, actual, 5u * 16u) > 0.1f);
    btbh_gpu_animation_pose_destroy(pose);
    btbh_gpu_animation_pose_destroy(base);
    btbh_gpu_animation_library_destroy(library);
    free(path);
}

/* The refusals agree: where the library can't sample a clip or a skin (animation-samplers.gltf), every pose refuses
   it as set_samples does: set_samples, NULL ids, every id 0, every sample on a mask of 0 at every node (no base), and
   one sample on mask 0 with the other on that mask, both ways round. Checked for a refused clip in a blend of two over
   every skin with joints, and for each refused skin with a blend of two clips that give palettes. Returns the refused
   calls. */
static uint32_t test_refusals_agree(const char *name) {
    enum { ZERO_MASK = 1, POSES = 6 };
    char *path = fixture_path(name);
    uint32_t clip_count = 0u;
    BTBHGPUAnimationLibrary *library = load_library(path, &clip_count);
    const uint32_t node_count = btbh_gpu_animation_library_node_count(library);
    const uint32_t skin_count = btbh_gpu_animation_library_skin_count(library);
    const Samplable usable = samplable(library, clip_count);
    float *zero_mask = calloc(node_count, sizeof(float));
    CHECK(zero_mask != NULL);
    uint32_t refused = 0u;
    for (uint32_t kind = 0u; kind < 2u; kind += 1u) {
        /* kind 0: a refused clip after one that gives palettes, every skin; kind 1: two that give palettes, each refused
           skin. */
        const bool refused_clip = kind == 0u;
        if (refused_clip ? usable.refused_clip == UINT32_MAX : usable.refused_skin == UINT32_MAX) {
            continue;
        }
        const uint32_t clips[2] = {
            usable.clips[0],
            refused_clip ? usable.refused_clip : usable.clips[1u % usable.clip_count]
        };
        const float times[2] = {0.3f, 0.6f};
        const float weights[2] = {0.7f, 0.4f};
        const uint32_t zeros[2] = {0u, 0u};
        const uint32_t masked[2] = {ZERO_MASK, ZERO_MASK};
        const uint32_t base_first[2] = {0u, ZERO_MASK};
        const uint32_t base_second[2] = {ZERO_MASK, 0u};
        const uint32_t *const ids[POSES] = {NULL, NULL, zeros, masked, base_first, base_second};
        BTBHGPUAnimationPose *poses[POSES];
        for (uint32_t index = 0u; index < POSES; index += 1u) {
            poses[index] = btbh_gpu_animation_pose_create(library);
            CHECK(poses[index] != NULL);
            CHECK(btbh_gpu_animation_pose_set_mask(poses[index], ZERO_MASK, zero_mask, node_count) == 1u);
            if (index == 0u) {
                CHECK(btbh_gpu_animation_pose_set_samples(poses[index], clips, times, weights, 2u) == 1u);
            } else {
                CHECK(btbh_gpu_animation_pose_set_layered_samples(poses[index], clips, times, weights, ids[index], 2u) ==
                      1u);
            }
        }
        for (uint32_t skin = 0u; skin < skin_count; skin += 1u) {
            const uint32_t joint_count = btbh_gpu_animation_library_skin_joint_count(library, skin);
            if (joint_count == 0u || (!refused_clip && usable.skins[skin])) {
                continue;
            }
            float *palette = malloc((size_t)joint_count * 16u * sizeof(float));
            CHECK(palette != NULL);
            for (uint32_t index = 0u; index < POSES; index += 1u) {
                CHECK(!pose_palette(poses[index], skin, palette, joint_count));
                refused += 1u;
            }
            free(palette);
        }
        for (uint32_t index = 0u; index < POSES; index += 1u) {
            btbh_gpu_animation_pose_destroy(poses[index]);
        }
    }
    free(zero_mask);
    btbh_gpu_animation_library_destroy(library);
    free(path);
    return refused;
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

/* ------------------------------------------------------------------ the base rule and v2's composition */

/* v2's channels (RFC 0027's "How v2 would use it"): the gait w0, three digs d_i (d their sum), the hurt h, moving m. */
typedef struct Channels {
    float gait;
    float digs[3];
    float hurt;
    float moving;
} Channels;

/* The base is normalised among its own samples, so it never fades: under a layer, a base whose weight eases to 0
   holds its pose to the bit and then jumps to the whole-list fallback in the step into 0 (and when its last sample is
   dropped). v2's composition keeps the base's sum at w0 + d + h, so easing every channel moves the palette by small
   steps only. */
static void test_base_rule(const BTBHGPUAnimationLibrary *library) {
    const uint32_t joint_count = 11u;
    const uint32_t steps = 256u;
    float walk_palette[11 * 16];
    float expected[11 * 16];
    float actual[11 * 16];
    float previous[11 * 16];
    float flat[11 * 16];

    /* The bound: as in test_rules's ease, four times the dig's whole range (the upper mask at strength 1 against the
       gait) over the steps, each step moving a channel by at most 1 / steps. */
    const uint32_t clips[2] = {CLIP_WALK, CLIP_DIG};
    const float times[2] = {0.3f, 0.7f};
    const float full[2] = {1.0f, 1.0f};
    const uint32_t upper_ids[2] = {0u, MASK_UPPER};
    BTBHGPUAnimationPose *walk = plain_pose(library, &clips[0], &times[0], &full[0], 1u);
    CHECK(pose_palette(walk, 0u, walk_palette, joint_count));
    BTBHGPUAnimationPose *pose = rig_pose(library, clips, times, full, upper_ids, 2u);
    CHECK(pose_palette(pose, 0u, actual, joint_count));
    const float range = max_difference(actual, walk_palette, 11u * 16u);
    CHECK(range > 0.1f);
    const float bound = 4.0f * range / (float)steps;
    btbh_gpu_animation_pose_destroy(pose);
    btbh_gpu_animation_pose_destroy(walk);

    /* [Walk w on mask 0, Dig 0.6 on the upper mask], w eased from 1 to 0: flat to the bit (w / w is 1), then the
       step into 0 lands on the whole list's blend (set_samples's palette: its bits below the seam, and within rounding
       where the layer, the dig over a base that is the dig, still reaches). */
    pose = btbh_gpu_animation_pose_create(library);
    CHECK(pose != NULL);
    set_rig_masks(pose);
    float jump = 0.0f;
    for (uint32_t step = 0u; step <= steps; step += 1u) {
        const float weights[2] = {1.0f - (float)step / (float)steps, 0.6f};
        CHECK(btbh_gpu_animation_pose_set_layered_samples(pose, clips, times, weights, upper_ids, 2u) == 1u);
        CHECK(pose_palette(pose, 0u, actual, joint_count));
        if (step == 0u) {
            (void)memcpy(flat, actual, sizeof(actual));
        } else if (step < steps) {
            CHECK(same_bits(actual, flat, 11u * 16u));
        } else {
            jump = max_difference(previous, actual, 11u * 16u);
        }
        (void)memcpy(previous, actual, sizeof(actual));
    }
    {
        const float zero_base[2] = {0.0f, 0.6f};
        BTBHGPUAnimationPose *whole = plain_pose(library, clips, times, zero_base, 2u);
        CHECK(pose_palette(whole, 0u, expected, joint_count));
        for (uint32_t joint = 0u; joint < joint_count; joint += 1u) {
            const uint32_t node = (uint32_t)btbh_gpu_animation_library_skin_joint_node(library, 0u, joint);
            if (below_the_seam(node)) {
                CHECK(same_bits(&expected[joint * 16u], &previous[joint * 16u], 16u));
            }
        }
        CHECK(max_difference(expected, previous, 11u * 16u) < 1e-5f);
        btbh_gpu_animation_pose_destroy(whole);
    }
    /* The base's last sample dropped: the dig alone, which poses as its clip over the whole body. */
    CHECK(btbh_gpu_animation_pose_set_layered_samples(pose, &clips[1], &times[1], &full[1], &upper_ids[1], 1u) == 1u);
    CHECK(pose_palette(pose, 0u, actual, joint_count));
    const float dropped = max_difference(flat, actual, 11u * 16u);
    btbh_gpu_animation_pose_destroy(pose);
    /* A jump: at least half the dig's whole range in one step, many times the bound. */
    CHECK(jump > 0.5f * range);
    CHECK(dropped > 0.5f * range);

    /* v2's composition. The base (mask 0): the gait at w0 + (d + h) m, each dig at d_i (1 - m), the hurt at h (1 - m).
       The layer (the upper mask): each dig at d_i m, the hurt at h m. The base's sum is w0 + d + h. Every channel eased
       linearly between the states below, `steps` steps each, so a step moves a channel by at most 1 / steps. */
    static const Channels states[] = {
        {1.0f, {0.0f, 0.0f, 0.0f}, 0.0f, 1.0f}, /* walking */
        {0.0f, {1.0f, 0.0f, 0.0f}, 0.0f, 1.0f}, /* digging while moving, the gait channel at 0 (the jump above) */
        {0.0f, {0.0f, 1.0f, 0.0f}, 0.0f, 1.0f}, /* another dig while moving */
        {0.0f, {0.0f, 1.0f, 0.0f}, 0.0f, 0.0f}, /* stops: the dig crosses from the layer to the base */
        {0.0f, {0.0f, 0.0f, 1.0f}, 0.5f, 0.0f}, /* the third dig and a hurt, standing */
        {0.0f, {0.0f, 0.0f, 0.4f}, 0.6f, 1.0f}, /* moves again */
        {1.0f, {0.0f, 0.0f, 0.0f}, 0.0f, 0.0f}, /* everything at once, back to the gait standing */
        {0.3f, {0.5f, 0.2f, 0.0f}, 0.1f, 0.6f}, /* everything at once */
        {1.0f, {0.0f, 0.0f, 0.0f}, 0.0f, 1.0f}, /* walking */
    };
    const uint32_t state_count = (uint32_t)(sizeof(states) / sizeof(states[0]));
    enum { SAMPLES = 9 };
    const uint32_t v2_clips[SAMPLES] = {
        CLIP_WALK, CLIP_DIG, CLIP_DIG, CLIP_DIG, CLIP_WAVE, CLIP_DIG, CLIP_DIG, CLIP_DIG, CLIP_WAVE
    };
    const float v2_times[SAMPLES] = {0.3f, 0.7f, 0.2f, 1.0f, 0.5f, 0.7f, 0.2f, 1.0f, 0.5f};
    const uint32_t v2_ids[SAMPLES] = {0u, 0u, 0u, 0u, 0u, MASK_UPPER, MASK_UPPER, MASK_UPPER, MASK_UPPER};
    pose = btbh_gpu_animation_pose_create(library);
    CHECK(pose != NULL);
    set_rig_masks(pose);
    float largest = 0.0f;
    uint32_t gait_at_zero = 0u;
    for (uint32_t state = 0u; state + 1u < state_count; state += 1u) {
        const Channels *from = &states[state];
        const Channels *to = &states[state + 1u];
        for (uint32_t step = state == 0u ? 0u : 1u; step <= steps; step += 1u) {
            const float t = (float)step / (float)steps;
            Channels c;
            c.gait = from->gait + (to->gait - from->gait) * t;
            for (uint32_t dig = 0u; dig < 3u; dig += 1u) {
                c.digs[dig] = from->digs[dig] + (to->digs[dig] - from->digs[dig]) * t;
            }
            c.hurt = from->hurt + (to->hurt - from->hurt) * t;
            c.moving = from->moving + (to->moving - from->moving) * t;
            const float d = c.digs[0] + c.digs[1] + c.digs[2];
            float weights[SAMPLES];
            weights[0] = c.gait + (d + c.hurt) * c.moving;
            for (uint32_t dig = 0u; dig < 3u; dig += 1u) {
                weights[1u + dig] = c.digs[dig] * (1.0f - c.moving);
                weights[5u + dig] = c.digs[dig] * c.moving;
            }
            weights[4] = c.hurt * (1.0f - c.moving);
            weights[8] = c.hurt * c.moving;
            /* The base never empties, also where the gait channel is 0 under a layer (where a base of the gait alone
               would jump). */
            CHECK(weights[0] + weights[1] + weights[2] + weights[3] + weights[4] > 0.0f);
            gait_at_zero += c.gait == 0.0f && (d + c.hurt) * c.moving > 0.0f ? 1u : 0u;
            CHECK(btbh_gpu_animation_pose_set_layered_samples(pose, v2_clips, v2_times, weights, v2_ids, SAMPLES) ==
                  1u);
            CHECK(pose_palette(pose, 0u, actual, joint_count));
            if (state > 0u || step > 0u) {
                largest = fmaxf(largest, max_difference(previous, actual, 11u * 16u));
            }
            (void)memcpy(previous, actual, sizeof(actual));
        }
    }
    CHECK(gait_at_zero > steps);
    CHECK(largest <= bound);
    btbh_gpu_animation_pose_destroy(pose);
    printf("the base rule: a base eased to 0 under a 0.6 layer is flat, then jumps %.6f into 0 (%.6f with it "
           "dropped); v2's composition over %u eased states: largest palette step %.6f, bound %.6f (range %.6f)\n",
           (double)jump, (double)dropped, state_count, (double)largest, (double)bound, (double)range);
}

/* ------------------------------------------------------------------ the rotation hemisphere */

/* layered-rig-negated-dig.gltf is the rig with each of Dig's rotation keys written as -q (layered-rig.py
   --negate-dig). Walk and Dig's rotations then have a dot product below 0 where the first file's are above, so the
   blends take the shortest slerp's flip, which the first file never does. q and -q are one rotation: the palettes are
   the first file's to the bit. */
static void test_hemisphere(const BTBHGPUAnimationLibrary *library, const BTBHGPUAnimationLibrary *negated) {
    const uint32_t joint_count = 11u;
    float expected[11 * 16];
    float actual[11 * 16];
    const uint32_t clips[2] = {CLIP_WALK, CLIP_DIG};
    const float times[2] = {0.3f, 0.7f};
    const float full[2] = {1.0f, 1.0f};

    /* The files differ in Dig's rotations' signs only, and every animated node takes the flip: Walk and Dig's dot
       is above 0 in the first file, below 0 in the second. */
    {
        Locals walk;
        Locals dig;
        Locals negated_dig;
        BTBHGPUAnimationPose *walk_pose = plain_pose(library, &clips[0], &times[0], &full[0], 1u);
        BTBHGPUAnimationPose *dig_pose = plain_pose(library, &clips[1], &times[1], &full[1], 1u);
        BTBHGPUAnimationPose *negated_pose = plain_pose(negated, &clips[1], &times[1], &full[1], 1u);
        pose_locals(walk_pose, &walk);
        pose_locals(dig_pose, &dig);
        pose_locals(negated_pose, &negated_dig);
        for (uint32_t node = 0u; node < RIG_NODE_COUNT; node += 1u) {
            CHECK(same_bits(&dig.translations[node * 3u], &negated_dig.translations[node * 3u], 3u));
            CHECK(same_bits(&dig.scales[node * 3u], &negated_dig.scales[node * 3u], 3u));
            if (node == RIG_BODY) {
                CHECK(same_bits(&dig.rotations[node * 4u], &negated_dig.rotations[node * 4u], 4u));
                continue;
            }
            float dot = 0.0f;
            float negated_dot = 0.0f;
            for (uint32_t component = 0u; component < 4u; component += 1u) {
                const float q = dig.rotations[node * 4u + component];
                /* -q's value (a 0's sign may differ: the clip's own slerp between keys flips one of them). */
                CHECK(negated_dig.rotations[node * 4u + component] == -q);
                dot += walk.rotations[node * 4u + component] * q;
                negated_dot += walk.rotations[node * 4u + component] * negated_dig.rotations[node * 4u + component];
            }
            CHECK(dot > 0.0f && negated_dot < 0.0f);
        }
        btbh_gpu_animation_pose_destroy(negated_pose);
        btbh_gpu_animation_pose_destroy(dig_pose);
        btbh_gpu_animation_pose_destroy(walk_pose);
    }

    /* The plain blend of the two, and the dig over the gait on the upper mask and on the half mask at strengths from
       1e-6 to over 1: the first file's palettes to the bit. */
    {
        BTBHGPUAnimationPose *first = plain_pose(library, clips, times, full, 2u);
        BTBHGPUAnimationPose *second = plain_pose(negated, clips, times, full, 2u);
        CHECK(pose_palette(first, 0u, expected, joint_count));
        CHECK(pose_palette(second, 0u, actual, joint_count));
        CHECK(same_bits(expected, actual, 11u * 16u));
        btbh_gpu_animation_pose_destroy(second);
        btbh_gpu_animation_pose_destroy(first);
    }
    const float strengths[] = {1e-6f, 0.25f, 0.5f, 0.999f, 1.0f, 1.5f};
    const uint32_t layer_masks[2] = {MASK_UPPER, MASK_HALF};
    for (uint32_t which = 0u; which < 2u; which += 1u) {
        const uint32_t ids[2] = {0u, layer_masks[which]};
        for (uint32_t index = 0u; index < sizeof(strengths) / sizeof(strengths[0]); index += 1u) {
            const float weights[2] = {1.0f, strengths[index]};
            BTBHGPUAnimationPose *first = rig_pose(library, clips, times, weights, ids, 2u);
            BTBHGPUAnimationPose *second = rig_pose(negated, clips, times, weights, ids, 2u);
            CHECK(pose_palette(first, 0u, expected, joint_count));
            CHECK(pose_palette(second, 0u, actual, joint_count));
            CHECK(same_bits(expected, actual, 11u * 16u));
            btbh_gpu_animation_pose_destroy(second);
            btbh_gpu_animation_pose_destroy(first);
        }
    }

    /* Three samples and no base (the whole list is the base; the layer is 1.2 from the chest up, so outright, 0.75 at
       the spine and 0.3 below): the dig in the middle, then first. */
    {
        const uint32_t three_clips[2][3] = {{CLIP_WAVE, CLIP_DIG, CLIP_WALK}, {CLIP_DIG, CLIP_WALK, CLIP_WAVE}};
        const float three_times[2][3] = {{0.2f, 0.7f, 0.3f}, {0.7f, 0.3f, 0.2f}};
        const float three_weights[2][3] = {{0.4f, 0.5f, 0.3f}, {0.5f, 0.3f, 0.4f}};
        const uint32_t three_ids[2][3] = {{MASK_UPPER, MASK_UPPER, MASK_ALL}, {MASK_UPPER, MASK_ALL, MASK_UPPER}};
        for (uint32_t order = 0u; order < 2u; order += 1u) {
            BTBHGPUAnimationPose *first =
                rig_pose(library, three_clips[order], three_times[order], three_weights[order], three_ids[order], 3u);
            BTBHGPUAnimationPose *second =
                rig_pose(negated, three_clips[order], three_times[order], three_weights[order], three_ids[order], 3u);
            CHECK(pose_palette(first, 0u, expected, joint_count));
            CHECK(pose_palette(second, 0u, actual, joint_count));
            CHECK(same_bits(expected, actual, 11u * 16u));
            btbh_gpu_animation_pose_destroy(second);
            btbh_gpu_animation_pose_destroy(first);
        }
    }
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
                sampled = btbh_gpu_animation_pose_sample_skin(pose, 0u, palette, 11u) != 0u && sampled;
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

/* ------------------------------------------------------------------ node overrides (since 0.46.0) */

/* layered-rig-bent.gltf's clips: Walk, Walk with the Spine's and the Chest's channels constant, Walk with ShinL's
   rotation constant (layered-rig.py --bent). */
enum { BENT_WALK = 0, BENT_SPINE_CHEST = 1, BENT_SHIN = 2 };

/* The one key of the clip's channel on the node's path, as the file holds it (not normalised): `count` floats. */
static void bent_key(
    const cgltf_data *data,
    const char *clip,
    uint32_t node,
    cgltf_animation_path_type path,
    float *out,
    cgltf_size count
) {
    for (cgltf_size index = 0u; index < data->animations_count; index += 1u) {
        const cgltf_animation *animation = &data->animations[index];
        if (animation->name == NULL || strcmp(animation->name, clip) != 0) {
            continue;
        }
        for (cgltf_size channel = 0u; channel < animation->channels_count; channel += 1u) {
            const cgltf_animation_channel *at = &animation->channels[channel];
            if (at->target_node == &data->nodes[node] && at->target_path == path) {
                CHECK(at->sampler->output->count == 1u);
                CHECK(cgltf_accessor_read_float(at->sampler->output, 0u, out, count));
                return;
            }
        }
    }
    CHECK(false);
}

/* The pose's palette, world matrices and local transforms against the reference's, to the bit. */
static void expect_same_pose(const BTBHGPUAnimationPose *pose, const BTBHGPUAnimationPose *reference) {
    float expected[11u * 16u];
    float actual[11u * 16u];
    CHECK(pose_palette(reference, 0u, expected, 11u));
    CHECK(pose_palette(pose, 0u, actual, 11u));
    CHECK(same_bits(expected, actual, 11u * 16u));
    float expected_world[RIG_NODE_COUNT * 16u];
    float actual_world[RIG_NODE_COUNT * 16u];
    CHECK(btbh_gpu_animation_pose_world_matrices(reference, expected_world, RIG_NODE_COUNT) == 1u);
    CHECK(btbh_gpu_animation_pose_world_matrices(pose, actual_world, RIG_NODE_COUNT) == 1u);
    CHECK(same_bits(expected_world, actual_world, RIG_NODE_COUNT * 16u));
    float one_world[16];
    CHECK(btbh_gpu_animation_pose_node_world_matrix(pose, RIG_HEAD, one_world) == 1u);
    CHECK(same_bits(&expected_world[RIG_HEAD * 16u], one_world, 16u));
    Locals expected_locals;
    Locals actual_locals;
    pose_locals(reference, &expected_locals);
    pose_locals(pose, &actual_locals);
    for (uint32_t node = 0u; node < RIG_NODE_COUNT; node += 1u) {
        CHECK(same_locals_at(&expected_locals, &actual_locals, node));
    }
}

static bool same_key(const BTBHGPUBonePaletteKey *left, const BTBHGPUBonePaletteKey *right) {
    return left->serial == right->serial && left->animation_index == right->animation_index &&
        left->time_bits == right->time_bits && left->skin_index == right->skin_index &&
        left->joint_count == right->joint_count;
}

static BTBHGPUBonePaletteKey palette_key(const BTBHGPUAnimationPose *pose) {
    BTBHGPUBonePaletteKey key;
    CHECK(btbh_gpu_bone_palette_key(NULL, pose, 0u, 0.0f, 0u, 11u, &key));
    return key;
}

/* An overridden node with a matrix (animation-samplers.gltf's arm, which the linear clip doesn't animate) is posed from
   its parts: its translation over its parent, its matrix's rotation gone. */
static void test_override_matrix_node(void) {
    enum { SPINE = 1, ARM = 3, CLIP_LINEAR = 0 };
    char *path = fixture_path("animation-samplers.gltf");
    BTBHGPUAnimationLibrary *library = load_library(path, NULL);
    const uint32_t node_count = btbh_gpu_animation_library_node_count(library);
    CHECK(node_count == 7u);
    const uint32_t clip = CLIP_LINEAR;
    const float time = 0.3f;
    const float one = 1.0f;
    BTBHGPUAnimationPose *pose = plain_pose(library, &clip, &time, &one, 1u);
    float plain[7u * 16u];
    float bent[7u * 16u];
    CHECK(btbh_gpu_animation_pose_world_matrices(pose, plain, node_count) == 1u);
    const uint32_t arm = ARM;
    const float translation[3] = {0.1f, 0.2f, 0.3f};
    CHECK(btbh_gpu_animation_pose_set_node_overrides(pose, &arm, translation, NULL, NULL, 1u) == 1u);
    CHECK(btbh_gpu_animation_pose_world_matrices(pose, bent, node_count) == 1u);
    /* Its parent's world matrix times a translation. */
    const float *parent = &plain[SPINE * 16u];
    float expected[16];
    (void)memcpy(expected, parent, sizeof(expected));
    for (uint32_t row = 0u; row < 4u; row += 1u) {
        expected[12u + row] = parent[row] * translation[0] + parent[4u + row] * translation[1] +
            parent[8u + row] * translation[2] + parent[12u + row];
    }
    CHECK(max_difference(expected, &bent[ARM * 16u], 16u) < 1e-5f);
    CHECK(max_difference(&plain[ARM * 16u], &bent[ARM * 16u], 16u) > 0.01f);
    for (uint32_t node = 0u; node < node_count; node += 1u) {
        if (node != ARM) {
            CHECK(same_bits(&plain[node * 16u], &bent[node * 16u], 16u));
        }
    }
    btbh_gpu_animation_pose_destroy(pose);
    btbh_gpu_animation_library_destroy(library);
    free(path);
}

static void test_node_overrides(void) {
#if !defined(BTBH_GPU_HAS_ANIMATION_POSE_NODE_OVERRIDES) || BTBH_GPU_HAS_ANIMATION_POSE_NODE_OVERRIDES != 1
#error "BTBH_GPU_HAS_ANIMATION_POSE_NODE_OVERRIDES"
#endif
    char *path = fixture_path("layered-rig-bent.gltf");
    uint32_t clip_count = 0u;
    BTBHGPUAnimationLibrary *library = load_library(path, &clip_count);
    CHECK(clip_count == 3u);
    CHECK(btbh_gpu_animation_library_node_count(library) == RIG_NODE_COUNT);
    CHECK(btbh_gpu_animation_library_skin_joint_count(library, 0u) == 11u);
    cgltf_data *data = parse_reference(path);
    const uint32_t bent_nodes[2] = {RIG_SPINE, RIG_CHEST};
    float bent_translations[6];
    float bent_rotations[8];
    float bent_scales[6];
    for (uint32_t index = 0u; index < 2u; index += 1u) {
        bent_key(data, "WalkBent", bent_nodes[index], cgltf_animation_path_type_translation,
            &bent_translations[index * 3u], 3u);
        bent_key(data, "WalkBent", bent_nodes[index], cgltf_animation_path_type_rotation,
            &bent_rotations[index * 4u], 4u);
        bent_key(data, "WalkBent", bent_nodes[index], cgltf_animation_path_type_scale, &bent_scales[index * 3u], 3u);
    }
    const uint32_t shin_node = RIG_SHIN_L;
    float shin_rotation[4];
    bent_key(data, "WalkShin", RIG_SHIN_L, cgltf_animation_path_type_rotation, shin_rotation, 4u);
    const uint32_t walk = BENT_WALK;
    const uint32_t bent = BENT_SPINE_CHEST;
    const uint32_t shin = BENT_SHIN;
    const float one = 1.0f;

    /* One sample with the constants as overrides poses as the clip whose channels hold them, to the bit: every part
       of two nodes, and a rotation alone (the other parts the blend's). Before, between and after the keys. */
    static const float times[] = {0.0f, 0.3f, 0.5f, 0.77f, 1.0f, 1.4f};
    uint32_t compared = 0u;
    for (uint32_t index = 0u; index < sizeof(times) / sizeof(times[0]); index += 1u) {
        BTBHGPUAnimationPose *pose = plain_pose(library, &walk, &times[index], &one, 1u);
        BTBHGPUAnimationPose *bent_reference = plain_pose(library, &bent, &times[index], &one, 1u);
        BTBHGPUAnimationPose *shin_reference = plain_pose(library, &shin, &times[index], &one, 1u);
        CHECK(btbh_gpu_animation_pose_set_node_overrides(
            pose, bent_nodes, bent_translations, bent_rotations, bent_scales, 2u) == 1u);
        expect_same_pose(pose, bent_reference);
        CHECK(btbh_gpu_animation_pose_set_node_overrides(pose, &shin_node, NULL, shin_rotation, NULL, 1u) == 1u);
        expect_same_pose(pose, shin_reference);
        compared += 2u;
        btbh_gpu_animation_pose_destroy(shin_reference);
        btbh_gpu_animation_pose_destroy(bent_reference);
        btbh_gpu_animation_pose_destroy(pose);
    }

    /* The key: one sample shares its library's key; with overrides its own serial; the same bits keep it; samples,
       masks and other overrides as below; cleared, the plain pose's palette and key again. */
    const float early = 0.3f;
    const float later = 0.6f;
    BTBHGPUAnimationPose *plain_early = plain_pose(library, &walk, &early, &one, 1u);
    BTBHGPUAnimationPose *plain_later = plain_pose(library, &walk, &later, &one, 1u);
    BTBHGPUAnimationPose *bent_early = plain_pose(library, &bent, &early, &one, 1u);
    BTBHGPUAnimationPose *bent_later = plain_pose(library, &bent, &later, &one, 1u);
    BTBHGPUAnimationPose *pose = plain_pose(library, &walk, &early, &one, 1u);
    const BTBHGPUBonePaletteKey plain_key = palette_key(plain_early);
    BTBHGPUBonePaletteKey key = palette_key(pose);
    CHECK(same_key(&plain_key, &key));
    CHECK(btbh_gpu_animation_pose_set_node_overrides(
        pose, bent_nodes, bent_translations, bent_rotations, bent_scales, 2u) == 1u);
    key = palette_key(pose);
    CHECK(key.serial != plain_key.serial && key.animation_index == UINT32_MAX);
    uint64_t serial = key.serial;
    CHECK(btbh_gpu_animation_pose_set_node_overrides(
        pose, bent_nodes, bent_translations, bent_rotations, bent_scales, 2u) == 1u);
    CHECK(pose_serial(pose) == serial);
    /* The same samples again: the same key, the overrides kept. */
    CHECK(btbh_gpu_animation_pose_set_samples(pose, &walk, &early, &one, 1u) == 1u);
    CHECK(pose_serial(pose) == serial);
    expect_same_pose(pose, bent_early);
    /* Other samples: a new key, the overrides kept. */
    CHECK(btbh_gpu_animation_pose_set_samples(pose, &walk, &later, &one, 1u) == 1u);
    CHECK(pose_serial(pose) != serial);
    serial = pose_serial(pose);
    expect_same_pose(pose, bent_later);
    /* A mask: the overrides kept (and a mask the samples don't name keeps the key). */
    float half[RIG_NODE_COUNT];
    for (uint32_t node = 0u; node < RIG_NODE_COUNT; node += 1u) {
        half[node] = 0.5f;
    }
    CHECK(btbh_gpu_animation_pose_set_mask(pose, MASK_HALF, half, RIG_NODE_COUNT) == 1u);
    CHECK(pose_serial(pose) == serial);
    expect_same_pose(pose, bent_later);
    /* Another value, another order, other parts: a new key each; back to the first bits: a new key again. */
    bent_translations[0] += 0.01f;
    CHECK(btbh_gpu_animation_pose_set_node_overrides(
        pose, bent_nodes, bent_translations, bent_rotations, bent_scales, 2u) == 1u);
    CHECK(pose_serial(pose) != serial);
    serial = pose_serial(pose);
    bent_translations[0] -= 0.01f;
    const uint32_t swapped_nodes[2] = {RIG_CHEST, RIG_SPINE};
    const float swapped_translations[6] = {bent_translations[3], bent_translations[4], bent_translations[5],
                                           bent_translations[0], bent_translations[1], bent_translations[2]};
    const float swapped_rotations[8] = {bent_rotations[4], bent_rotations[5], bent_rotations[6], bent_rotations[7],
                                        bent_rotations[0], bent_rotations[1], bent_rotations[2], bent_rotations[3]};
    const float swapped_scales[6] = {bent_scales[3], bent_scales[4], bent_scales[5],
                                     bent_scales[0], bent_scales[1], bent_scales[2]};
    CHECK(btbh_gpu_animation_pose_set_node_overrides(
        pose, swapped_nodes, swapped_translations, swapped_rotations, swapped_scales, 2u) == 1u);
    CHECK(pose_serial(pose) != serial);
    serial = pose_serial(pose);
    expect_same_pose(pose, bent_later);
    CHECK(btbh_gpu_animation_pose_set_node_overrides(pose, bent_nodes, NULL, bent_rotations, bent_scales, 2u) == 1u);
    CHECK(pose_serial(pose) != serial);
    CHECK(btbh_gpu_animation_pose_set_node_overrides(
        pose, bent_nodes, bent_translations, bent_rotations, bent_scales, 2u) == 1u);
    CHECK(pose_serial(pose) != serial);
    serial = pose_serial(pose);
    expect_same_pose(pose, bent_later);

    /* Refusals: each leaves the overrides and the key as they were. */
    const float not_a_number = nan_value();
    const uint32_t past = RIG_NODE_COUNT;
    const uint32_t twice[2] = {RIG_SPINE, RIG_SPINE};
    uint32_t too_many[RIG_NODE_COUNT + 1u];
    float many_translations[(RIG_NODE_COUNT + 1u) * 3u];
    for (uint32_t node = 0u; node <= RIG_NODE_COUNT; node += 1u) {
        too_many[node] = node % RIG_NODE_COUNT;
        many_translations[node * 3u] = many_translations[node * 3u + 1u] = many_translations[node * 3u + 2u] = 0.0f;
    }
    const float nan_translation[3] = {0.0f, not_a_number, 0.0f};
    const float infinite_scale[3] = {1.0f, 1.0f, INFINITY};
    const float zero_rotation[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    const float tiny_rotation[4] = {1e-7f, 0.0f, 0.0f, 0.0f};
    const float nan_rotation[4] = {0.0f, 0.0f, not_a_number, 1.0f};
    const uint32_t spine = RIG_SPINE;
    CHECK(btbh_gpu_animation_pose_set_node_overrides(NULL, bent_nodes, bent_translations, NULL, NULL, 2u) == 0u);
    CHECK(btbh_gpu_animation_pose_set_node_overrides(pose, &past, bent_translations, NULL, NULL, 1u) == 0u);
    CHECK(btbh_gpu_animation_pose_set_node_overrides(pose, twice, bent_translations, NULL, NULL, 2u) == 0u);
    CHECK(btbh_gpu_animation_pose_set_node_overrides(
        pose, too_many, many_translations, NULL, NULL, RIG_NODE_COUNT + 1u) == 0u);
    CHECK(btbh_gpu_animation_pose_set_node_overrides(pose, bent_nodes, NULL, NULL, NULL, 2u) == 0u);
    CHECK(btbh_gpu_animation_pose_set_node_overrides(pose, &spine, nan_translation, NULL, NULL, 1u) == 0u);
    CHECK(btbh_gpu_animation_pose_set_node_overrides(pose, &spine, NULL, NULL, infinite_scale, 1u) == 0u);
    CHECK(btbh_gpu_animation_pose_set_node_overrides(pose, &spine, NULL, zero_rotation, NULL, 1u) == 0u);
    CHECK(btbh_gpu_animation_pose_set_node_overrides(pose, &spine, NULL, tiny_rotation, NULL, 1u) == 0u);
    CHECK(btbh_gpu_animation_pose_set_node_overrides(pose, &spine, NULL, nan_rotation, NULL, 1u) == 0u);
    CHECK(pose_serial(pose) == serial);
    expect_same_pose(pose, bent_later);
    /* Every node at once is taken. */
    CHECK(btbh_gpu_animation_pose_set_node_overrides(
        pose, too_many, many_translations, NULL, NULL, RIG_NODE_COUNT) == 1u);
    CHECK(pose_serial(pose) != serial);

    /* Cleared (node_count 0, or NULL nodes): the plain pose's palette and key, to the bit. */
    const BTBHGPUBonePaletteKey later_key = palette_key(plain_later);
    CHECK(btbh_gpu_animation_pose_set_node_overrides(pose, bent_nodes, bent_translations, NULL, NULL, 0u) == 1u);
    expect_same_pose(pose, plain_later);
    key = palette_key(pose);
    CHECK(same_key(&later_key, &key));
    CHECK(btbh_gpu_animation_pose_set_node_overrides(
        pose, bent_nodes, bent_translations, bent_rotations, bent_scales, 2u) == 1u);
    CHECK(btbh_gpu_animation_pose_set_node_overrides(pose, NULL, NULL, NULL, NULL, 2u) == 1u);
    expect_same_pose(pose, plain_later);
    key = palette_key(pose);
    CHECK(same_key(&later_key, &key));

    /* A blend: clearing none keeps its key; overrides set and cleared each move it. */
    const uint32_t two_clips[2] = {BENT_WALK, BENT_SHIN};
    const float two_times[2] = {0.3f, 0.8f};
    const float two_weights[2] = {1.0f, 0.5f};
    BTBHGPUAnimationPose *blend = plain_pose(library, two_clips, two_times, two_weights, 2u);
    serial = pose_serial(blend);
    CHECK(btbh_gpu_animation_pose_set_node_overrides(blend, NULL, NULL, NULL, NULL, 0u) == 1u);
    CHECK(pose_serial(blend) == serial);
    CHECK(btbh_gpu_animation_pose_set_node_overrides(blend, &spine, bent_translations, NULL, NULL, 1u) == 1u);
    CHECK(pose_serial(blend) != serial);
    serial = pose_serial(blend);
    CHECK(btbh_gpu_animation_pose_set_node_overrides(blend, NULL, NULL, NULL, NULL, 0u) == 1u);
    CHECK(pose_serial(blend) != serial);

    /* Layers: the overrides go over the layered blend, the other nodes its bits. */
    const uint32_t layered_clips[2] = {BENT_WALK, BENT_SHIN};
    const float layered_times[2] = {0.4f, 0.9f};
    const float layered_weights[2] = {1.0f, 0.7f};
    const uint32_t layered_ids[2] = {0u, MASK_UPPER};
    BTBHGPUAnimationPose *layered = rig_pose(library, layered_clips, layered_times, layered_weights, layered_ids, 2u);
    BTBHGPUAnimationPose *layered_bent =
        rig_pose(library, layered_clips, layered_times, layered_weights, layered_ids, 2u);
    CHECK(btbh_gpu_animation_pose_set_node_overrides(
        layered_bent, bent_nodes, bent_translations, bent_rotations, bent_scales, 2u) == 1u);
    Locals layered_locals;
    Locals layered_bent_locals;
    Locals bent_locals;
    pose_locals(layered, &layered_locals);
    pose_locals(layered_bent, &layered_bent_locals);
    pose_locals(bent_early, &bent_locals);
    for (uint32_t node = 0u; node < RIG_NODE_COUNT; node += 1u) {
        CHECK(same_locals_at(node == RIG_SPINE || node == RIG_CHEST ? &bent_locals : &layered_locals,
            &layered_bent_locals, node));
    }
    float layered_world[RIG_NODE_COUNT * 16u];
    float layered_bent_world[RIG_NODE_COUNT * 16u];
    CHECK(btbh_gpu_animation_pose_world_matrices(layered, layered_world, RIG_NODE_COUNT) == 1u);
    CHECK(btbh_gpu_animation_pose_world_matrices(layered_bent, layered_bent_world, RIG_NODE_COUNT) == 1u);
    for (uint32_t node = 0u; node < RIG_NODE_COUNT; node += 1u) {
        /* The legs and the pelvis keep their bits; the spine, the chest and what hangs off them move. */
        const bool moved = node == RIG_SPINE || node == RIG_CHEST || node == RIG_ARM_L || node == RIG_ARM_R ||
            node == RIG_HEAD;
        if (moved) {
            CHECK(max_difference(&layered_world[node * 16u], &layered_bent_world[node * 16u], 16u) > 1e-4f);
        } else {
            CHECK(same_bits(&layered_world[node * 16u], &layered_bent_world[node * 16u], 16u));
        }
    }

    btbh_gpu_animation_pose_destroy(layered_bent);
    btbh_gpu_animation_pose_destroy(layered);
    btbh_gpu_animation_pose_destroy(blend);
    btbh_gpu_animation_pose_destroy(pose);
    btbh_gpu_animation_pose_destroy(bent_later);
    btbh_gpu_animation_pose_destroy(bent_early);
    btbh_gpu_animation_pose_destroy(plain_later);
    btbh_gpu_animation_pose_destroy(plain_early);
    cgltf_free(data);
    btbh_gpu_animation_library_destroy(library);
    free(path);
    test_override_matrix_node();
    printf("node overrides: %u poses with overrides drawn as the clips holding their values, to the bit (palettes, "
           "world matrices, local transforms); keys, refusals, clearing, layers and a matrix node checked\n", compared);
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
        "layered-rig-bent.gltf",
        "blended-animation.gltf",
        "root-after-children-skin.gltf",
        "skinned-quad.gltf",
        "skinned-two-part.gltf",
        "winding-cube-skinned.gltf",
        "animation-samplers.gltf",
    };
    uint32_t palettes = 0u;
    uint32_t layered_palettes = 0u;
    uint32_t refusals = 0u;
    for (uint32_t index = 0u; index < sizeof(fixtures) / sizeof(fixtures[0]); index += 1u) {
        palettes += test_identity(fixtures[index]);
        layered_palettes += test_layered_identity(fixtures[index]);
        refusals += test_refusals_agree(fixtures[index]);
        test_queries(fixtures[index]);
    }
    /* animation-samplers.gltf's clips and skins that give no palette. */
    CHECK(refusals > 0u);
    test_matrix_node();
    printf("identity: %u palettes bit for bit over %u fixtures (1 to 8 samples, ids NULL and 0, masks set unnamed); "
           "through the layered code, %u (a mask of 0 everywhere: every sample on it, or one more sample on it); "
           "each palette made; %u refused calls agreeing (clips and skins the library can't sample)\n",
           palettes, (unsigned)(sizeof(fixtures) / sizeof(fixtures[0])), layered_palettes, refusals);

    char *path = fixture_path("layered-rig.gltf");
    char *negated_path = fixture_path("layered-rig-negated-dig.gltf");
    uint32_t clip_count = 0u;
    BTBHGPUAnimationLibrary *library = load_library(path, &clip_count);
    CHECK(clip_count == 3u);
    BTBHGPUAnimationLibrary *negated = load_library(negated_path, &clip_count);
    CHECK(clip_count == 3u);
    CHECK(btbh_gpu_animation_library_node_count(negated) == RIG_NODE_COUNT);
    test_rules(library);
    test_base_rule(library);
    test_hemisphere(library, negated);
    test_refusals_and_serial(library);
    test_node_overrides();
    time_blends(library);
    btbh_gpu_animation_library_destroy(negated);
    btbh_gpu_animation_library_destroy(library);
    free(negated_path);
    free(path);

    printf("btbh_gpu_animation_layers_test: %u checks passed\n", check_count);
    return 0;
}
