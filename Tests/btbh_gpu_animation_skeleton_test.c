/* Skeleton transforms (since 0.31.0) and the two animation test hooks made public, on the CPU.
 *
 * - Rest: each node's rest transform is cgltf's reading of the node to the bit (its translation, rotation and scale, or
 *   the identity's parts where it gives none or has a matrix), on the eight fixtures with clips; its local matrix
 *   (its matrix, or its parts through the library's arithmetic) is cgltf_node_transform_local's, and its world matrix
 *   at rest cgltf_node_transform_world's, within 1e-5 (cgltf composes in another order and doesn't normalise a
 *   rotation), and its parent's world matrix times its local matrix to the bit (the library's arithmetic, copied
 *   below). animation-samplers.gltf has two nodes with a matrix, one under a rotated and scaled parent. The rig's leg
 *   heights at rest.
 * - Clip names: btbh_gpu_animation_library_animation_name against cgltf's (NULL for an unnamed clip and past the clips).
 *   Tests/Fixtures/idle-clip.gltf lies on its back at rest and stands in its Idle clip: the foot's height found as v2
 *   finds it (the idle clip by name, at time 0) differs from the rest pose's.
 * - A clip at a time: every clip at seven times (before its keys, on them, past them): for each skin the library
 *   samples, each joint's node's world matrix times its inverse bind is the palette's matrix to the bit; a clip the
 *   library can't sample is refused at every node and gives no palette; a pose of that one sample gives the same world
 *   matrices to the bit.
 * - A pose: plain blends of one to four samples on every fixture, layered blends on the rig (a mask of the upper body
 *   and one of half at every node, strengths 1e-6 to 1.5, no base): the same against the pose's palette, and the pose's
 *   local transforms (btbh_gpu_animation_pose_sample_local_transforms) composed with the library's arithmetic give its
 *   world matrices to the bit.
 * - All nodes at once: btbh_gpu_animation_library_world_matrices and btbh_gpu_animation_pose_world_matrices give every
 *   node's _node_world_matrix to the bit, wherever the tests above call it, and refuse alike.
 * - Refusals: each returns 0 and leaves its outputs untouched.
 * - The hooks: their signatures are the public header's (uint8_t results). Their outputs over the fixtures are hashed
 *   (Tests/btbh_gpu_animation_hook_hash.h) and printed beside 0.30.0's value with the release UCRT: informational, not
 *   a gate, since the UCRT's acosf and sinf (the shortest slerp's) round differently in its debug build and may with
 *   another Windows or CPU. The palettes' bits are pinned by world x inverse bind = palette above. */
#undef NDEBUG

#include "btbh_gpu_internal.h"
#include "cgltf.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "btbh_gpu_animation_hook_hash.h"

#ifndef BTBH_GPU_FIXTURE_DIR
#error "BTBH_GPU_FIXTURE_DIR must be defined"
#endif

#if !defined(BTBH_GPU_HAS_ANIMATION_SKELETON_TRANSFORMS) || BTBH_GPU_HAS_ANIMATION_SKELETON_TRANSFORMS != 1 || \
    BTBH_GPU_ANIMATION_REST != 0xFFFFFFFFu
#error "BTBH_GPU_HAS_ANIMATION_SKELETON_TRANSFORMS and BTBH_GPU_ANIMATION_REST"
#endif

/* The hooks' signatures, as the public header declares them (a mismatch is an error under /W4 /WX and -Werror). */
typedef uint8_t (*SampleSkinHook)(const BTBHGPUAnimationPose *, uint32_t, float *, uint32_t);
typedef uint8_t (*SampleLocalTransformsHook)(const BTBHGPUAnimationPose *, float *, float *, float *, uint32_t);
static const SampleSkinHook sample_skin_hook = btbh_gpu_animation_pose_sample_skin;
static const SampleLocalTransformsHook sample_local_transforms_hook = btbh_gpu_animation_pose_sample_local_transforms;

/* The hooks' hash on 0.30.0 (d6e88048's btbh_gpu_model.c, MSVC 19.44 x64 /O2 /MD: the release UCRT, Windows 10 on this
   desktop's CPU), and on this branch there: see the hash's header. The debug UCRT (/MDd) gives 0x0038ce2792e48925 on
   both (the review's measurement). A record, not a gate. */
#define HOOK_HASH_0300_RELEASE_UCRT UINT64_C(0x921a5b2823baf6d4)
#define HOOK_HASH_CALLS 185u

static unsigned check_count;

#define CHECK(condition) \
    do { \
        check_count += 1u; \
        if (!(condition)) { \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition); \
            exit(1); \
        } \
    } while (0)

static const char *const fixtures[] = {
    "layered-rig.gltf",
    "blended-animation.gltf",
    "root-after-children-skin.gltf",
    "skinned-quad.gltf",
    "skinned-two-part.gltf",
    "winding-cube-skinned.gltf",
    "animation-samplers.gltf",
    "idle-clip.gltf",
};
#define FIXTURE_COUNT ((uint32_t)(sizeof(fixtures) / sizeof(fixtures[0])))

/* The rig's nodes and clips (layered-rig.gltf). */
enum {
    RIG_ROOT = 0,
    RIG_PELVIS = 1,
    RIG_THIGH_L = 2,
    RIG_SHIN_L = 3,
    RIG_THIGH_R = 4,
    RIG_SHIN_R = 5,
    RIG_SPINE = 6,
    RIG_NODE_COUNT = 12
};
enum { CLIP_WALK = 0, CLIP_DIG = 1, CLIP_WAVE = 2 };

static float largest_cgltf_difference;

static char *fixture_path(const char *name) {
    const size_t length = strlen(BTBH_GPU_FIXTURE_DIR) + 1u + strlen(name) + 1u;
    char *path = malloc(length);
    CHECK(path != NULL);
    (void)snprintf(path, length, "%s/%s", BTBH_GPU_FIXTURE_DIR, name);
    return path;
}

static BTBHGPUAnimationLibrary *load_library(const char *path, uint32_t *clip_count) {
    BTBHGPUAnimationLibraryReport report;
    (void)memset(&report, 0, sizeof(report));
    BTBHGPUAnimationLibrary *library = btbh_gpu_animation_library_load(path, &report);
    if (library == NULL) {
        fprintf(stderr, "could not load %s: %s\n", path, report.message);
    }
    CHECK(library != NULL);
    *clip_count = report.animation_count;
    return library;
}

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

static float nan_value(void) {
    const uint32_t bits = 0x7fc00000u;
    float value;
    (void)memcpy(&value, &bits, sizeof(value));
    return value;
}

static bool same_bits(const float *left, const float *right, size_t count) {
    return memcmp(left, right, count * sizeof(float)) == 0;
}

static void fill_sentinel(float *values, size_t count) {
    for (size_t index = 0u; index < count; index += 1u) {
        values[index] = -12345.0f;
    }
}

static bool is_sentinel(const float *values, size_t count) {
    for (size_t index = 0u; index < count; index += 1u) {
        if (values[index] != -12345.0f) {
            return false;
        }
    }
    return true;
}

/* Within 1e-5 of cgltf's (the largest difference is kept for the record). */
static bool near_cgltf(const float *actual, const float *expected, size_t count) {
    for (size_t index = 0u; index < count; index += 1u) {
        const float difference = fabsf(actual[index] - expected[index]);
        largest_cgltf_difference = fmaxf(largest_cgltf_difference, difference);
        if (!(difference <= 1e-5f)) {
            return false;
        }
    }
    return true;
}

/* ------------------------------------------------------------------ the library's arithmetic, copied */

/* btbh_gpu_animation_multiply_matrix (btbh_gpu_model.c): column-major, left times right. */
static void library_multiply(const float left[16], const float right[16], float output[16]) {
    float result[16];
    for (uint32_t column = 0u; column < 4u; column += 1u) {
        for (uint32_t row = 0u; row < 4u; row += 1u) {
            result[column * 4u + row] =
                left[row] * right[column * 4u] +
                left[4u + row] * right[column * 4u + 1u] +
                left[8u + row] * right[column * 4u + 2u] +
                left[12u + row] * right[column * 4u + 3u];
        }
    }
    (void)memcpy(output, result, sizeof(result));
}

/* btbh_gpu_animation_matrix_srt_quaternion (btbh_gpu_model.c): scale, then the normalised rotation, then the
   translation. */
static void library_srt(const float scale[3], const float rotation[4], const float translation[3], float output[16]) {
    const float length = sqrtf(
        rotation[0] * rotation[0] +
        rotation[1] * rotation[1] +
        rotation[2] * rotation[2] +
        rotation[3] * rotation[3]
    );
    if (length < 0.000001f) {
        memset(output, 0, sizeof(float) * 16u);
        output[0] = scale[0];
        output[5] = scale[1];
        output[10] = scale[2];
        output[12] = translation[0];
        output[13] = translation[1];
        output[14] = translation[2];
        output[15] = 1.0f;
        return;
    }
    const float inverse_length = 1.0f / length;
    const float qx = rotation[0] * inverse_length;
    const float qy = rotation[1] * inverse_length;
    const float qz = rotation[2] * inverse_length;
    const float qw = rotation[3] * inverse_length;
    const float qx2 = qx * qx;
    const float qy2 = qy * qy;
    const float qz2 = qz * qz;
    const float qxqy = qx * qy;
    const float qxqz = qx * qz;
    const float qxqw = qx * qw;
    const float qyqz = qy * qz;
    const float qyqw = qy * qw;
    const float qzqw = qz * qw;
    const float r00 = 1.0f - 2.0f * (qy2 + qz2);
    const float r01 = 2.0f * (qxqy - qzqw);
    const float r02 = 2.0f * (qxqz + qyqw);
    const float r10 = 2.0f * (qxqy + qzqw);
    const float r11 = 1.0f - 2.0f * (qx2 + qz2);
    const float r12 = 2.0f * (qyqz - qxqw);
    const float r20 = 2.0f * (qxqz - qyqw);
    const float r21 = 2.0f * (qyqz + qxqw);
    const float r22 = 1.0f - 2.0f * (qx2 + qy2);
    output[0] = r00 * scale[0];
    output[1] = r10 * scale[0];
    output[2] = r20 * scale[0];
    output[3] = 0.0f;
    output[4] = r01 * scale[1];
    output[5] = r11 * scale[1];
    output[6] = r21 * scale[1];
    output[7] = 0.0f;
    output[8] = r02 * scale[2];
    output[9] = r12 * scale[2];
    output[10] = r22 * scale[2];
    output[11] = 0.0f;
    output[12] = translation[0];
    output[13] = translation[1];
    output[14] = translation[2];
    output[15] = 1.0f;
}

/* Every node's world matrix from local transforms (3, 4 and 3 floats a node) as the library composes them: a node with
   a matrix that isn't marked animated keeps it. `world` holds 16 floats a node. */
static void compose_worlds(
    const cgltf_data *data,
    const float *translations,
    const float *rotations,
    const float *scales,
    const bool *animated,
    float *world
) {
    float *local = malloc(data->nodes_count * 16u * sizeof(float));
    bool *done = calloc(data->nodes_count, sizeof(bool));
    CHECK(local != NULL && done != NULL);
    for (size_t node = 0u; node < data->nodes_count; node += 1u) {
        if (data->nodes[node].has_matrix && !animated[node]) {
            (void)memcpy(&local[node * 16u], data->nodes[node].matrix, sizeof(float) * 16u);
        } else {
            library_srt(&scales[node * 3u], &rotations[node * 4u], &translations[node * 3u], &local[node * 16u]);
        }
    }
    /* Parents first: passes until every node is done (the fixtures have no cycle). */
    for (size_t pass = 0u; pass < data->nodes_count; pass += 1u) {
        for (size_t node = 0u; node < data->nodes_count; node += 1u) {
            const cgltf_node *parent = data->nodes[node].parent;
            if (done[node]) {
                continue;
            }
            if (parent == NULL) {
                (void)memcpy(&world[node * 16u], &local[node * 16u], sizeof(float) * 16u);
                done[node] = true;
            } else if (done[parent - data->nodes]) {
                library_multiply(&world[(size_t)(parent - data->nodes) * 16u], &local[node * 16u], &world[node * 16u]);
                done[node] = true;
            }
        }
    }
    for (size_t node = 0u; node < data->nodes_count; node += 1u) {
        CHECK(done[node]);
    }
    free(done);
    free(local);
}

/* The skin's inverse bind matrices as the library reads them (16 floats a joint; the identity without an accessor). */
static float *inverse_binds(const cgltf_skin *skin) {
    float *matrices = calloc(skin->joints_count * 16u, sizeof(float));
    CHECK(matrices != NULL);
    for (size_t joint = 0u; joint < skin->joints_count; joint += 1u) {
        if (skin->inverse_bind_matrices != NULL) {
            CHECK(cgltf_accessor_read_float(skin->inverse_bind_matrices, joint, &matrices[joint * 16u], 16u));
        } else {
            matrices[joint * 16u] = 1.0f;
            matrices[joint * 16u + 5u] = 1.0f;
            matrices[joint * 16u + 10u] = 1.0f;
            matrices[joint * 16u + 15u] = 1.0f;
        }
    }
    return matrices;
}

/* Each joint's node's world matrix times its inverse bind against the palette: the same bits. */
static bool palette_from_worlds(
    const cgltf_data *data,
    uint32_t skin,
    const float *world,
    const float *palette
) {
    const cgltf_skin *reference = &data->skins[skin];
    float *binds = inverse_binds(reference);
    bool same = true;
    for (size_t joint = 0u; joint < reference->joints_count; joint += 1u) {
        float product[16];
        library_multiply(&world[(size_t)(reference->joints[joint] - data->nodes) * 16u], &binds[joint * 16u], product);
        same = same && same_bits(product, &palette[joint * 16u], 16u);
    }
    free(binds);
    return same;
}

/* ------------------------------------------------------------------ all nodes at once */

static uint32_t all_node_calls;

/* btbh_gpu_animation_library_world_matrices (made) gives every node's per-node world matrix (`worlds`) to the bit, or
   (refused) leaves its output untouched; one matrix past the nodes stays untouched either way. */
static void check_library_all(
    const BTBHGPUAnimationLibrary *library,
    uint32_t animation_index,
    float time,
    const float *worlds,
    bool made
) {
    const uint32_t node_count = btbh_gpu_animation_library_node_count(library);
    float *all = malloc(((size_t)node_count + 1u) * 16u * sizeof(float));
    CHECK(all != NULL);
    fill_sentinel(all, ((size_t)node_count + 1u) * 16u);
    const uint8_t result = btbh_gpu_animation_library_world_matrices(library, animation_index, time, all, node_count);
    CHECK(result == (made ? 1u : 0u));
    CHECK(made ? same_bits(all, worlds, (size_t)node_count * 16u) : is_sentinel(all, (size_t)node_count * 16u));
    CHECK(is_sentinel(&all[(size_t)node_count * 16u], 16u));
    all_node_calls += 1u;
    free(all);
}

/* The same for btbh_gpu_animation_pose_world_matrices. */
static void check_pose_all(const BTBHGPUAnimationPose *pose, uint32_t node_count, const float *worlds, bool made) {
    float *all = malloc(((size_t)node_count + 1u) * 16u * sizeof(float));
    CHECK(all != NULL);
    fill_sentinel(all, ((size_t)node_count + 1u) * 16u);
    const uint8_t result = btbh_gpu_animation_pose_world_matrices(pose, all, node_count);
    CHECK(result == (made ? 1u : 0u));
    CHECK(made ? same_bits(all, worlds, (size_t)node_count * 16u) : is_sentinel(all, (size_t)node_count * 16u));
    CHECK(is_sentinel(&all[(size_t)node_count * 16u], 16u));
    all_node_calls += 1u;
    free(all);
}

/* ------------------------------------------------------------------ rest */

/* Returns the nodes with a matrix. */
static uint32_t test_rest(const char *name) {
    char *path = fixture_path(name);
    uint32_t clip_count = 0u;
    BTBHGPUAnimationLibrary *library = load_library(path, &clip_count);
    cgltf_data *data = parse_reference(path);
    const uint32_t node_count = btbh_gpu_animation_library_node_count(library);
    CHECK(node_count == data->nodes_count && node_count > 0u);
    float *translations = malloc((size_t)node_count * 10u * sizeof(float));
    float *world = malloc((size_t)node_count * 16u * sizeof(float));
    bool *animated = calloc(node_count, sizeof(bool));
    CHECK(translations != NULL && world != NULL && animated != NULL);
    float *rotations = translations + (size_t)node_count * 3u;
    float *scales = rotations + (size_t)node_count * 4u;
    uint32_t matrix_nodes = 0u;
    for (uint32_t node = 0u; node < node_count; node += 1u) {
        const cgltf_node *reference = &data->nodes[node];
        float *translation = &translations[node * 3u];
        float *rotation = &rotations[node * 4u];
        float *scale = &scales[node * 3u];
        fill_sentinel(translation, 3u);
        fill_sentinel(rotation, 4u);
        fill_sentinel(scale, 3u);
        CHECK(btbh_gpu_animation_library_node_rest_transform(library, node, translation, rotation, scale) == 1u);
        /* cgltf's reading: the node's parts, or the identity's where it gives none (a node with a matrix gives none). */
        const float zero[3] = {0.0f, 0.0f, 0.0f};
        const float identity_rotation[4] = {0.0f, 0.0f, 0.0f, 1.0f};
        const float one[3] = {1.0f, 1.0f, 1.0f};
        CHECK(same_bits(translation, reference->has_translation ? reference->translation : zero, 3u));
        CHECK(same_bits(rotation, reference->has_rotation ? reference->rotation : identity_rotation, 4u));
        CHECK(same_bits(scale, reference->has_scale ? reference->scale : one, 3u));
        if (reference->has_matrix) {
            matrix_nodes += 1u;
            CHECK(same_bits(translation, zero, 3u) && same_bits(rotation, identity_rotation, 4u) &&
                  same_bits(scale, one, 3u));
        }
        /* The local matrix: cgltf's within 1e-5. */
        float local[16];
        float expected_local[16];
        if (reference->has_matrix) {
            (void)memcpy(local, reference->matrix, sizeof(local));
        } else {
            library_srt(scale, rotation, translation, local);
        }
        cgltf_node_transform_local(reference, expected_local);
        CHECK(near_cgltf(local, expected_local, 16u));
    }
    /* The world matrices at rest: cgltf's within 1e-5, the library's composition to the bit, the time unread. */
    compose_worlds(data, translations, rotations, scales, animated, world);
    for (uint32_t node = 0u; node < node_count; node += 1u) {
        float matrix[16];
        float again[16];
        float expected[16];
        fill_sentinel(matrix, 16u);
        CHECK(btbh_gpu_animation_library_node_world_matrix(library, BTBH_GPU_ANIMATION_REST, 0.0f, node, matrix) == 1u);
        cgltf_node_transform_world(&data->nodes[node], expected);
        CHECK(near_cgltf(matrix, expected, 16u));
        CHECK(same_bits(matrix, &world[node * 16u], 16u));
        CHECK(btbh_gpu_animation_library_node_world_matrix(
                  library, BTBH_GPU_ANIMATION_REST, nan_value(), node, again) == 1u);
        CHECK(same_bits(matrix, again, 16u));
        CHECK(btbh_gpu_animation_library_node_world_matrix(
                  library, BTBH_GPU_ANIMATION_REST, -INFINITY, node, again) == 1u);
        CHECK(same_bits(matrix, again, 16u));
    }
    check_library_all(library, BTBH_GPU_ANIMATION_REST, 0.0f, world, true);
    check_library_all(library, BTBH_GPU_ANIMATION_REST, nan_value(), world, true);
    if (strcmp(name, "layered-rig.gltf") == 0) {
        /* The leg heights v2 read from the file: the shins at 1 - 0.1 - 0.45, the thighs at 0.9, 0.2 to each side. */
        float shin_left[16];
        float shin_right[16];
        float thigh_left[16];
        CHECK(btbh_gpu_animation_library_node_world_matrix(library, BTBH_GPU_ANIMATION_REST, 0.0f, RIG_SHIN_L, shin_left));
        CHECK(btbh_gpu_animation_library_node_world_matrix(
            library, BTBH_GPU_ANIMATION_REST, 0.0f, RIG_SHIN_R, shin_right));
        CHECK(btbh_gpu_animation_library_node_world_matrix(
            library, BTBH_GPU_ANIMATION_REST, 0.0f, RIG_THIGH_L, thigh_left));
        CHECK(fabsf(shin_left[13] - 0.45f) <= 1e-6f && fabsf(shin_right[13] - 0.45f) <= 1e-6f);
        CHECK(fabsf(thigh_left[13] - 0.9f) <= 1e-6f);
        CHECK(shin_left[12] == 0.2f && shin_right[12] == -0.2f && shin_left[14] == 0.0f);
        CHECK(shin_left[15] == 1.0f && shin_left[3] == 0.0f && shin_left[7] == 0.0f && shin_left[11] == 0.0f);
    }
    if (strcmp(name, "animation-samplers.gltf") == 0) {
        /* The arm (3) and the prop (6) have a matrix; the prop's parent rotates and scales by 2. */
        CHECK(matrix_nodes == 2u && data->nodes[3].has_matrix && data->nodes[6].has_matrix);
        CHECK(data->nodes[6].parent == &data->nodes[5] && data->nodes[5].has_rotation && data->nodes[5].scale[0] == 2.0f);
    }
    free(animated);
    free(world);
    free(translations);
    cgltf_free(data);
    btbh_gpu_animation_library_destroy(library);
    free(path);
    return matrix_nodes;
}

/* ------------------------------------------------------------------ a clip at a time */

typedef struct ClipCounts {
    uint32_t palettes;     /* palettes matched joint by joint */
    uint32_t world_calls;  /* world matrices made */
    uint32_t refused;      /* clip, time pairs refused at every node */
} ClipCounts;

static void test_clips(const char *name, ClipCounts *counts) {
    char *path = fixture_path(name);
    uint32_t clip_count = 0u;
    BTBHGPUAnimationLibrary *library = load_library(path, &clip_count);
    cgltf_data *data = parse_reference(path);
    const uint32_t node_count = btbh_gpu_animation_library_node_count(library);
    const uint32_t skin_count = btbh_gpu_animation_library_skin_count(library);
    float *world = malloc((size_t)node_count * 16u * sizeof(float));
    CHECK(world != NULL);
    for (uint32_t clip = 0u; clip < clip_count; clip += 1u) {
        const float duration = btbh_gpu_animation_library_duration(library, clip);
        const float times[7] = {-0.5f, 0.0f, 0.13f, 0.5f, 0.77f, duration, duration + 1.0f};
        for (uint32_t step = 0u; step < 7u; step += 1u) {
            /* Every node, or none. */
            uint32_t made = 0u;
            for (uint32_t node = 0u; node < node_count; node += 1u) {
                fill_sentinel(&world[node * 16u], 16u);
                if (btbh_gpu_animation_library_node_world_matrix(library, clip, times[step], node, &world[node * 16u])) {
                    made += 1u;
                } else {
                    CHECK(is_sentinel(&world[node * 16u], 16u));
                }
            }
            CHECK(made == 0u || made == node_count);
            counts->world_calls += made;
            if (made == 0u) {
                counts->refused += 1u;
            }
            check_library_all(library, clip, times[step], world, made > 0u);
            for (uint32_t skin = 0u; skin < skin_count; skin += 1u) {
                const uint32_t joint_count = btbh_gpu_animation_library_skin_joint_count(library, skin);
                if (joint_count == 0u) {
                    continue;
                }
                float *palette = malloc((size_t)joint_count * 16u * sizeof(float));
                CHECK(palette != NULL);
                const bool sampled =
                    btbh_gpu_animation_library_sample_skin(library, clip, times[step], skin, palette, joint_count);
                /* A clip refused at the nodes gives no palette; a palette made is the world matrices' to the bit. */
                CHECK(made > 0u || !sampled);
                if (sampled) {
                    CHECK(palette_from_worlds(data, skin, world, palette));
                    counts->palettes += 1u;
                }
                free(palette);
            }
            /* A pose of the one sample (any weight: over itself it is 1) gives the same world matrices. */
            BTBHGPUAnimationPose *pose = btbh_gpu_animation_pose_create(library);
            CHECK(pose != NULL);
            const float weight = 0.6f;
            CHECK(btbh_gpu_animation_pose_set_samples(pose, &clip, &times[step], &weight, 1u) == 1u);
            for (uint32_t node = 0u; node < node_count; node += 1u) {
                float matrix[16];
                fill_sentinel(matrix, 16u);
                const uint8_t posed = btbh_gpu_animation_pose_node_world_matrix(pose, node, matrix);
                CHECK(posed == (made > 0u ? 1u : 0u));
                CHECK(posed ? same_bits(matrix, &world[node * 16u], 16u) : is_sentinel(matrix, 16u));
            }
            check_pose_all(pose, node_count, world, made > 0u);
            btbh_gpu_animation_pose_destroy(pose);
        }
    }
    free(world);
    cgltf_free(data);
    btbh_gpu_animation_library_destroy(library);
    free(path);
}

/* ------------------------------------------------------------------ poses */

/* The nodes a plain blend marks animated: any sample's clip has a translation, rotation or scale channel on it. */
static void plain_marks(const cgltf_data *data, const uint32_t *clips, uint32_t count, bool *animated) {
    (void)memset(animated, 0, data->nodes_count * sizeof(bool));
    for (uint32_t sample = 0u; sample < count; sample += 1u) {
        const cgltf_animation *animation = &data->animations[clips[sample]];
        for (size_t channel = 0u; channel < animation->channels_count; channel += 1u) {
            const cgltf_animation_channel *target = &animation->channels[channel];
            if (target->target_node != NULL &&
                (target->target_path == cgltf_animation_path_type_translation ||
                 target->target_path == cgltf_animation_path_type_rotation ||
                 target->target_path == cgltf_animation_path_type_scale)) {
                animated[target->target_node - data->nodes] = true;
            }
        }
    }
}

/* The pose's world matrices against its palettes and its local transforms composed (`animated` the nodes it marks;
   NULL when no node has a matrix). Returns the palettes matched, or 0 when the pose is refused (and checks that every
   call refuses it alike). */
static uint32_t check_pose(
    const BTBHGPUAnimationLibrary *library,
    const cgltf_data *data,
    const BTBHGPUAnimationPose *pose,
    const bool *animated
) {
    const uint32_t node_count = btbh_gpu_animation_library_node_count(library);
    const uint32_t skin_count = btbh_gpu_animation_library_skin_count(library);
    float *world = malloc((size_t)node_count * 16u * sizeof(float));
    float *composed = malloc((size_t)node_count * 16u * sizeof(float));
    float *locals = malloc((size_t)node_count * 10u * sizeof(float));
    bool *none = calloc(node_count, sizeof(bool));
    CHECK(world != NULL && composed != NULL && locals != NULL && none != NULL);
    uint32_t made = 0u;
    for (uint32_t node = 0u; node < node_count; node += 1u) {
        fill_sentinel(&world[node * 16u], 16u);
        made += btbh_gpu_animation_pose_node_world_matrix(pose, node, &world[node * 16u]);
    }
    CHECK(made == 0u || made == node_count);
    check_pose_all(pose, node_count, world, made > 0u);
    fill_sentinel(locals, (size_t)node_count * 10u);
    const bool local = sample_local_transforms_hook(
        pose, locals, locals + (size_t)node_count * 3u, locals + (size_t)node_count * 7u, node_count) != 0u;
    CHECK(local == (made > 0u));
    uint32_t palettes = 0u;
    if (made > 0u) {
        compose_worlds(
            data,
            locals,
            locals + (size_t)node_count * 3u,
            locals + (size_t)node_count * 7u,
            animated != NULL ? animated : none,
            composed
        );
        CHECK(same_bits(world, composed, (size_t)node_count * 16u));
    } else {
        CHECK(is_sentinel(world, (size_t)node_count * 16u) && is_sentinel(locals, (size_t)node_count * 10u));
    }
    for (uint32_t skin = 0u; skin < skin_count; skin += 1u) {
        const uint32_t joint_count = btbh_gpu_animation_library_skin_joint_count(library, skin);
        if (joint_count == 0u) {
            continue;
        }
        float *palette = malloc((size_t)joint_count * 16u * sizeof(float));
        CHECK(palette != NULL);
        if (sample_skin_hook(pose, skin, palette, joint_count) != 0u) {
            CHECK(made > 0u);
            CHECK(palette_from_worlds(data, skin, world, palette));
            palettes += 1u;
        }
        free(palette);
    }
    free(none);
    free(locals);
    free(composed);
    free(world);
    return palettes;
}

/* Plain blends of one to four samples over every clip (a weight of 0 among them from three on); a pose with a clip
   the library can't sample is refused alike by every call. Returns the palettes matched. */
static uint32_t test_plain_poses(const char *name, uint32_t *refused_poses) {
    char *path = fixture_path(name);
    uint32_t clip_count = 0u;
    BTBHGPUAnimationLibrary *library = load_library(path, &clip_count);
    cgltf_data *data = parse_reference(path);
    bool *animated = calloc(data->nodes_count, sizeof(bool));
    CHECK(animated != NULL);
    uint32_t palettes = 0u;
    for (uint32_t count = 1u; count <= 4u; count += 1u) {
        for (uint32_t offset = 0u; offset < clip_count; offset += 1u) {
            uint32_t clips[4];
            float times[4];
            float weights[4];
            for (uint32_t sample = 0u; sample < count; sample += 1u) {
                clips[sample] = (offset + sample * 3u) % clip_count;
                times[sample] = 0.11f + 0.23f * (float)sample + 0.07f * (float)offset;
                weights[sample] = sample == 2u ? 0.0f : 0.3f + 0.2f * (float)((sample + offset) % 3u);
            }
            BTBHGPUAnimationPose *pose = btbh_gpu_animation_pose_create(library);
            CHECK(pose != NULL);
            CHECK(btbh_gpu_animation_pose_set_samples(pose, clips, times, weights, count) == 1u);
            plain_marks(data, clips, count, animated);
            const uint32_t matched = check_pose(library, data, pose, animated);
            palettes += matched;
            float probe[16];
            if (!btbh_gpu_animation_pose_node_world_matrix(pose, 0u, probe)) {
                *refused_poses += 1u;
            }
            btbh_gpu_animation_pose_destroy(pose);
        }
    }
    free(animated);
    cgltf_free(data);
    btbh_gpu_animation_library_destroy(library);
    free(path);
    return palettes;
}

/* Layered blends on the rig (no node with a matrix): the upper mask and a half mask, the dig's strength from 1e-6 to
   1.5, a base, two masks, no base. Returns the palettes matched. */
static uint32_t test_layered_poses(void) {
    char *path = fixture_path("layered-rig.gltf");
    uint32_t clip_count = 0u;
    BTBHGPUAnimationLibrary *library = load_library(path, &clip_count);
    cgltf_data *data = parse_reference(path);
    CHECK(clip_count == 3u && data->nodes_count == RIG_NODE_COUNT);
    static const float upper[RIG_NODE_COUNT] = {
        0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.5f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f
    };
    float half[RIG_NODE_COUNT];
    for (uint32_t node = 0u; node < RIG_NODE_COUNT; node += 1u) {
        half[node] = 0.5f;
    }
    static const float strengths[6] = {1e-6f, 0.25f, 0.5f, 0.999f, 1.0f, 1.5f};
    static const uint32_t clips[4] = {CLIP_WALK, CLIP_DIG, CLIP_WAVE, CLIP_DIG};
    static const float times[4] = {0.3f, 0.7f, 0.2f, 0.45f};
    static const uint32_t layout_ids[4][4] = {{0u, 1u, 0u, 0u}, {0u, 1u, 0u, 2u}, {1u, 1u, 2u, 2u}, {0u, 2u, 2u, 1u}};
    static const uint32_t layout_counts[4] = {2u, 4u, 4u, 4u};
    uint32_t palettes = 0u;
    float walk_world[RIG_NODE_COUNT * 16];
    for (uint32_t node = 0u; node < RIG_NODE_COUNT; node += 1u) {
        CHECK(btbh_gpu_animation_library_node_world_matrix(library, CLIP_WALK, 0.3f, node, &walk_world[node * 16u]));
    }
    for (uint32_t layout = 0u; layout < 4u; layout += 1u) {
        for (uint32_t step = 0u; step < 6u; step += 1u) {
            const float weights[4] = {0.7f, strengths[step], 0.3f, 0.6f};
            BTBHGPUAnimationPose *pose = btbh_gpu_animation_pose_create(library);
            CHECK(pose != NULL);
            CHECK(btbh_gpu_animation_pose_set_mask(pose, 1u, upper, RIG_NODE_COUNT) == 1u);
            CHECK(btbh_gpu_animation_pose_set_mask(pose, 2u, half, RIG_NODE_COUNT) == 1u);
            CHECK(btbh_gpu_animation_pose_set_layered_samples(
                      pose, clips, times, weights, layout_ids[layout], layout_counts[layout]) == 1u);
            const uint32_t matched = check_pose(library, data, pose, NULL);
            CHECK(matched == 1u);
            palettes += matched;
            if (layout == 0u) {
                /* [Walk on 0, Dig on the upper mask]: below the seam (the root, pelvis and legs) the walk's world
                   matrices to the bit; the chest, where the dig reaches (from a strength of 0.25), not. */
                float matrix[16];
                for (uint32_t node = RIG_ROOT; node <= RIG_SHIN_R; node += 1u) {
                    CHECK(btbh_gpu_animation_pose_node_world_matrix(pose, node, matrix) == 1u);
                    CHECK(same_bits(matrix, &walk_world[node * 16u], 16u));
                }
                CHECK(btbh_gpu_animation_pose_node_world_matrix(pose, RIG_SPINE + 1u, matrix) == 1u);
                CHECK(step == 0u || !same_bits(matrix, &walk_world[(RIG_SPINE + 1u) * 16u], 16u));
            }
            btbh_gpu_animation_pose_destroy(pose);
        }
    }
    /* The pose's matrices follow its masks and samples as they are when called. */
    {
        BTBHGPUAnimationPose *pose = btbh_gpu_animation_pose_create(library);
        CHECK(pose != NULL);
        CHECK(btbh_gpu_animation_pose_set_mask(pose, 1u, upper, RIG_NODE_COUNT) == 1u);
        const float weights[2] = {1.0f, 1.0f};
        CHECK(btbh_gpu_animation_pose_set_layered_samples(pose, clips, times, weights, layout_ids[0], 2u) == 1u);
        float before[16];
        float after[16];
        CHECK(btbh_gpu_animation_pose_node_world_matrix(pose, RIG_SPINE + 1u, before) == 1u);
        float none[RIG_NODE_COUNT];
        (void)memset(none, 0, sizeof(none));
        CHECK(btbh_gpu_animation_pose_set_mask(pose, 1u, none, RIG_NODE_COUNT) == 1u);
        CHECK(btbh_gpu_animation_pose_node_world_matrix(pose, RIG_SPINE + 1u, after) == 1u);
        CHECK(!same_bits(before, after, 16u));
        CHECK(same_bits(after, &walk_world[(RIG_SPINE + 1u) * 16u], 16u));
        btbh_gpu_animation_pose_destroy(pose);
    }
    cgltf_free(data);
    btbh_gpu_animation_library_destroy(library);
    free(path);
    return palettes;
}

/* ------------------------------------------------------------------ refusals */

static uint32_t test_refusals(void) {
    const uint32_t before = check_count;
    char *path = fixture_path("animation-samplers.gltf");
    uint32_t clip_count = 0u;
    BTBHGPUAnimationLibrary *library = load_library(path, &clip_count);
    const uint32_t node_count = btbh_gpu_animation_library_node_count(library);
    CHECK(node_count == 7u && clip_count == 8u);
    float translation[3];
    float rotation[4];
    float scale[3];
    float matrix[16];
    fill_sentinel(translation, 3u);
    fill_sentinel(rotation, 4u);
    fill_sentinel(scale, 3u);
    fill_sentinel(matrix, 16u);

    /* The rest transform: a NULL library, a node past the count, a NULL output (the others untouched). */
    CHECK(btbh_gpu_animation_library_node_rest_transform(NULL, 0u, translation, rotation, scale) == 0u);
    CHECK(btbh_gpu_animation_library_node_rest_transform(library, node_count, translation, rotation, scale) == 0u);
    CHECK(btbh_gpu_animation_library_node_rest_transform(library, UINT32_MAX, translation, rotation, scale) == 0u);
    CHECK(btbh_gpu_animation_library_node_rest_transform(library, 0u, NULL, rotation, scale) == 0u);
    CHECK(btbh_gpu_animation_library_node_rest_transform(library, 0u, translation, NULL, scale) == 0u);
    CHECK(btbh_gpu_animation_library_node_rest_transform(library, 0u, translation, rotation, NULL) == 0u);
    CHECK(is_sentinel(translation, 3u) && is_sentinel(rotation, 4u) && is_sentinel(scale, 3u));

    /* The library's world matrix: a NULL library or output, a node past the count, a clip past the clips (UINT32_MAX - 1
       too), a time that isn't finite with a clip, a clip the library can't sample. */
    CHECK(btbh_gpu_animation_library_node_world_matrix(NULL, BTBH_GPU_ANIMATION_REST, 0.0f, 0u, matrix) == 0u);
    CHECK(btbh_gpu_animation_library_node_world_matrix(NULL, 0u, 0.0f, 0u, matrix) == 0u);
    CHECK(btbh_gpu_animation_library_node_world_matrix(library, BTBH_GPU_ANIMATION_REST, 0.0f, node_count, matrix) ==
          0u);
    CHECK(btbh_gpu_animation_library_node_world_matrix(library, 0u, 0.0f, node_count, matrix) == 0u);
    CHECK(btbh_gpu_animation_library_node_world_matrix(library, 0u, 0.0f, UINT32_MAX, matrix) == 0u);
    CHECK(btbh_gpu_animation_library_node_world_matrix(library, BTBH_GPU_ANIMATION_REST, 0.0f, 0u, NULL) == 0u);
    CHECK(btbh_gpu_animation_library_node_world_matrix(library, 0u, 0.0f, 0u, NULL) == 0u);
    CHECK(btbh_gpu_animation_library_node_world_matrix(library, clip_count, 0.0f, 0u, matrix) == 0u);
    CHECK(btbh_gpu_animation_library_node_world_matrix(library, UINT32_MAX - 1u, 0.0f, 0u, matrix) == 0u);
    CHECK(btbh_gpu_animation_library_node_world_matrix(library, 0u, nan_value(), 0u, matrix) == 0u);
    CHECK(btbh_gpu_animation_library_node_world_matrix(library, 0u, INFINITY, 0u, matrix) == 0u);
    CHECK(btbh_gpu_animation_library_node_world_matrix(library, 0u, -INFINITY, 0u, matrix) == 0u);
    uint32_t refused_clip = UINT32_MAX;
    for (uint32_t clip = 0u; clip < clip_count && refused_clip == UINT32_MAX; clip += 1u) {
        float probe[16];
        if (!btbh_gpu_animation_library_node_world_matrix(library, clip, 0.5f, 0u, probe)) {
            refused_clip = clip;
        }
    }
    CHECK(refused_clip != UINT32_MAX);
    CHECK(btbh_gpu_animation_library_node_world_matrix(library, refused_clip, 0.5f, 3u, matrix) == 0u);
    CHECK(is_sentinel(matrix, 16u));

    /* Every node's at once: the same refusals, and a node count other than the library's (one less, one more, 0). */
    float all[8 * 16];
    fill_sentinel(all, 8u * 16u);
    CHECK(btbh_gpu_animation_library_world_matrices(NULL, BTBH_GPU_ANIMATION_REST, 0.0f, all, node_count) == 0u);
    CHECK(btbh_gpu_animation_library_world_matrices(library, BTBH_GPU_ANIMATION_REST, 0.0f, NULL, node_count) == 0u);
    CHECK(btbh_gpu_animation_library_world_matrices(library, BTBH_GPU_ANIMATION_REST, 0.0f, all, 0u) == 0u);
    CHECK(btbh_gpu_animation_library_world_matrices(library, BTBH_GPU_ANIMATION_REST, 0.0f, all, node_count - 1u) ==
          0u);
    CHECK(btbh_gpu_animation_library_world_matrices(library, BTBH_GPU_ANIMATION_REST, 0.0f, all, node_count + 1u) ==
          0u);
    CHECK(btbh_gpu_animation_library_world_matrices(library, 0u, 0.0f, all, node_count + 1u) == 0u);
    CHECK(btbh_gpu_animation_library_world_matrices(library, clip_count, 0.0f, all, node_count) == 0u);
    CHECK(btbh_gpu_animation_library_world_matrices(library, 0u, nan_value(), all, node_count) == 0u);
    CHECK(btbh_gpu_animation_library_world_matrices(library, 0u, INFINITY, all, node_count) == 0u);
    CHECK(btbh_gpu_animation_library_world_matrices(library, refused_clip, 0.5f, all, node_count) == 0u);
    CHECK(is_sentinel(all, 8u * 16u));

    /* The pose's world matrix: a NULL pose or output, a pose without samples, a node past the count, a clip the library
       can't sample. A refused set_samples keeps the samples the pose had, and so its world matrices. */
    BTBHGPUAnimationPose *pose = btbh_gpu_animation_pose_create(library);
    CHECK(pose != NULL);
    CHECK(btbh_gpu_animation_pose_node_world_matrix(NULL, 0u, matrix) == 0u);
    CHECK(btbh_gpu_animation_pose_node_world_matrix(pose, 0u, matrix) == 0u);
    CHECK(btbh_gpu_animation_pose_world_matrices(NULL, all, node_count) == 0u);
    CHECK(btbh_gpu_animation_pose_world_matrices(pose, all, node_count) == 0u);
    const uint32_t clips[2] = {0u, refused_clip};
    const float times[2] = {0.3f, 0.6f};
    const float weights[2] = {0.7f, 0.4f};
    CHECK(btbh_gpu_animation_pose_set_samples(pose, clips, times, weights, 1u) == 1u);
    CHECK(btbh_gpu_animation_pose_node_world_matrix(pose, node_count, matrix) == 0u);
    CHECK(btbh_gpu_animation_pose_node_world_matrix(pose, UINT32_MAX, matrix) == 0u);
    CHECK(btbh_gpu_animation_pose_node_world_matrix(pose, 0u, NULL) == 0u);
    CHECK(btbh_gpu_animation_pose_world_matrices(pose, NULL, node_count) == 0u);
    CHECK(btbh_gpu_animation_pose_world_matrices(pose, all, 0u) == 0u);
    CHECK(btbh_gpu_animation_pose_world_matrices(pose, all, node_count - 1u) == 0u);
    CHECK(btbh_gpu_animation_pose_world_matrices(pose, all, node_count + 1u) == 0u);
    CHECK(is_sentinel(matrix, 16u) && is_sentinel(all, 8u * 16u));
    {
        float kept[16];
        float again[16];
        const float negative[1] = {-0.5f};
        CHECK(btbh_gpu_animation_pose_node_world_matrix(pose, 2u, kept) == 1u);
        CHECK(btbh_gpu_animation_pose_set_samples(pose, &clips[1], times, negative, 1u) == 0u);
        CHECK(btbh_gpu_animation_pose_set_samples(pose, clips, times, weights, 0u) == 0u);
        CHECK(btbh_gpu_animation_pose_node_world_matrix(pose, 2u, again) == 1u);
        CHECK(same_bits(kept, again, 16u));
    }
    CHECK(btbh_gpu_animation_pose_set_samples(pose, clips, times, weights, 2u) == 1u);
    CHECK(btbh_gpu_animation_pose_node_world_matrix(pose, 0u, matrix) == 0u);
    CHECK(btbh_gpu_animation_pose_world_matrices(pose, all, node_count) == 0u);
    CHECK(is_sentinel(matrix, 16u) && is_sentinel(all, 8u * 16u));

    /* The hooks refuse as they did (their outputs untouched): no pose, no output, a short capacity, a skin past the
       count, another node count. */
    const uint32_t joint_count = btbh_gpu_animation_library_skin_joint_count(library, 0u);
    CHECK(btbh_gpu_animation_pose_set_samples(pose, clips, times, weights, 1u) == 1u);
    float palette[8 * 16];
    float locals[8 * 10];
    CHECK(joint_count == 5u);
    fill_sentinel(palette, 8u * 16u);
    fill_sentinel(locals, 8u * 10u);
    CHECK(btbh_gpu_animation_pose_sample_skin(NULL, 0u, palette, joint_count) == 0u);
    CHECK(btbh_gpu_animation_pose_sample_skin(pose, 0u, NULL, joint_count) == 0u);
    CHECK(btbh_gpu_animation_pose_sample_skin(pose, 0u, palette, joint_count - 1u) == 0u);
    CHECK(btbh_gpu_animation_pose_sample_skin(pose, btbh_gpu_animation_library_skin_count(library), palette, 8u) == 0u);
    CHECK(btbh_gpu_animation_pose_sample_local_transforms(NULL, locals, locals + 24, locals + 56, node_count) == 0u);
    CHECK(btbh_gpu_animation_pose_sample_local_transforms(pose, locals, locals + 24, locals + 56, node_count + 1u) ==
          0u);
    CHECK(btbh_gpu_animation_pose_sample_local_transforms(pose, locals, NULL, locals + 56, node_count) == 0u);
    CHECK(is_sentinel(palette, 8u * 16u) && is_sentinel(locals, 8u * 10u));
    CHECK(btbh_gpu_animation_pose_sample_skin(pose, 0u, palette, joint_count) == 1u);
    CHECK(btbh_gpu_animation_pose_sample_local_transforms(pose, locals, locals + 21, locals + 49, node_count) == 1u);
    btbh_gpu_animation_pose_destroy(pose);
    btbh_gpu_animation_library_destroy(library);
    free(path);
    return check_count - before;
}

/* ------------------------------------------------------------------ clip names, and v2's leg heights */

/* Each clip's name against cgltf's (NULL for an unnamed clip), NULL past the clips. Returns the clips named. */
static uint32_t test_names(const char *name) {
    char *path = fixture_path(name);
    uint32_t clip_count = 0u;
    BTBHGPUAnimationLibrary *library = load_library(path, &clip_count);
    cgltf_data *data = parse_reference(path);
    CHECK(clip_count == data->animations_count);
    uint32_t named = 0u;
    for (uint32_t clip = 0u; clip < clip_count; clip += 1u) {
        const char *clip_name = btbh_gpu_animation_library_animation_name(library, clip);
        const char *expected = data->animations[clip].name;
        CHECK((clip_name == NULL) == (expected == NULL));
        CHECK(clip_name == NULL || strcmp(clip_name, expected) == 0);
        /* The same pointer each call: valid while the library lives. */
        CHECK(btbh_gpu_animation_library_animation_name(library, clip) == clip_name);
        named += clip_name != NULL ? 1u : 0u;
    }
    CHECK(btbh_gpu_animation_library_animation_name(library, clip_count) == NULL);
    CHECK(btbh_gpu_animation_library_animation_name(library, BTBH_GPU_ANIMATION_REST) == NULL);
    cgltf_free(data);
    btbh_gpu_animation_library_destroy(library);
    free(path);
    return named;
}

/* idle-clip.gltf: Hips (0.2 up, turned -90 degrees about x: lying on its back) and its Foot 1 below it; an unnamed clip
   moving the hips, and Idle, which stands them up 1.5 high. The foot's height as v2 measures it (ADOPT): the clip
   named Idle at time 0, every node in one call; at rest it would be 0.2, the foot sticking out level with the hips. */
static void test_idle_heights(void) {
    enum { HIPS = 0, FOOT = 1 };
    char *path = fixture_path("idle-clip.gltf");
    uint32_t clip_count = 0u;
    BTBHGPUAnimationLibrary *library = load_library(path, &clip_count);
    const uint32_t node_count = btbh_gpu_animation_library_node_count(library);
    CHECK(clip_count == 2u && node_count == 2u);
    CHECK(btbh_gpu_animation_library_animation_name(library, 0u) == NULL);
    uint32_t idle = BTBH_GPU_ANIMATION_REST;
    for (uint32_t clip = 0u; clip < clip_count; clip += 1u) {
        const char *clip_name = btbh_gpu_animation_library_animation_name(library, clip);
        if (clip_name != NULL && strcmp(clip_name, "Idle") == 0) {
            idle = clip;
        }
    }
    CHECK(idle == 1u);
    float standing[2 * 16];
    float lying[2 * 16];
    CHECK(btbh_gpu_animation_library_world_matrices(library, idle, 0.0f, standing, node_count) == 1u);
    CHECK(btbh_gpu_animation_library_world_matrices(library, BTBH_GPU_ANIMATION_REST, 0.0f, lying, node_count) == 1u);
    CHECK(fabsf(standing[HIPS * 16u + 13u] - 1.5f) <= 1e-6f && fabsf(standing[FOOT * 16u + 13u] - 0.5f) <= 1e-6f);
    CHECK(fabsf(standing[FOOT * 16u + 14u]) <= 1e-6f);
    CHECK(fabsf(lying[FOOT * 16u + 13u] - 0.2f) <= 1e-6f && fabsf(lying[FOOT * 16u + 14u] - 1.0f) <= 1e-6f);
    btbh_gpu_animation_library_destroy(library);
    free(path);
}

int main(void) {
    CHECK(btbh_gpu_animation_library_animation_name(NULL, 0u) == NULL);
    uint32_t matrix_nodes = 0u;
    uint32_t named_clips = 0u;
    ClipCounts clip_counts;
    (void)memset(&clip_counts, 0, sizeof(clip_counts));
    uint32_t plain_palettes = 0u;
    uint32_t refused_poses = 0u;
    for (uint32_t index = 0u; index < FIXTURE_COUNT; index += 1u) {
        matrix_nodes += test_rest(fixtures[index]);
        test_clips(fixtures[index], &clip_counts);
        plain_palettes += test_plain_poses(fixtures[index], &refused_poses);
        named_clips += test_names(fixtures[index]);
    }
    CHECK(matrix_nodes == 2u);
    test_idle_heights();
    CHECK(clip_counts.refused > 0u && refused_poses > 0u);
    const uint32_t layered_palettes = test_layered_poses();
    const uint32_t refusal_checks = test_refusals();
    printf("rest: %u fixtures against cgltf (largest difference %.3g; %u nodes with a matrix), the composition to the "
           "bit\n",
           FIXTURE_COUNT, (double)largest_cgltf_difference, matrix_nodes);
    printf("clips: %u world matrices, %u palettes their world matrices times the inverse binds to the bit, %u clip and "
           "time pairs refused at every node (and by the palettes)\n",
           clip_counts.world_calls, clip_counts.palettes, clip_counts.refused);
    printf("poses: %u plain and %u layered palettes from the poses' world matrices to the bit, their local transforms "
           "composing to them; %u plain poses refused alike\n",
           plain_palettes, layered_palettes, refused_poses);
    printf("all nodes at once: %u calls, every node's per-node world matrix to the bit or refused alike\n",
           all_node_calls);
    printf("names: %u clips named as cgltf names them, an unnamed one NULL; the idle clip found by name\n", named_clips);
    printf("refusals: %u checks, outputs untouched\n", refusal_checks);

    /* The hooks' hash: printed, not checked (see HOOK_HASH_0300_RELEASE_UCRT). */
    uint32_t calls = 0u;
    const uint64_t hash = btbh_hook_hash(BTBH_GPU_FIXTURE_DIR, &calls);
    CHECK(calls == HOOK_HASH_CALLS);
    printf("hooks (a record, not a gate): %u calls, hash 0x%016llx\n", calls, (unsigned long long)hash);
    if (hash != HOOK_HASH_0300_RELEASE_UCRT) {
        printf("  not 0x%016llx, the value 0.30.0 and this branch give with the release UCRT on the desktop that "
               "recorded it: another C runtime's acosf and sinf (the debug UCRT's, another Windows's or CPU's) round "
               "differently\n",
               (unsigned long long)HOOK_HASH_0300_RELEASE_UCRT);
    }

    printf("btbh_gpu_animation_skeleton_test: %u checks passed\n", check_count);
    return 0;
}
