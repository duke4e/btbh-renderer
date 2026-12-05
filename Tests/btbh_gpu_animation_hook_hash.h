/* The two animation test hooks' outputs as one hash (since 0.31.0, when they moved to the public header): the bits of
 * btbh_gpu_animation_pose_sample_skin's palettes and btbh_gpu_animation_pose_sample_local_transforms's transforms, and
 * each call's result, for plain blends of one to four samples on each fixture with clips (refused clips and skins
 * included: a refusal hashes its untouched sentinel), layered blends on Tests/Fixtures/layered-rig.gltf, and refused
 * calls. FNV-1a, 64 bits.
 *
 * It calls only what 0.30.0 had, so the same code compiled against 0.30.0's src/gpu/btbh_gpu_model.c (d6e88048) gives
 * the value the hooks had before they moved, with the same compiler, flags and C runtime: the shortest slerp's acosf
 * and sinf come from the C runtime, and the UCRT's debug build (/MDd) rounds them differently from its release build
 * (/MD), so the value moves with it (and may with another Windows or CPU). btbh_gpu_animation_skeleton_test prints it
 * beside the release UCRT's record; it isn't a gate. Include it after btbh_gpu.h, <stdio.h>, <stdlib.h> and
 * <string.h>. */
#ifndef BTBH_GPU_ANIMATION_HOOK_HASH_H
#define BTBH_GPU_ANIMATION_HOOK_HASH_H

#define BTBH_HOOK_HASH_OFFSET UINT64_C(0xcbf29ce484222325)

static uint64_t btbh_hook_hash_bytes(uint64_t hash, const void *bytes, size_t count) {
    const uint8_t *data = (const uint8_t *)bytes;
    for (size_t index = 0u; index < count; index += 1u) {
        hash ^= data[index];
        hash *= UINT64_C(0x100000001b3);
    }
    return hash;
}

/* The hooks on the pose, every skin and the local transforms, each over a sentinel, hashed with their results. */
static uint64_t btbh_hook_hash_pose(
    uint64_t hash,
    const BTBHGPUAnimationLibrary *library,
    const BTBHGPUAnimationPose *pose,
    uint32_t *calls
) {
    const uint32_t node_count = btbh_gpu_animation_library_node_count(library);
    const uint32_t skin_count = btbh_gpu_animation_library_skin_count(library);
    for (uint32_t skin = 0u; skin < skin_count; skin += 1u) {
        const uint32_t joint_count = btbh_gpu_animation_library_skin_joint_count(library, skin);
        const size_t floats = ((size_t)joint_count + 1u) * 16u;
        float *palette = malloc(floats * sizeof(float));
        if (palette == NULL) {
            abort();
        }
        for (size_t index = 0u; index < floats; index += 1u) {
            palette[index] = -777.0f;
        }
        const uint8_t sampled = btbh_gpu_animation_pose_sample_skin(pose, skin, palette, joint_count) ? 1u : 0u;
        hash = btbh_hook_hash_bytes(hash, &sampled, 1u);
        hash = btbh_hook_hash_bytes(hash, palette, floats * sizeof(float));
        *calls += 1u;
        free(palette);
    }
    const size_t floats = (size_t)node_count * 10u;
    float *locals = malloc(floats * sizeof(float));
    if (locals == NULL) {
        abort();
    }
    for (size_t index = 0u; index < floats; index += 1u) {
        locals[index] = -555.0f;
    }
    const uint8_t sampled = btbh_gpu_animation_pose_sample_local_transforms(
        pose,
        locals,
        locals + (size_t)node_count * 3u,
        locals + (size_t)node_count * 7u,
        node_count
    ) ? 1u : 0u;
    hash = btbh_hook_hash_bytes(hash, &sampled, 1u);
    hash = btbh_hook_hash_bytes(hash, locals, floats * sizeof(float));
    *calls += 1u;
    free(locals);
    return hash;
}

/* The hash over the fixtures in fixture_dir; *calls counts the hooks' calls. */
static uint64_t btbh_hook_hash(const char *fixture_dir, uint32_t *calls) {
    static const char *const fixtures[] = {
        "layered-rig.gltf",
        "blended-animation.gltf",
        "root-after-children-skin.gltf",
        "skinned-quad.gltf",
        "skinned-two-part.gltf",
        "winding-cube-skinned.gltf",
        "animation-samplers.gltf",
    };
    uint64_t hash = BTBH_HOOK_HASH_OFFSET;
    *calls = 0u;
    char path[1024];
    for (size_t fixture = 0u; fixture < sizeof(fixtures) / sizeof(fixtures[0]); fixture += 1u) {
        (void)snprintf(path, sizeof(path), "%s/%s", fixture_dir, fixtures[fixture]);
        BTBHGPUAnimationLibraryReport report;
        (void)memset(&report, 0, sizeof(report));
        BTBHGPUAnimationLibrary *library = btbh_gpu_animation_library_load(path, &report);
        if (library == NULL || report.animation_count == 0u) {
            fprintf(stderr, "hook hash: could not load %s\n", path);
            abort();
        }
        const uint32_t clip_count = report.animation_count;
        const uint32_t node_count = btbh_gpu_animation_library_node_count(library);
        /* Plain blends of one to four samples over every clip (a weight of 0 among them from three on). */
        for (uint32_t count = 1u; count <= 4u; count += 1u) {
            uint32_t clips[4];
            float times[4];
            float weights[4];
            for (uint32_t sample = 0u; sample < count; sample += 1u) {
                clips[sample] = (sample * 3u + count + (uint32_t)fixture) % clip_count;
                times[sample] = 0.05f + 0.29f * (float)sample + 0.17f * (float)count;
                weights[sample] = sample == 2u ? 0.0f : 0.2f + 0.25f * (float)((sample + count) % 4u);
            }
            BTBHGPUAnimationPose *pose = btbh_gpu_animation_pose_create(library);
            if (pose == NULL || btbh_gpu_animation_pose_set_samples(pose, clips, times, weights, count) != 1u) {
                abort();
            }
            hash = btbh_hook_hash_pose(hash, library, pose, calls);
            btbh_gpu_animation_pose_destroy(pose);
        }
        /* Refusals: no samples, no pose, no palette, a short capacity, a skin past the count, another node count. */
        {
            BTBHGPUAnimationPose *empty = btbh_gpu_animation_pose_create(library);
            if (empty == NULL) {
                abort();
            }
            hash = btbh_hook_hash_pose(hash, library, empty, calls);
            hash = btbh_hook_hash_pose(hash, library, NULL, calls);
            const uint32_t clip = 0u;
            const float time = 0.4f;
            const float weight = 1.0f;
            if (btbh_gpu_animation_pose_set_samples(empty, &clip, &time, &weight, 1u) != 1u) {
                abort();
            }
            const uint32_t joint_count = btbh_gpu_animation_library_skin_joint_count(library, 0u);
            float palette[16 * 16];
            float locals[16 * 10];
            for (size_t index = 0u; index < 16u * 16u; index += 1u) {
                palette[index] = -333.0f;
            }
            for (size_t index = 0u; index < 16u * 10u; index += 1u) {
                locals[index] = -333.0f;
            }
            const uint8_t results[5] = {
                btbh_gpu_animation_pose_sample_skin(empty, 0u, NULL, joint_count) ? 1u : 0u,
                joint_count > 0u && joint_count <= 16u &&
                        btbh_gpu_animation_pose_sample_skin(empty, 0u, palette, joint_count - 1u)
                    ? 1u
                    : 0u,
                btbh_gpu_animation_pose_sample_skin(
                    empty, btbh_gpu_animation_library_skin_count(library), palette, 16u) ? 1u : 0u,
                node_count < 16u &&
                        btbh_gpu_animation_pose_sample_local_transforms(
                            empty, locals, locals + 48, locals + 112, node_count + 1u)
                    ? 1u
                    : 0u,
                node_count <= 16u &&
                        btbh_gpu_animation_pose_sample_local_transforms(empty, locals, NULL, locals + 112, node_count)
                    ? 1u
                    : 0u,
            };
            hash = btbh_hook_hash_bytes(hash, results, sizeof(results));
            hash = btbh_hook_hash_bytes(hash, palette, sizeof(palette));
            hash = btbh_hook_hash_bytes(hash, locals, sizeof(locals));
            *calls += 5u;
            btbh_gpu_animation_pose_destroy(empty);
        }
        /* The rig: layered blends (Walk 0, Dig 1, Wave 2; an upper mask, a half mask). */
        if (fixture == 0u) {
            float upper[12] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.5f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f};
            float half[12];
            for (uint32_t node = 0u; node < 12u; node += 1u) {
                half[node] = 0.5f;
            }
            const uint32_t clips[4] = {0u, 1u, 2u, 1u};
            const float times[4] = {0.3f, 0.7f, 0.2f, 0.45f};
            static const float strengths[6] = {1e-6f, 0.25f, 0.5f, 0.999f, 1.0f, 1.5f};
            for (uint32_t layout = 0u; layout < 4u; layout += 1u) {
                for (uint32_t step = 0u; step < 6u; step += 1u) {
                    float weights[4] = {0.7f, strengths[step], 0.3f, 0.6f};
                    /* 0: [Walk on 0, Dig on upper]; 1: [Walk and Wave on 0, Dig on upper, Dig on half]; 2: no base
                       (Dig on upper, Wave on half); 3: [Walk on 0, Wave on half, Dig on upper], the dig last. */
                    static const uint32_t layout_ids[4][4] = {{0u, 1u, 0u, 0u}, {0u, 1u, 0u, 2u}, {1u, 1u, 2u, 2u},
                                                              {0u, 2u, 2u, 1u}};
                    static const uint32_t layout_counts[4] = {2u, 4u, 4u, 4u};
                    BTBHGPUAnimationPose *pose = btbh_gpu_animation_pose_create(library);
                    if (
                        pose == NULL ||
                        btbh_gpu_animation_pose_set_mask(pose, 1u, upper, 12u) != 1u ||
                        btbh_gpu_animation_pose_set_mask(pose, 2u, half, 12u) != 1u ||
                        btbh_gpu_animation_pose_set_layered_samples(
                            pose, clips, times, weights, layout_ids[layout], layout_counts[layout]) != 1u
                    ) {
                        abort();
                    }
                    hash = btbh_hook_hash_pose(hash, library, pose, calls);
                    btbh_gpu_animation_pose_destroy(pose);
                }
            }
        }
        btbh_gpu_animation_library_destroy(library);
    }
    return hash;
}

#endif
