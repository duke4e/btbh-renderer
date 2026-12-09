/* The decoded animation sampler (since 0.16.0) against v0.15.0's, which read every key time and value through cgltf's
 * accessor reader, bit for bit.
 *
 * The glTFs: the fixtures with clips (blended-animation, root-after-children-skin, skinned-quad, and animation-samplers,
 * which has every sampler the renderer reads: linear, step and cubic spline; translations, slerped rotations and scales;
 * normalised and plain integer outputs; key times shared, repeated and single; an output narrower than its path, one
 * without a buffer view, two channels on one target, a channel without a target node; a skin without inverse binds, one
 * whose can't be read and one with fewer than its joints (0.16.0 fails it; 0.15.0 read past the accessor); clips that
 * can't be read: a sparse output, one wider than its path, key times that aren't scalars), then any paths on the
 * command line (a game's models, run by hand).
 *
 * For each, at many times a clip (every key time and the floats either side of it, the midpoints, before the first and
 * after the last key, far outside, -0 and +0, and pseudo-random times over the range):
 * - each sampled channel's value against v0.15.0's (both written over the same sentinel, so a partial write shows), and
 *   the same failures: a clip v0.15.0 can't read at one time it can't read at any;
 * - each clip's palette for each skin, and blends of two and three clips through a pose, against v0.15.0's.
 * Then the palettes kept across presents (btbh_gpu_bone_palette_cache): keys, hits, eviction by age and by budget
 * checked against a model of it, a pose's key; and (0.42.0) a pose's palette read from them,
 * btbh_gpu_window_animation_pose_kept_palette (test_kept_palette). Prints each glTF's decoded bytes and the time of a
 * kept read against a sample. */
#undef NDEBUG

#include "btbh_gpu_internal.h"
#include "cgltf.h"

#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ v0.15.0's sampler (the reference) */
/* Copied from src/gpu/btbh_gpu_model.c at v0.15.0, renamed (btbh_gpu_animation_ -> reference_) and reading a parsed
   cgltf_data of its own. */

typedef struct ReferenceLibrary {
    cgltf_data *data;
} ReferenceLibrary;

static void reference_slerp_shortest(
    const float lower[4],
    const float upper[4],
    float amount,
    float output[4]
);

static bool reference_read_value(
    const cgltf_animation_sampler *sampler,
    cgltf_size key_index,
    cgltf_size value_index,
    cgltf_size component_count,
    float *value
) {
    if (
        sampler == NULL ||
        sampler->output == NULL ||
        value == NULL
    ) {
        return false;
    }
    const cgltf_size sample_index =
        sampler->interpolation == cgltf_interpolation_type_cubic_spline
            ? key_index * 3u + value_index
            : key_index;
    return cgltf_accessor_read_float(
        sampler->output,
        sample_index,
        value,
        component_count
    );
}

static bool reference_sample_value(
    const cgltf_animation_sampler *sampler,
    float time,
    cgltf_size component_count,
    bool quaternion,
    float *value
) {
    if (
        sampler == NULL ||
        sampler->input == NULL ||
        sampler->output == NULL ||
        sampler->input->count == 0u ||
        component_count == 0u ||
        component_count > 4u ||
        value == NULL
    ) {
        return false;
    }
    const cgltf_size key_count = sampler->input->count;
    float first_time = 0.0f;
    float last_time = 0.0f;
    if (
        !cgltf_accessor_read_float(
            sampler->input,
            0u,
            &first_time,
            1u
        ) ||
        !cgltf_accessor_read_float(
            sampler->input,
            key_count - 1u,
            &last_time,
            1u
        )
    ) {
        return false;
    }
    if (key_count == 1u || time <= first_time) {
        return reference_read_value(
            sampler,
            0u,
            1u,
            component_count,
            value
        );
    }
    if (time >= last_time) {
        return reference_read_value(
            sampler,
            key_count - 1u,
            1u,
            component_count,
            value
        );
    }

    cgltf_size lower = 0u;
    cgltf_size upper = key_count - 1u;
    while (upper - lower > 1u) {
        const cgltf_size middle = lower + (upper - lower) / 2u;
        float middle_time = 0.0f;
        if (!cgltf_accessor_read_float(
                sampler->input,
                middle,
                &middle_time,
                1u
            )) {
            return false;
        }
        if (time < middle_time) {
            upper = middle;
        } else {
            lower = middle;
        }
    }
    float lower_time = 0.0f;
    float upper_time = 0.0f;
    float lower_value[4] = {0};
    float upper_value[4] = {0};
    if (
        !cgltf_accessor_read_float(
            sampler->input,
            lower,
            &lower_time,
            1u
        ) ||
        !cgltf_accessor_read_float(
            sampler->input,
            upper,
            &upper_time,
            1u
        ) ||
        !reference_read_value(
            sampler,
            lower,
            1u,
            component_count,
            lower_value
        )
    ) {
        return false;
    }
    if (
        sampler->interpolation == cgltf_interpolation_type_step ||
        upper_time <= lower_time
    ) {
        (void)memcpy(
            value,
            lower_value,
            component_count * sizeof(float)
        );
        return true;
    }
    if (!reference_read_value(
            sampler,
            upper,
            1u,
            component_count,
            upper_value
        )) {
        return false;
    }
    const float interval = upper_time - lower_time;
    const float amount = (time - lower_time) / interval;
    if (
        sampler->interpolation ==
        cgltf_interpolation_type_cubic_spline
    ) {
        float lower_tangent[4] = {0};
        float upper_tangent[4] = {0};
        if (
            !reference_read_value(
                sampler,
                lower,
                2u,
                component_count,
                lower_tangent
            ) ||
            !reference_read_value(
                sampler,
                upper,
                0u,
                component_count,
                upper_tangent
            )
        ) {
            return false;
        }
        const float amount2 = amount * amount;
        const float amount3 = amount2 * amount;
        const float h00 = 2.0f * amount3 - 3.0f * amount2 + 1.0f;
        const float h10 = amount3 - 2.0f * amount2 + amount;
        const float h01 = -2.0f * amount3 + 3.0f * amount2;
        const float h11 = amount3 - amount2;
        for (cgltf_size component = 0u;
             component < component_count;
             component += 1u) {
            value[component] =
                h00 * lower_value[component] +
                h10 * interval * lower_tangent[component] +
                h01 * upper_value[component] +
                h11 * interval * upper_tangent[component];
        }
    } else if (quaternion && component_count == 4u) {
        reference_slerp_shortest(
            lower_value,
            upper_value,
            amount,
            value
        );
    } else {
        for (cgltf_size component = 0u;
             component < component_count;
             component += 1u) {
            value[component] =
                lower_value[component] +
                (upper_value[component] - lower_value[component]) *
                    amount;
        }
    }
    return true;
}

static void reference_normalize_quaternion(float rotation[4]) {
    const float length_squared =
        rotation[0] * rotation[0] +
        rotation[1] * rotation[1] +
        rotation[2] * rotation[2] +
        rotation[3] * rotation[3];
    if (length_squared <= 0.0f || !isfinite(length_squared)) {
        rotation[0] = 0.0f;
        rotation[1] = 0.0f;
        rotation[2] = 0.0f;
        rotation[3] = 1.0f;
        return;
    }
    const float inverse_length = 1.0f / sqrtf(length_squared);
    for (uint32_t component = 0u; component < 4u; component += 1u) {
        rotation[component] *= inverse_length;
    }
}

static void reference_matrix_srt_quaternion(
    const float scale[3],
    const float rotation[4],
    const float translation[3],
    float output[16]
) {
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

static void reference_slerp_shortest(
    const float lower[4],
    const float upper[4],
    float amount,
    float output[4]
) {
    float start[4];
    float end[4];
    (void)memcpy(start, lower, sizeof(start));
    (void)memcpy(end, upper, sizeof(end));

    float dot =
        start[0] * end[0] +
        start[1] * end[1] +
        start[2] * end[2] +
        start[3] * end[3];
    if (dot < 0.0f) {
        dot = -dot;
        for (uint32_t component = 0u; component < 4u; ++component) {
            end[component] = -end[component];
        }
    }
    if (fabsf(dot) >= 1.0f) {
        (void)memcpy(output, start, sizeof(start));
        return;
    }
    if (dot > 0.95f) {
        for (uint32_t component = 0u; component < 4u; ++component) {
            output[component] =
                start[component] +
                amount * (end[component] - start[component]);
        }
        reference_normalize_quaternion(output);
        return;
    }

    const float angle = acosf(dot);
    const float sine = sqrtf(1.0f - dot * dot);
    if (fabsf(sine) < 0.000001f) {
        for (uint32_t component = 0u; component < 4u; ++component) {
            output[component] =
                start[component] * 0.5f + end[component] * 0.5f;
        }
        return;
    }
    const float start_weight = sinf((1.0f - amount) * angle) / sine;
    const float end_weight = sinf(amount * angle) / sine;
    for (uint32_t component = 0u; component < 4u; ++component) {
        output[component] =
            start[component] * start_weight +
            end[component] * end_weight;
    }
}

static void reference_multiply_matrix(
    const float left[16],
    const float right[16],
    float output[16]
) {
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

static bool reference_world_matrix(
    const cgltf_data *data,
    const float *local_matrices,
    float *world_matrices,
    uint8_t *states,
    cgltf_size node_index
) {
    if (states[node_index] == 2u) {
        return true;
    }
    if (states[node_index] == 1u) {
        return false;
    }
    states[node_index] = 1u;
    const cgltf_node *node = &data->nodes[node_index];
    const float *local = &local_matrices[node_index * 16u];
    float *world = &world_matrices[node_index * 16u];
    if (node->parent == NULL) {
        (void)memcpy(world, local, sizeof(float) * 16u);
    } else {
        const ptrdiff_t parent_index = node->parent - data->nodes;
        if (
            parent_index < 0 ||
            (cgltf_size)parent_index >= data->nodes_count ||
            !reference_world_matrix(
                data,
                local_matrices,
                world_matrices,
                states,
                (cgltf_size)parent_index
            )
        ) {
            return false;
        }
        reference_multiply_matrix(
            &world_matrices[(cgltf_size)parent_index * 16u],
            local,
            world
        );
    }
    states[node_index] = 2u;
    return true;
}

static bool reference_sample_local_transforms(
    const ReferenceLibrary *library,
    uint32_t animation_index,
    float time,
    float *translations,
    float *rotations,
    float *scales,
    uint8_t *animated_nodes
) {
    if (
        library == NULL ||
        library->data == NULL ||
        !isfinite(time) ||
        animation_index >= library->data->animations_count ||
        translations == NULL ||
        rotations == NULL ||
        scales == NULL ||
        animated_nodes == NULL
    ) {
        return false;
    }
    const cgltf_data *data = library->data;
    (void)memset(
        translations,
        0,
        data->nodes_count * 3u * sizeof(float)
    );
    (void)memset(
        rotations,
        0,
        data->nodes_count * 4u * sizeof(float)
    );
    (void)memset(
        scales,
        0,
        data->nodes_count * 3u * sizeof(float)
    );
    (void)memset(
        animated_nodes,
        0,
        data->nodes_count * sizeof(uint8_t)
    );

    for (cgltf_size index = 0u; index < data->nodes_count; index += 1u) {
        const cgltf_node *node = &data->nodes[index];
        float *translation = &translations[index * 3u];
        float *rotation = &rotations[index * 4u];
        float *scale = &scales[index * 3u];
        if (node->has_translation) {
            (void)memcpy(translation, node->translation, sizeof(float) * 3u);
        }
        if (node->has_rotation) {
            (void)memcpy(rotation, node->rotation, sizeof(float) * 4u);
        } else {
            rotation[3] = 1.0f;
        }
        if (node->has_scale) {
            (void)memcpy(scale, node->scale, sizeof(float) * 3u);
        } else {
            scale[0] = 1.0f;
            scale[1] = 1.0f;
            scale[2] = 1.0f;
        }
    }

    const cgltf_animation *animation = &data->animations[animation_index];
    bool valid = true;
    for (cgltf_size index = 0u;
         valid && index < animation->channels_count;
         index += 1u) {
        const cgltf_animation_channel *channel =
            &animation->channels[index];
        if (channel->target_node == NULL) {
            continue;
        }
        const ptrdiff_t node_index = channel->target_node - data->nodes;
        if (
            node_index < 0 ||
            (cgltf_size)node_index >= data->nodes_count
        ) {
            valid = false;
            break;
        }
        float *target = NULL;
        cgltf_size component_count = 0u;
        switch (channel->target_path) {
            case cgltf_animation_path_type_translation:
                target = &translations[(cgltf_size)node_index * 3u];
                component_count = 3u;
                break;
            case cgltf_animation_path_type_rotation:
                target = &rotations[(cgltf_size)node_index * 4u];
                component_count = 4u;
                break;
            case cgltf_animation_path_type_scale:
                target = &scales[(cgltf_size)node_index * 3u];
                component_count = 3u;
                break;
            case cgltf_animation_path_type_weights:
            case cgltf_animation_path_type_invalid:
            case cgltf_animation_path_type_max_enum:
            default:
                continue;
        }
        valid = reference_sample_value(
            channel->sampler,
            time,
            component_count,
            channel->target_path ==
                cgltf_animation_path_type_rotation,
            target
        );
        animated_nodes[(cgltf_size)node_index] = 1u;
        if (
            valid &&
            channel->target_path == cgltf_animation_path_type_rotation
        ) {
            reference_normalize_quaternion(target);
        }
    }
    return valid;
}

static bool reference_build_skin_matrices(
    const ReferenceLibrary *library,
    uint32_t skin_index,
    const float *translations,
    const float *rotations,
    const float *scales,
    const uint8_t *animated_nodes,
    float *matrices,
    uint32_t matrix_capacity
) {
    if (
        library == NULL ||
        library->data == NULL ||
        skin_index >= library->data->skins_count ||
        translations == NULL ||
        rotations == NULL ||
        scales == NULL ||
        animated_nodes == NULL ||
        matrices == NULL
    ) {
        return false;
    }
    const cgltf_data *data = library->data;
    const cgltf_skin *skin = &data->skins[skin_index];
    if (
        skin->joints_count == 0u ||
        skin->joints_count > matrix_capacity ||
        data->nodes_count == 0u ||
        data->nodes_count > SIZE_MAX / (sizeof(float) * 16u)
    ) {
        return false;
    }
    float *local_matrices = calloc(data->nodes_count * 16u, sizeof(float));
    float *world_matrices = calloc(data->nodes_count * 16u, sizeof(float));
    uint8_t *states = calloc(data->nodes_count, sizeof(uint8_t));
    if (
        local_matrices == NULL ||
        world_matrices == NULL ||
        states == NULL
    ) {
        free(states);
        free(world_matrices);
        free(local_matrices);
        return false;
    }
    for (cgltf_size index = 0u; index < data->nodes_count; index += 1u) {
        const cgltf_node *node = &data->nodes[index];
        float *local = &local_matrices[index * 16u];
        if (node->has_matrix && animated_nodes[index] == 0u) {
            (void)memcpy(local, node->matrix, sizeof(float) * 16u);
        } else {
            reference_matrix_srt_quaternion(
                &scales[index * 3u],
                &rotations[index * 4u],
                &translations[index * 3u],
                local
            );
        }
    }
    // Every local transform is set before any world transform is composed:
    // a parent may come after its children in the node list (Blender exports
    // put the armature last), and composing early multiplied by a zero matrix.
    bool valid = true;
    for (cgltf_size index = 0u;
         valid && index < data->nodes_count;
         index += 1u) {
        valid = reference_world_matrix(
            data,
            local_matrices,
            world_matrices,
            states,
            index
        );
    }

    static const float identity[16] = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    };
    for (cgltf_size joint_index = 0u;
         valid && joint_index < skin->joints_count;
         joint_index += 1u) {
        const ptrdiff_t node_index = skin->joints[joint_index] - data->nodes;
        float inverse_bind[16];
        if (
            node_index < 0 ||
            (cgltf_size)node_index >= data->nodes_count
        ) {
            valid = false;
            break;
        }
        if (skin->inverse_bind_matrices != NULL) {
            valid = cgltf_accessor_read_float(
                skin->inverse_bind_matrices,
                joint_index,
                inverse_bind,
                16u
            );
        } else {
            (void)memcpy(inverse_bind, identity, sizeof(identity));
        }
        if (valid) {
            reference_multiply_matrix(
                &world_matrices[(cgltf_size)node_index * 16u],
                inverse_bind,
                &matrices[joint_index * 16u]
            );
        }
    }
    free(states);
    free(world_matrices);
    free(local_matrices);
    return valid;
}

static bool reference_library_sample_skin_blended(
    const ReferenceLibrary *library,
    const uint32_t *animation_indices,
    const float *animation_times,
    const float *animation_weights,
    uint32_t sample_count,
    uint32_t skin_index,
    float *matrices,
    uint32_t matrix_capacity
) {
    if (
        library == NULL ||
        library->data == NULL ||
        animation_indices == NULL ||
        animation_times == NULL ||
        animation_weights == NULL ||
        sample_count == 0u ||
        skin_index >= library->data->skins_count ||
        matrices == NULL
    ) {
        return false;
    }
    const cgltf_data *data = library->data;
    if (
        data->nodes_count == 0u ||
        data->nodes_count > SIZE_MAX / (sizeof(float) * 16u)
    ) {
        return false;
    }
    float weight_sum = 0.0f;
    for (uint32_t sample = 0u; sample < sample_count; sample += 1u) {
        if (
            animation_indices[sample] >= data->animations_count ||
            !isfinite(animation_times[sample]) ||
            !isfinite(animation_weights[sample]) ||
            animation_weights[sample] < 0.0f
        ) {
            return false;
        }
        weight_sum += animation_weights[sample];
    }
    if (!isfinite(weight_sum) || weight_sum <= 0.0f) {
        return false;
    }

    float *translations = calloc(data->nodes_count * 3u, sizeof(float));
    float *rotations = calloc(data->nodes_count * 4u, sizeof(float));
    float *scales = calloc(data->nodes_count * 3u, sizeof(float));
    float *sample_translations =
        calloc(data->nodes_count * 3u, sizeof(float));
    float *sample_rotations =
        calloc(data->nodes_count * 4u, sizeof(float));
    float *sample_scales =
        calloc(data->nodes_count * 3u, sizeof(float));
    float *rotation_weight_sums =
        calloc(data->nodes_count, sizeof(float));
    uint8_t *animated_nodes =
        calloc(data->nodes_count, sizeof(uint8_t));
    uint8_t *sample_animated_nodes =
        calloc(data->nodes_count, sizeof(uint8_t));
    if (
        translations == NULL ||
        rotations == NULL ||
        scales == NULL ||
        sample_translations == NULL ||
        sample_rotations == NULL ||
        sample_scales == NULL ||
        rotation_weight_sums == NULL ||
        animated_nodes == NULL ||
        sample_animated_nodes == NULL
    ) {
        free(sample_animated_nodes);
        free(animated_nodes);
        free(rotation_weight_sums);
        free(sample_scales);
        free(sample_rotations);
        free(sample_translations);
        free(scales);
        free(rotations);
        free(translations);
        return false;
    }

    bool valid = true;
    for (uint32_t sample = 0u;
         valid && sample < sample_count;
         sample += 1u) {
        valid = reference_sample_local_transforms(
            library,
            animation_indices[sample],
            animation_times[sample],
            sample_translations,
            sample_rotations,
            sample_scales,
            sample_animated_nodes
        );
        const float weight = animation_weights[sample] / weight_sum;
        for (cgltf_size node = 0u;
             valid && node < data->nodes_count;
             node += 1u) {
            for (uint32_t component = 0u; component < 3u; component += 1u) {
                translations[node * 3u + component] +=
                    sample_translations[node * 3u + component] * weight;
                scales[node * 3u + component] +=
                    sample_scales[node * 3u + component] * weight;
            }
            if (weight > 0.0f) {
                float *rotation = &rotations[node * 4u];
                const float *sample_rotation =
                    &sample_rotations[node * 4u];
                const float previous_weight =
                    rotation_weight_sums[node];
                if (previous_weight <= 0.0f) {
                    (void)memcpy(
                        rotation,
                        sample_rotation,
                        sizeof(float) * 4u
                    );
                } else {
                    reference_slerp_shortest(
                        rotation,
                        sample_rotation,
                        weight / (previous_weight + weight),
                        rotation
                    );
                }
                rotation_weight_sums[node] = previous_weight + weight;
            }
            animated_nodes[node] |= sample_animated_nodes[node];
        }
    }
    if (valid) {
        valid = reference_build_skin_matrices(
            library,
            skin_index,
            translations,
            rotations,
            scales,
            animated_nodes,
            matrices,
            matrix_capacity
        );
    }

    free(sample_animated_nodes);
    free(animated_nodes);
    free(rotation_weight_sums);
    free(sample_scales);
    free(sample_rotations);
    free(sample_translations);
    free(scales);
    free(rotations);
    free(translations);
    return valid;
}

/* ------------------------------------------------------------------ The comparisons */

/* A float pattern no sampler writes: the values a partial write leaves show as it. */
static const uint32_t sentinel_bits = 0x7fc0beefu;

static void fill_sentinel(float *values, size_t count) {
    for (size_t index = 0u; index < count; ++index) {
        (void)memcpy(&values[index], &sentinel_bits, sizeof(float));
    }
}

typedef struct TimeList {
    float *times;
    size_t count;
    size_t capacity;
} TimeList;

static void push_time(TimeList *list, float time) {
    if (list->count == list->capacity) {
        list->capacity = list->capacity == 0u ? 256u : list->capacity * 2u;
        list->times = realloc(list->times, list->capacity * sizeof(float));
        assert(list->times != NULL);
    }
    list->times[list->count++] = time;
}

static uint32_t random_state = 0x2545f491u;

static float random_unit(void) {
    random_state = random_state * 1664525u + 1013904223u;
    return (float)(random_state >> 8) / 16777216.0f;
}

/* The times a clip is sampled at: around every key of every channel it reads, outside its range, and random ones. */
static TimeList clip_times(const cgltf_animation *animation) {
    TimeList list = {0};
    float first = INFINITY;
    float last = -INFINITY;
    for (cgltf_size index = 0u; index < animation->samplers_count; ++index) {
        const cgltf_accessor *input = animation->samplers[index].input;
        float previous = 0.0f;
        for (cgltf_size key = 0u; key < input->count; ++key) {
            float time = 0.0f;
            if (!cgltf_accessor_read_float(input, key, &time, 1u)) {
                break;
            }
            push_time(&list, time);
            push_time(&list, nextafterf(time, -INFINITY));
            push_time(&list, nextafterf(time, INFINITY));
            if (key > 0u) {
                push_time(&list, 0.5f * (previous + time));
                push_time(&list, previous + 0.25f * (time - previous));
            }
            previous = time;
            first = fminf(first, time);
            last = fmaxf(last, time);
        }
    }
    const float outside[] = {-1000.0f, -1.0f, -0.0f, 0.0f, 1.0e-7f, 1.0f, 1000.0f, 3.0e38f, -3.0e38f};
    for (size_t index = 0u; index < sizeof(outside) / sizeof(outside[0]); ++index) {
        push_time(&list, outside[index]);
    }
    if (isfinite(first) && isfinite(last)) {
        push_time(&list, first - 0.5f);
        push_time(&list, last + 0.5f);
        for (int index = 0; index < 64; ++index) {
            push_time(&list, first - 0.25f + (last - first + 0.5f) * random_unit());
        }
    }
    return list;
}

static cgltf_data *load_reference(const char *path) {
    cgltf_options options;
    memset(&options, 0, sizeof(options));
    cgltf_data *data = NULL;
    cgltf_result result = cgltf_parse_file(&options, path, &data);
    if (result == cgltf_result_success) {
        result = cgltf_load_buffers(&options, data, path);
    }
    if (result == cgltf_result_success) {
        result = cgltf_validate(data);
    }
    assert(result == cgltf_result_success);
    return data;
}

/* Fewer inverse binds than joints: 0.15.0 read past the accessor (undefined; never compared), 0.16.0 fails the skin. */
static bool short_inverse_binds(const cgltf_skin *skin) {
    return skin->inverse_bind_matrices != NULL && skin->inverse_bind_matrices->count < skin->joints_count;
}

typedef struct Counts {
    uint64_t channel_samples;
    uint64_t channel_failures;
    uint64_t palettes;
    uint64_t palette_failures;
    uint64_t blends;
} Counts;

/* Every sampled channel of clip `animation_index` at every time: v0.15.0's value and the decoded one. */
static void compare_channels(
    const BTBHGPUAnimationLibrary *library,
    const cgltf_data *data,
    uint32_t animation_index,
    const TimeList *times,
    Counts *counts
) {
    const cgltf_animation *animation = &data->animations[animation_index];
    /* v0.15.0 fails a clip when any channel fails; whether one does never depends on the time. */
    bool clip_fails = false;
    for (cgltf_size channel_index = 0u; channel_index < animation->channels_count; ++channel_index) {
        const cgltf_animation_channel *channel = &animation->channels[channel_index];
        cgltf_size component_count = 0u;
        switch (channel->target_path) {
            case cgltf_animation_path_type_translation:
            case cgltf_animation_path_type_scale:
                component_count = 3u;
                break;
            case cgltf_animation_path_type_rotation:
                component_count = 4u;
                break;
            default:
                break;
        }
        if (channel->target_node == NULL || component_count == 0u) {
            float value[4];
            assert(!btbh_gpu_animation_library_sample_channel(library, animation_index, (uint32_t)channel_index,
                0.0f, value));
            continue;
        }
        size_t failures = 0u;
        for (size_t index = 0u; index < times->count; ++index) {
            float value[4];
            fill_sentinel(value, 4u);
            failures += reference_sample_value(channel->sampler, times->times[index], component_count,
                channel->target_path == cgltf_animation_path_type_rotation, value) ? 0u : 1u;
        }
        assert(failures == 0u || failures == times->count);
        clip_fails |= failures > 0u;
    }
    for (cgltf_size channel_index = 0u; channel_index < animation->channels_count; ++channel_index) {
        const cgltf_animation_channel *channel = &animation->channels[channel_index];
        const bool rotation = channel->target_path == cgltf_animation_path_type_rotation;
        const cgltf_size component_count = rotation ? 4u : 3u;
        if (channel->target_node == NULL ||
            (channel->target_path != cgltf_animation_path_type_translation && !rotation &&
             channel->target_path != cgltf_animation_path_type_scale)) {
            continue;
        }
        for (size_t index = 0u; index < times->count; ++index) {
            const float time = times->times[index];
            float expected[4];
            float actual[4];
            fill_sentinel(expected, 4u);
            fill_sentinel(actual, 4u);
            const bool expected_ok = reference_sample_value(channel->sampler, time, component_count, rotation,
                expected);
            const bool actual_ok = btbh_gpu_animation_library_sample_channel(library, animation_index,
                (uint32_t)channel_index, time, actual);
            counts->channel_samples += 1u;
            if (clip_fails) {
                assert(!actual_ok);
                counts->channel_failures += 1u;
                continue;
            }
            assert(expected_ok && actual_ok);
            if (memcmp(expected, actual, sizeof(expected)) != 0) {
                fprintf(stderr, "clip %u channel %u at %.9g: expected %.9g %.9g %.9g %.9g, got %.9g %.9g %.9g %.9g\n",
                    animation_index, (unsigned)channel_index, (double)time, (double)expected[0],
                    (double)expected[1], (double)expected[2], (double)expected[3], (double)actual[0],
                    (double)actual[1], (double)actual[2], (double)actual[3]);
            }
            assert(memcmp(expected, actual, sizeof(expected)) == 0);
        }
    }
}

/* A blend of `count` clips through a pose against v0.15.0's, for every skin. */
static void compare_blend(
    const BTBHGPUAnimationLibrary *library,
    ReferenceLibrary *reference,
    const uint32_t *indices,
    const float *sample_times,
    const float *weights,
    uint32_t count,
    float *expected,
    float *actual,
    Counts *counts
) {
    BTBHGPUAnimationPose *pose = btbh_gpu_animation_pose_create(library);
    assert(pose != NULL);
    const bool set = btbh_gpu_animation_pose_set_samples(pose, indices, sample_times, weights, count) != 0u;
    for (cgltf_size skin = 0u; skin < reference->data->skins_count; ++skin) {
        const uint32_t joint_count = (uint32_t)reference->data->skins[skin].joints_count;
        const size_t floats = (size_t)joint_count * 16u;
        fill_sentinel(expected, floats);
        fill_sentinel(actual, floats);
        const bool actual_ok =
            set && btbh_gpu_animation_pose_sample_skin(pose, (uint32_t)skin, actual, joint_count) != 0u;
        if (short_inverse_binds(&reference->data->skins[skin])) {
            assert(!actual_ok);
            counts->blends += 1u;
            continue;
        }
        const bool expected_ok = reference_library_sample_skin_blended(reference, indices, sample_times, weights,
            count, (uint32_t)skin, expected, joint_count);
        assert(expected_ok == actual_ok);
        if (expected_ok) {
            assert(memcmp(expected, actual, floats * sizeof(float)) == 0);
        }
        counts->blends += 1u;
    }
    btbh_gpu_animation_pose_destroy(pose);
}

static void compare_file(const char *path, bool must_have_clips) {
    BTBHGPUAnimationLibraryReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUAnimationLibrary *library = btbh_gpu_animation_library_load(path, &report);
    if (library == NULL) {
        assert(!must_have_clips);
        printf("%s: no clips (%s)\n", path, report.message);
        return;
    }
    ReferenceLibrary reference = {load_reference(path)};
    const cgltf_data *data = reference.data;
    assert(report.animation_count == data->animations_count);
    Counts counts;
    memset(&counts, 0, sizeof(counts));

    size_t most_joints = 1u;
    for (cgltf_size skin = 0u; skin < data->skins_count; ++skin) {
        if (data->skins[skin].joints_count > most_joints) {
            most_joints = data->skins[skin].joints_count;
        }
    }
    float *expected = malloc(most_joints * 16u * sizeof(float));
    float *actual = malloc(most_joints * 16u * sizeof(float));
    assert(expected != NULL && actual != NULL);
    TimeList *all_times = calloc(data->animations_count, sizeof(TimeList));
    assert(all_times != NULL);

    for (uint32_t animation = 0u; animation < (uint32_t)data->animations_count; ++animation) {
        all_times[animation] = clip_times(&data->animations[animation]);
        const TimeList *times = &all_times[animation];
        compare_channels(library, data, animation, times, &counts);
        const float one = 1.0f;
        for (cgltf_size skin = 0u; skin < data->skins_count; ++skin) {
            const uint32_t joint_count = btbh_gpu_animation_library_skin_joint_count(library, (uint32_t)skin);
            assert(joint_count == data->skins[skin].joints_count);
            const size_t floats = (size_t)joint_count * 16u;
            for (size_t index = 0u; index < times->count; ++index) {
                const float time = times->times[index];
                fill_sentinel(expected, floats);
                fill_sentinel(actual, floats);
                const bool actual_ok = btbh_gpu_animation_library_sample_skin(library, animation, time,
                    (uint32_t)skin, actual, joint_count);
                if (short_inverse_binds(&data->skins[skin])) {
                    assert(!actual_ok);
                    counts.palettes += 1u;
                    counts.palette_failures += 1u;
                    continue;
                }
                const bool expected_ok = reference_library_sample_skin_blended(&reference, &animation, &time, &one,
                    1u, (uint32_t)skin, expected, joint_count);
                assert(expected_ok == actual_ok);
                counts.palettes += 1u;
                if (!expected_ok) {
                    counts.palette_failures += 1u;
                    continue;
                }
                if (memcmp(expected, actual, floats * sizeof(float)) != 0) {
                    fprintf(stderr, "clip %u skin %u at %.9g: the palette differs\n", animation, (unsigned)skin,
                        (double)time);
                }
                assert(memcmp(expected, actual, floats * sizeof(float)) == 0);
            }
            /* Too small a palette fails in both. */
            if (joint_count > 1u) {
                const float time = times->count > 0u ? times->times[0] : 0.0f;
                assert(!reference_library_sample_skin_blended(&reference, &animation, &time, &one, 1u,
                    (uint32_t)skin, expected, joint_count - 1u));
                assert(!btbh_gpu_animation_library_sample_skin(library, animation, time, (uint32_t)skin, actual,
                    joint_count - 1u));
            }
        }
    }

    /* Blends: each clip with the next (and the one after), at random times of theirs, under a few weightings. */
    const uint32_t clip_count = (uint32_t)data->animations_count;
    const float weightings[][3] = {
        {0.5f, 0.5f, 0.0f}, {0.3f, 0.7f, 0.0f}, {1.0f, 0.0f, 0.0f}, {0.0f, 2.0f, 0.0f}, {0.2f, 0.3f, 0.5f},
        {3.0f, 1.0f, 0.25f},
    };
    for (uint32_t first = 0u; first < clip_count; ++first) {
        for (size_t weighting = 0u; weighting < sizeof(weightings) / sizeof(weightings[0]); ++weighting) {
            for (int round = 0; round < 8; ++round) {
                uint32_t indices[3];
                float sample_times[3];
                for (uint32_t sample = 0u; sample < 3u; ++sample) {
                    indices[sample] = (first + sample) % clip_count;
                    const TimeList *times = &all_times[indices[sample]];
                    sample_times[sample] = times->count > 0u
                        ? times->times[(size_t)(random_unit() * (float)times->count) % times->count]
                        : 0.0f;
                }
                const uint32_t count = weightings[weighting][2] > 0.0f ? 3u : 2u;
                compare_blend(library, &reference, indices, sample_times, weightings[weighting], count, expected,
                    actual, &counts);
            }
        }
    }

    printf("%s: %u clips, %u skins, %llu channel samples (%llu of clips that can't be read), %llu palettes (%llu "
        "failing in both), %llu blends: all the same to the bit; decoded %zu bytes\n",
        path, clip_count, (unsigned)data->skins_count, (unsigned long long)counts.channel_samples,
        (unsigned long long)counts.channel_failures, (unsigned long long)counts.palettes,
        (unsigned long long)counts.palette_failures, (unsigned long long)counts.blends,
        btbh_gpu_animation_library_decoded_bytes(library));
    for (uint32_t animation = 0u; animation < clip_count; ++animation) {
        free(all_times[animation].times);
    }
    free(all_times);
    free(actual);
    free(expected);
    cgltf_free(reference.data);
    btbh_gpu_animation_library_destroy(library);
}

/* ------------------------------------------------------------------ The kept palettes */

static BTBHGPUBonePaletteKey test_key(uint64_t serial, uint32_t time_bits, uint32_t joint_count) {
    BTBHGPUBonePaletteKey key;
    memset(&key, 0, sizeof(key));
    key.serial = serial;
    key.animation_index = (uint32_t)(serial % 7u);
    key.time_bits = time_bits;
    key.skin_index = 0u;
    key.joint_count = joint_count;
    return key;
}

static void fill_palette(float *matrices, uint32_t joint_count, float seed) {
    for (uint32_t index = 0u; index < joint_count * 16u; ++index) {
        matrices[index] = seed + (float)index;
    }
}

static uint32_t kept_palettes(const BTBHGPUBonePaletteCache *cache) {
    uint32_t count = 0u;
    btbh_gpu_bone_palette_cache_read(cache, &count, NULL, NULL, NULL);
    return count;
}

/* The window finishes a frame, then a skinned scene begins in the next: the cache as that scene has it (made anew
   when the frame freed it, empty). */
static BTBHGPUBonePaletteCache *next_frame(BTBHGPUBonePaletteCache **slot) {
    assert(btbh_gpu_bone_palette_cache_begin(slot, true, false) == NULL);
    return btbh_gpu_bone_palette_cache_begin(slot, false, true);
}

static void test_palette_cache(void) {
    BTBHGPUBonePaletteCache *slot = NULL;
    /* Nothing to age, nothing made: a frame, a scene without skins. */
    assert(btbh_gpu_bone_palette_cache_begin(&slot, true, false) == NULL && slot == NULL);
    assert(btbh_gpu_bone_palette_cache_begin(&slot, false, false) == NULL && slot == NULL);
    BTBHGPUBonePaletteCache *cache = btbh_gpu_bone_palette_cache_begin(&slot, false, true);
    assert(cache != NULL && cache == slot);
    float palette[4u * 16u];
    float other[4u * 16u];
    fill_palette(palette, 4u, 1.0f);
    const BTBHGPUBonePaletteKey a = test_key(11u, 0x3f000000u, 4u);
    assert(btbh_gpu_bone_palette_cache_find(cache, &a) == NULL);
    btbh_gpu_bone_palette_cache_store(cache, &a, palette);
    const float *found = btbh_gpu_bone_palette_cache_find(cache, &a);
    assert(found != NULL && memcmp(found, palette, sizeof(palette)) == 0);
    /* Every field of the key counts. */
    BTBHGPUBonePaletteKey b = a;
    b.time_bits += 1u;
    assert(btbh_gpu_bone_palette_cache_find(cache, &b) == NULL);
    b = a;
    b.serial += 1u;
    assert(btbh_gpu_bone_palette_cache_find(cache, &b) == NULL);
    b = a;
    b.animation_index += 1u;
    assert(btbh_gpu_bone_palette_cache_find(cache, &b) == NULL);
    b = a;
    b.skin_index = 1u;
    assert(btbh_gpu_bone_palette_cache_find(cache, &b) == NULL);
    b = a;
    b.joint_count = 3u;
    assert(btbh_gpu_bone_palette_cache_find(cache, &b) == NULL);
    /* A second store under the key keeps the first copy. */
    fill_palette(other, 4u, 100.0f);
    btbh_gpu_bone_palette_cache_store(cache, &a, other);
    assert(memcmp(btbh_gpu_bone_palette_cache_find(cache, &a), palette, sizeof(palette)) == 0);
    assert(kept_palettes(cache) == 1u);

    /* Unused for BTBH_GPU_BONE_PALETTE_MAX_AGE frames it stays, however many scenes each frame renders into targets
       (here 9, the window's frame and 8 target views); one more frame and it goes. */
    for (uint32_t use = 0u; use < BTBH_GPU_BONE_PALETTE_MAX_AGE; ++use) {
        assert(next_frame(&slot) == cache);
        for (int scene = 0; scene < 8; ++scene) {
            assert(btbh_gpu_bone_palette_cache_begin(&slot, false, true) == cache);
        }
        assert(kept_palettes(cache) == 1u);
    }
    cache = next_frame(&slot);
    assert(kept_palettes(cache) == 0u);
    assert(btbh_gpu_bone_palette_cache_find(cache, &a) == NULL);

    /* Scenes without a frame (a host that only renders into targets) count a use every
       BTBH_GPU_BONE_PALETTE_SCENES_PER_USE. */
    btbh_gpu_bone_palette_cache_store(cache, &a, palette);
    uint32_t scenes = 0u;
    while (kept_palettes(cache) == 1u) {
        assert(btbh_gpu_bone_palette_cache_begin(&slot, false, true) == cache);
        scenes += 1u;
        assert(scenes <= BTBH_GPU_BONE_PALETTE_SCENES_PER_USE * (BTBH_GPU_BONE_PALETTE_MAX_AGE + 1u));
    }
    assert(scenes > BTBH_GPU_BONE_PALETTE_SCENES_PER_USE * (BTBH_GPU_BONE_PALETTE_MAX_AGE - 1u));

    /* Frames that draw no skin (a menu) still age it, and free it once it is empty. */
    btbh_gpu_bone_palette_cache_store(cache, &a, palette);
    for (uint32_t use = 0u; use < BTBH_GPU_BONE_PALETTE_MAX_AGE; ++use) {
        assert(btbh_gpu_bone_palette_cache_begin(&slot, true, false) == NULL);
        assert(slot == cache && kept_palettes(cache) == 1u);
    }
    assert(btbh_gpu_bone_palette_cache_begin(&slot, true, false) == NULL);
    assert(slot == NULL);
    cache = btbh_gpu_bone_palette_cache_begin(&slot, false, true);
    assert(cache != NULL);

    /* The budget: a use keeps what fits; the next use's palettes push out the oldest. */
    const uint32_t big = 1000u;
    float *big_palette = malloc((size_t)big * 16u * sizeof(float));
    assert(big_palette != NULL);
    fill_palette(big_palette, big, 7.0f);
    cache = next_frame(&slot);
    const uint32_t fit = BTBH_GPU_BONE_PALETTE_BUDGET / big;
    for (uint32_t index = 0u; index <= fit; ++index) {
        const BTBHGPUBonePaletteKey key = test_key(1000u + index, 0u, big);
        btbh_gpu_bone_palette_cache_store(cache, &key, big_palette);
    }
    size_t matrices = 0u;
    size_t blocks = 0u;
    btbh_gpu_bone_palette_cache_read(cache, NULL, &matrices, &blocks, NULL);
    assert(kept_palettes(cache) == fit && matrices == (size_t)fit * big);
    assert(blocks <= BTBH_GPU_BONE_PALETTE_BUDGET);
    const BTBHGPUBonePaletteKey last = test_key(1000u + fit, 0u, big);
    assert(btbh_gpu_bone_palette_cache_find(cache, &last) == NULL);
    /* Full for this use: nothing more is kept until the next, even a palette that would fit. */
    float small_palette[16];
    fill_palette(small_palette, 1u, 3.0f);
    const BTBHGPUBonePaletteKey small = test_key(4000u, 0u, 1u);
    btbh_gpu_bone_palette_cache_store(cache, &small, small_palette);
    assert(btbh_gpu_bone_palette_cache_find(cache, &small) == NULL);
    cache = next_frame(&slot);
    const BTBHGPUBonePaletteKey newer = test_key(5000u, 0u, big);
    btbh_gpu_bone_palette_cache_store(cache, &newer, big_palette);
    assert(btbh_gpu_bone_palette_cache_find(cache, &newer) != NULL);
    btbh_gpu_bone_palette_cache_read(cache, NULL, &matrices, &blocks, NULL);
    assert(matrices == big && blocks <= BTBH_GPU_BONE_PALETTE_BUDGET);
    /* Larger than the budget: never kept. */
    float *huge = calloc((size_t)(BTBH_GPU_BONE_PALETTE_BUDGET + 1u) * 16u, sizeof(float));
    assert(huge != NULL);
    const BTBHGPUBonePaletteKey huge_key = test_key(6000u, 0u, BTBH_GPU_BONE_PALETTE_BUDGET + 1u);
    btbh_gpu_bone_palette_cache_store(cache, &huge_key, huge);
    assert(btbh_gpu_bone_palette_cache_find(cache, &huge_key) == NULL);
    free(huge);

    /* A hard cap: palettes of every size over many uses, the spares (kept for palettes of their size) counted with
       the kept palettes; whatever is kept is found as stored. */
    BTBHGPUBonePaletteCache *mixed_slot = NULL;
    for (int round = 0; round < 60; ++round) {
        BTBHGPUBonePaletteCache *mixed = next_frame(&mixed_slot);
        assert(mixed != NULL);
        const uint32_t stores = 5u + (uint32_t)(random_unit() * 40.0f);
        for (uint32_t store = 0u; store < stores; ++store) {
            const uint32_t sizes[5] = {1u, 24u, 41u, 123u, big};
            const uint32_t joint_count = sizes[(uint32_t)(random_unit() * 5.0f) % 5u];
            const BTBHGPUBonePaletteKey key = test_key(90000u + (uint64_t)round * 100u + store, 0u, joint_count);
            fill_palette(big_palette, joint_count, (float)store);
            btbh_gpu_bone_palette_cache_store(mixed, &key, big_palette);
            const float *kept = btbh_gpu_bone_palette_cache_find(mixed, &key);
            if (kept != NULL) {
                assert(memcmp(kept, big_palette, (size_t)joint_count * 16u * sizeof(float)) == 0);
            }
            btbh_gpu_bone_palette_cache_read(mixed, NULL, &matrices, &blocks, NULL);
            assert(matrices <= blocks && blocks <= BTBH_GPU_BONE_PALETTE_BUDGET);
        }
    }
    btbh_gpu_bone_palette_cache_destroy(mixed_slot);
    free(big_palette);

    /* A model of the cache over many frames: random palettes found or stored each frame, the rest left alone;
       whatever was used within BTBH_GPU_BONE_PALETTE_MAX_AGE frames is found with its matrices, nothing older is. */
    enum { KEYS = 700, USES = 300 };
    static uint64_t last_use[KEYS];
    memset(last_use, 0, sizeof(last_use));
    BTBHGPUBonePaletteCache *model_slot = NULL;
    uint64_t use = 0u;
    float matrices_of_key[2u * 16u];
    for (int round = 0; round < USES; ++round) {
        BTBHGPUBonePaletteCache *model = next_frame(&model_slot);
        assert(model != NULL);
        use += 1u;
        uint32_t expected_kept = 0u;
        for (uint32_t key_index = 0u; key_index < KEYS; ++key_index) {
            if (last_use[key_index] != 0u && last_use[key_index] + BTBH_GPU_BONE_PALETTE_MAX_AGE < use) {
                last_use[key_index] = 0u;
            }
        }
        const uint32_t touched = 20u + (uint32_t)(random_unit() * 120.0f);
        for (uint32_t touch = 0u; touch < touched; ++touch) {
            const uint32_t key_index = (uint32_t)(random_unit() * (float)KEYS) % KEYS;
            const BTBHGPUBonePaletteKey key = test_key(70000u + key_index, key_index * 3u, 2u);
            fill_palette(matrices_of_key, 2u, (float)key_index);
            const float *kept = btbh_gpu_bone_palette_cache_find(model, &key);
            assert((kept != NULL) == (last_use[key_index] != 0u));
            if (kept != NULL) {
                assert(memcmp(kept, matrices_of_key, sizeof(matrices_of_key)) == 0);
            } else {
                btbh_gpu_bone_palette_cache_store(model, &key, matrices_of_key);
            }
            last_use[key_index] = use;
        }
        for (uint32_t key_index = 0u; key_index < KEYS; ++key_index) {
            expected_kept += last_use[key_index] != 0u ? 1u : 0u;
        }
        assert(kept_palettes(model) == expected_kept);
    }
    size_t bytes = 0u;
    btbh_gpu_bone_palette_cache_read(model_slot, NULL, NULL, NULL, &bytes);
    assert(bytes > 0u);
    btbh_gpu_bone_palette_cache_destroy(model_slot);
    btbh_gpu_bone_palette_cache_destroy(slot);
    btbh_gpu_bone_palette_cache_destroy(NULL);
}

/* The kept palette read's store (btbh_gpu_bone_palette_cache_store_if_room, since 0.42.0's review): a spare block of
   the palette's size or room the budget has left, else nothing; it never frees a spare, evicts a palette or marks the
   use full, where the scene's store evicts the palettes unused the longest. */
static void test_store_if_room(void) {
    enum { SMALL = 11u, BIG = 4096u };
    float small[SMALL * 16u];
    fill_palette(small, SMALL, 5.0f);
    float *big = malloc((size_t)BIG * 16u * sizeof(float));
    assert(big != NULL);
    fill_palette(big, BIG, 3.0f);
    BTBHGPUBonePaletteCache *slot = NULL;
    BTBHGPUBonePaletteCache *cache = btbh_gpu_bone_palette_cache_begin(&slot, false, true);
    assert(cache != NULL);
    assert(!btbh_gpu_bone_palette_cache_store_if_room(NULL, NULL, small));
    /* Use 1: a small palette and big ones that fill the budget with it (11 + 7 * 4096 + 4085 matrices). */
    const BTBHGPUBonePaletteKey a = test_key(100u, 1u, SMALL);
    assert(btbh_gpu_bone_palette_cache_store_if_room(cache, &a, small));
    assert(!btbh_gpu_bone_palette_cache_store_if_room(cache, &a, small));
    BTBHGPUBonePaletteKey bigs[8];
    for (uint32_t index = 0u; index < 8u; ++index) {
        bigs[index] = test_key(200u + index, 2u, index < 7u ? BIG : BTBH_GPU_BONE_PALETTE_BUDGET - SMALL - 7u * BIG);
        assert(btbh_gpu_bone_palette_cache_store_if_room(cache, &bigs[index], big));
    }
    size_t blocks = 0u;
    btbh_gpu_bone_palette_cache_read(cache, NULL, NULL, &blocks, NULL);
    assert(blocks == BTBH_GPU_BONE_PALETTE_BUDGET && kept_palettes(cache) == 9u);
    const BTBHGPUBonePaletteKey c = test_key(300u, 3u, SMALL);
    const BTBHGPUBonePaletteKey d = test_key(301u, 3u, SMALL);
    assert(!btbh_gpu_bone_palette_cache_store_if_room(cache, &c, small));
    /* Uses 2-9 use the big palettes; use 10 drops the small one (unused for 8 uses), its block a spare. */
    for (uint32_t use = 2u; use < 10u; ++use) {
        cache = next_frame(&slot);
        /* Every palette of the last use can be evicted now; full, the read's store still evicts none. */
        assert(!btbh_gpu_bone_palette_cache_store_if_room(cache, &d, big));
        assert(kept_palettes(cache) == 9u);
        for (uint32_t index = 0u; index < 8u; ++index) {
            assert(btbh_gpu_bone_palette_cache_find(cache, &bigs[index]) != NULL);
        }
    }
    cache = next_frame(&slot);
    assert(kept_palettes(cache) == 8u && btbh_gpu_bone_palette_cache_find(cache, &a) == NULL);
    btbh_gpu_bone_palette_cache_read(cache, NULL, NULL, &blocks, NULL);
    assert(blocks == BTBH_GPU_BONE_PALETTE_BUDGET);
    /* The spare of its size takes a palette; then nothing is left, and nothing is evicted. */
    assert(btbh_gpu_bone_palette_cache_store_if_room(cache, &c, small));
    assert(memcmp(btbh_gpu_bone_palette_cache_find(cache, &c), small, sizeof(small)) == 0);
    assert(!btbh_gpu_bone_palette_cache_store_if_room(cache, &d, small));
    assert(kept_palettes(cache) == 9u && btbh_gpu_bone_palette_cache_find(cache, &d) == NULL);
    /* The use isn't marked full: the scene's store keeps d, evicting the big palettes (last used in use 9). */
    btbh_gpu_bone_palette_cache_store(cache, &d, small);
    assert(btbh_gpu_bone_palette_cache_find(cache, &d) != NULL && kept_palettes(cache) == 2u);
    for (uint32_t index = 0u; index < 8u; ++index) {
        assert(btbh_gpu_bone_palette_cache_find(cache, &bigs[index]) == NULL);
    }
    /* A palette over the budget, or of no joints: never. */
    const BTBHGPUBonePaletteKey huge = test_key(400u, 4u, BTBH_GPU_BONE_PALETTE_BUDGET + 1u);
    const BTBHGPUBonePaletteKey none = test_key(401u, 4u, 0u);
    assert(!btbh_gpu_bone_palette_cache_store_if_room(cache, &huge, big));
    assert(!btbh_gpu_bone_palette_cache_store_if_room(cache, &none, small));
    assert(kept_palettes(cache) == 2u);
    btbh_gpu_bone_palette_cache_destroy(slot);
    free(big);
}

/* A pose's key: one sample takes the library's key at its clip and time; a blend a serial of its own, which stays
   while its samples are set again to the same bits and changes when they change. */
static void test_pose_keys(const char *path) {
    BTBHGPUAnimationLibraryReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUAnimationLibrary *library = btbh_gpu_animation_library_load(path, &report);
    assert(library != NULL && report.animation_count >= 2u);
    BTBHGPUAnimationLibrary *other = btbh_gpu_animation_library_load(path, &report);
    assert(other != NULL);
    BTBHGPUBonePaletteKey library_key;
    BTBHGPUBonePaletteKey other_key;
    BTBHGPUBonePaletteKey pose_key;
    assert(btbh_gpu_bone_palette_key(library, NULL, 1u, 0.25f, 0u, 5u, &library_key));
    assert(btbh_gpu_bone_palette_key(other, NULL, 1u, 0.25f, 0u, 5u, &other_key));
    /* Two loads of one file are two libraries. */
    assert(library_key.serial != other_key.serial);
    BTBHGPUAnimationPose *pose = btbh_gpu_animation_pose_create(library);
    assert(pose != NULL);
    /* No samples yet: no key. */
    assert(!btbh_gpu_bone_palette_key(NULL, pose, 0u, 0.0f, 0u, 5u, &pose_key));
    const uint32_t clip = 1u;
    const float time = 0.25f;
    const float weight = 3.0f;
    assert(btbh_gpu_animation_pose_set_samples(pose, &clip, &time, &weight, 1u));
    assert(btbh_gpu_bone_palette_key(other, pose, 0u, 9.0f, 0u, 5u, &pose_key));
    assert(memcmp(&pose_key, &library_key, sizeof(pose_key)) == 0);
    /* And the palettes the key shares are the same to the bit, for every skin that can be sampled. */
    for (uint32_t skin = 0u; skin < 2u; ++skin) {
        float from_pose[5u * 16u];
        float from_library[5u * 16u];
        const uint32_t joint_count = btbh_gpu_animation_library_skin_joint_count(library, skin);
        assert(joint_count > 0u && joint_count <= 5u);
        fill_sentinel(from_pose, 5u * 16u);
        fill_sentinel(from_library, 5u * 16u);
        assert(btbh_gpu_animation_pose_sample_skin(pose, skin, from_pose, joint_count) != 0u);
        assert(btbh_gpu_animation_library_sample_skin(library, clip, time, skin, from_library, joint_count));
        assert(memcmp(from_pose, from_library, sizeof(from_pose)) == 0);
    }
    const uint32_t clips[2] = {0u, 1u};
    float times[2] = {0.1f, 0.6f};
    const float weights[2] = {0.25f, 0.75f};
    assert(btbh_gpu_animation_pose_set_samples(pose, clips, times, weights, 2u));
    BTBHGPUBonePaletteKey blend_key;
    assert(btbh_gpu_bone_palette_key(NULL, pose, 0u, 0.0f, 0u, 5u, &blend_key));
    assert(blend_key.animation_index == UINT32_MAX);
    assert(blend_key.serial != library_key.serial && blend_key.serial != other_key.serial);
    assert(btbh_gpu_animation_pose_set_samples(pose, clips, times, weights, 2u));
    BTBHGPUBonePaletteKey again;
    assert(btbh_gpu_bone_palette_key(NULL, pose, 0u, 0.0f, 0u, 5u, &again));
    assert(memcmp(&again, &blend_key, sizeof(again)) == 0);
    times[1] = nextafterf(times[1], 1.0f);
    assert(btbh_gpu_animation_pose_set_samples(pose, clips, times, weights, 2u));
    assert(btbh_gpu_bone_palette_key(NULL, pose, 0u, 0.0f, 0u, 5u, &again));
    assert(again.serial != blend_key.serial);
    /* A refused set keeps the samples and the key. */
    const float negative[2] = {-1.0f, 1.0f};
    BTBHGPUBonePaletteKey before = again;
    assert(!btbh_gpu_animation_pose_set_samples(pose, clips, times, negative, 2u));
    assert(btbh_gpu_bone_palette_key(NULL, pose, 0u, 0.0f, 0u, 5u, &again));
    assert(memcmp(&again, &before, sizeof(again)) == 0);
    btbh_gpu_animation_pose_destroy(pose);
    btbh_gpu_animation_library_destroy(other);
    btbh_gpu_animation_library_destroy(library);
}

/* The scene's bone palettes (btbh_gpu_scene_prepare_bones) with the window's kept palettes and without, over frames
   whose poses come back, change or both: the same offsets and palettes to the bit, and the kept ones used. A model of
   three primitives (skins 0 and 1 and none), batches by library, clip and time (twins in a frame, -0 and +0, one
   material slot each), a pose of one sample (whose key a library batch shares) and a blend (twice). */
static void test_prepare_bones(const char *path) {
    BTBHGPUAnimationLibraryReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUAnimationLibrary *library = btbh_gpu_animation_library_load(path, &report);
    assert(library != NULL && report.animation_count >= 5u);
    BTBHGPUModelPrimitive primitives[3];
    memset(primitives, 0, sizeof(primitives));
    for (int32_t index = 0; index < 3; ++index) {
        primitives[index].material_slot = index;
        primitives[index].skin_index = index < 2 ? index : -1;
    }
    BTBHGPUModel model;
    memset(&model, 0, sizeof(model));
    model.primitives = primitives;
    model.primitive_count = 3u;
    BTBHGPUAnimationPose *single = btbh_gpu_animation_pose_create(library);
    BTBHGPUAnimationPose *blend = btbh_gpu_animation_pose_create(library);
    assert(single != NULL && blend != NULL);
    enum { BATCHES = 11 };
    static const uint32_t clips[BATCHES] = {0u, 0u, 1u, 2u, 0u, 0u, 0u, 3u, 4u, 0u, 0u};
    static const int32_t slots[BATCHES] = {-1, -1, 1, -1, -1, -1, -1, -1, 0, -1, -1};
    BTBHGPUBonePaletteCache *cache = NULL;
    for (int frame = 0; frame < 8; ++frame) {
        /* Frames 0-1 the same poses, 2-3 two of them moved, 4-7 three moved. */
        const float moved = frame < 2 ? 0.0f : frame < 4 ? 0.125f : 0.375f;
        const float times[BATCHES] = {
            0.25f, 0.25f, 0.31f + moved, 0.7f, 0.0f, 0.0f, 0.0f, 1.0f + moved, 0.6f, -0.0f, 0.0f
        };
        const uint32_t single_clip = 2u;
        const float single_time = 0.7f;
        const float single_weight = 2.0f;
        assert(btbh_gpu_animation_pose_set_samples(single, &single_clip, &single_time, &single_weight, 1u));
        const uint32_t blend_clips[2] = {0u, 4u};
        const float blend_times[2] = {0.3f + (frame >= 4 ? moved : 0.0f), 0.9f};
        const float blend_weights[2] = {1.0f, 3.0f};
        assert(btbh_gpu_animation_pose_set_samples(blend, blend_clips, blend_times, blend_weights, 2u));
        BTBHGPUSceneGeometryBatch batches[BATCHES];
        memset(batches, 0, sizeof(batches));
        for (uint32_t index = 0u; index < BATCHES; ++index) {
            batches[index].kind = BTBH_GPU_SCENE_GEOMETRY_MODEL;
            batches[index].model = &model;
            batches[index].material_slot = slots[index];
            batches[index].animation_library = library;
            batches[index].animation_index = clips[index];
            batches[index].animation_time = times[index];
        }
        batches[4].animation_pose = single;
        batches[5].animation_pose = blend;
        batches[6].animation_pose = blend;

        uint32_t *expected_offsets = NULL;
        uint32_t *actual_offsets = NULL;
        float *expected_matrices = NULL;
        float *actual_matrices = NULL;
        uint32_t expected_geometries = 0u;
        uint32_t actual_geometries = 0u;
        uint32_t expected_bones = 0u;
        uint32_t actual_bones = 0u;
        uint32_t hits = 0u;
        assert(btbh_gpu_scene_prepare_bones_for_test(batches, BATCHES, NULL, &expected_offsets,
            &expected_geometries, &expected_matrices, &expected_bones, NULL));
        assert(btbh_gpu_scene_prepare_bones_for_test(batches, BATCHES, &cache, &actual_offsets,
            &actual_geometries, &actual_matrices, &actual_bones, &hits));
        assert(cache != NULL);
        assert(expected_geometries == actual_geometries && expected_bones == actual_bones);
        assert(memcmp(expected_offsets, actual_offsets, (size_t)expected_geometries * 2u * sizeof(uint32_t)) == 0);
        assert(memcmp(expected_matrices, actual_matrices, (size_t)expected_bones * 16u * sizeof(float)) == 0);
        /* The palettes a frame samples, one a distinct offset. Kept ones: in frame 0 only those whose key an earlier
           sample of the frame shares (the pose of one sample and the clip-2 batch, both skins); from frame 1 on, all
           but what moved (all in frames 1, 3 and 5-7). */
        uint32_t samples = 0u;
        for (uint32_t geometry = 0u; geometry < expected_geometries; ++geometry) {
            bool first = expected_offsets[geometry] != UINT32_MAX;
            for (uint32_t other = 0u; first && other < geometry; ++other) {
                first = expected_offsets[other] != expected_offsets[geometry];
            }
            samples += first ? 1u : 0u;
        }
        if (frame == 0) {
            assert(hits == 2u);
        } else if (frame == 2 || frame == 4) {
            assert(hits > 0u && hits < samples);
        } else {
            assert(hits == samples);
        }
        free(actual_matrices);
        free(actual_offsets);
        free(expected_matrices);
        free(expected_offsets);
        /* The window finishes the frame. */
        (void)btbh_gpu_bone_palette_cache_begin(&cache, true, false);
    }
    btbh_gpu_bone_palette_cache_destroy(cache);
    btbh_gpu_animation_pose_destroy(blend);
    btbh_gpu_animation_pose_destroy(single);
    btbh_gpu_animation_library_destroy(library);
}

/* ------------------------------------------------------------------ The kept palette read (since 0.42.0) */

#if !defined(BTBH_GPU_HAS_ANIMATION_POSE_KEPT_PALETTE) || BTBH_GPU_HAS_ANIMATION_POSE_KEPT_PALETTE != 1
#error "BTBH_GPU_HAS_ANIMATION_POSE_KEPT_PALETTE is defined (0.42.0)"
#endif

/* layered-rig.gltf: one skin of 11 joints over 12 nodes; its clips Walk, Dig and Wave; its arms nodes 8 and 9 under
   the chest, node 7. */
#define RIG_JOINTS 11u
#define RIG_NODES 12u
#define RIG_PALETTE_FLOATS (RIG_JOINTS * 16u)
enum { RIG_WALK = 0, RIG_DIG = 1, RIG_WAVE = 2 };

static bool is_sentinel(const float *values, size_t count) {
    for (size_t index = 0u; index < count; ++index) {
        if (memcmp(&values[index], &sentinel_bits, sizeof(float)) != 0) {
            return false;
        }
    }
    return true;
}

/* A scene of the window draws one batch of a model whose one primitive skin 0 skins, posed by `pose`, or by `library`
   at the clip and time when pose is NULL: the scene's bones step with the window's kept palettes, as a present runs
   it. Its palette into `palette`; returns the palettes it copied from the kept ones rather than sampled (0 or 1). */
static uint32_t draw_rig(
    BTBHGPUWindow *window,
    BTBHGPUAnimationLibrary *library,
    BTBHGPUAnimationPose *pose,
    uint32_t clip,
    float time,
    float *palette
) {
    BTBHGPUModelPrimitive primitive;
    memset(&primitive, 0, sizeof(primitive));
    primitive.skin_index = 0;
    BTBHGPUModel model;
    memset(&model, 0, sizeof(model));
    model.primitives = &primitive;
    model.primitive_count = 1u;
    BTBHGPUSceneGeometryBatch batch;
    memset(&batch, 0, sizeof(batch));
    batch.kind = BTBH_GPU_SCENE_GEOMETRY_MODEL;
    batch.model = &model;
    batch.material_slot = -1;
    batch.animation_library = library;
    batch.animation_pose = pose;
    batch.animation_index = clip;
    batch.animation_time = time;
    uint32_t *offsets = NULL;
    float *matrices = NULL;
    uint32_t geometries = 0u;
    uint32_t bones = 0u;
    uint32_t hits = UINT32_MAX;
    assert(btbh_gpu_scene_prepare_bones_for_test(&batch, 1u, &window->bone_palette_cache, &offsets, &geometries,
        &matrices, &bones, &hits));
    assert(geometries == 1u && bones == RIG_JOINTS && offsets[0] == 0u && hits <= 1u);
    memcpy(palette, matrices, RIG_PALETTE_FLOATS * sizeof(float));
    free(matrices);
    free(offsets);
    return hits;
}

/* The window finishes a frame (btbh_gpu_window_finish_pending_frame's call): its kept palettes age a use. */
static void finish_frame(BTBHGPUWindow *window) {
    if (window->bone_palette_cache != NULL) {
        (void)btbh_gpu_bone_palette_cache_begin(&window->bone_palette_cache, true, false);
    }
}

/* sample_skin's palette of the rig's skin for the pose, over a sentinel. */
static void rig_expected(const BTBHGPUAnimationPose *pose, float *palette) {
    fill_sentinel(palette, RIG_PALETTE_FLOATS);
    assert(btbh_gpu_animation_pose_sample_skin(pose, 0u, palette, RIG_JOINTS) != 0u);
}

/* A read of the rig's skin through the window, over a sentinel, *sampled 2 before it. */
static uint32_t rig_read(BTBHGPUWindow *window, const BTBHGPUAnimationPose *pose, float *palette, uint8_t *sampled) {
    fill_sentinel(palette, RIG_PALETTE_FLOATS);
    *sampled = 2u;
    return btbh_gpu_window_animation_pose_kept_palette(window, pose, 0u, palette, RIG_JOINTS, sampled);
}

static uint32_t window_kept_palettes(const BTBHGPUWindow *window) {
    return kept_palettes(window->bone_palette_cache);
}

/* The rig's mask 1: the arms whole, the chest half, nothing else. */
static void set_arms_mask(BTBHGPUAnimationPose *pose, float chest) {
    float weights[RIG_NODES];
    for (uint32_t node = 0u; node < RIG_NODES; ++node) {
        weights[node] = node == 8u || node == 9u ? 1.0f : 0.0f;
    }
    weights[7] = chest;
    assert(btbh_gpu_animation_pose_set_mask(pose, 1u, weights, RIG_NODES) == 1u);
}

/* The time a read takes, kept and sampled, on the rig (a record, not a gate): the best of 10 rounds of 4000. */
static void time_kept_palette(BTBHGPUWindow *window, BTBHGPUAnimationPose *const poses[3]) {
    float palette[RIG_PALETTE_FLOATS];
    const uint32_t rounds = 10u;
    const uint32_t reads = 4000u;
    /* [pose][0]: the kept read; [pose][1]: sample_skin. */
    double best[3][2] = {{1e30, 1e30}, {1e30, 1e30}, {1e30, 1e30}};
    uint8_t sampled = 2u;
    for (uint32_t pose = 0u; pose < 3u; ++pose) {
        /* Kept now, if it wasn't. */
        assert(rig_read(window, poses[pose], palette, &sampled) == RIG_JOINTS);
    }
    for (uint32_t round = 0u; round < rounds; ++round) {
        for (uint32_t pose = 0u; pose < 3u; ++pose) {
            for (uint32_t way = 0u; way < 2u; ++way) {
                bool read = true;
                uint32_t copies = 0u;
                const uint64_t start = SDL_GetPerformanceCounter();
                for (uint32_t index = 0u; index < reads; ++index) {
                    if (way == 0u) {
                        read = btbh_gpu_window_animation_pose_kept_palette(window, poses[pose], 0u, palette,
                            RIG_JOINTS, &sampled) == RIG_JOINTS && read;
                        copies += sampled == 0u ? 1u : 0u;
                    } else {
                        read = btbh_gpu_animation_pose_sample_skin(poses[pose], 0u, palette, RIG_JOINTS) != 0u &&
                            read;
                    }
                }
                const uint64_t elapsed = SDL_GetPerformanceCounter() - start;
                assert(read && (way == 1u || copies == reads));
                const double microseconds =
                    (double)elapsed * 1e6 / (double)SDL_GetPerformanceFrequency() / (double)reads;
                best[pose][way] = microseconds < best[pose][way] ? microseconds : best[pose][way];
            }
        }
    }
    printf("kept palette read (layered-rig, the palette of 11 joints; best of %u rounds of %u; a record, not a gate): "
           "one sample %.3f us kept, %.3f us sampled; a blend of 2 %.3f / %.3f us; layered (2, the arms' mask) "
           "%.3f / %.3f us\n",
           rounds, reads, best[0][0], best[0][1], best[1][0], best[1][1], best[2][0], best[2][1]);
}

/* btbh_gpu_window_animation_pose_kept_palette, on a window that holds only its kept palettes (the call reads nothing
   else of it; its scenes are the scene's bones step on them, btbh_gpu_scene_prepare_bones_for_test): a pose of one
   sample, a blend and a layered pose (layered-rig.gltf) give sample_skin's palette to the bit, sampled at the first
   read and copied at the second; a scene that draws the pose after a read copies the read's palette and keeps no
   other; a read after a draw copies the draw's; new samples or a new mask are sampled again; a pose of one sample
   copies a library batch's palette at its clip and time, and a library batch copies a pose of one sample's; the reads
   keep their palettes in use and begin no use of their own; a window without kept palettes samples every read and
   makes none; the refusals return 0 and leave the matrices and *sampled as they were and keep nothing, also for each
   clip and skin animation-samplers.gltf can't sample (where it can, the reads are sample_skin's too); with the budget
   full of the last frame's palettes a read keeps and evicts nothing and the frame's scene still keeps its own (the
   review's R1). Not here: a skin without joints (no fixture has one: glTF requires a skin's joints), the window's real
   frame finish (it needs a GPU command buffer; finish_frame makes its one call). Prints the time of a read
   (time_kept_palette). */
static void test_kept_palette(void) {
    char path[1024];
    (void)snprintf(path, sizeof(path), "%s/%s", BTBH_GPU_FIXTURE_DIR, "layered-rig.gltf");
    BTBHGPUAnimationLibraryReport report;
    memset(&report, 0, sizeof(report));
    BTBHGPUAnimationLibrary *library = btbh_gpu_animation_library_load(path, &report);
    assert(library != NULL && report.animation_count >= 3u);
    assert(btbh_gpu_animation_library_skin_count(library) == 1u);
    assert(btbh_gpu_animation_library_skin_joint_count(library, 0u) == RIG_JOINTS);
    assert(btbh_gpu_animation_library_node_count(library) == RIG_NODES);

    /* The poses: one sample (Dig), a blend (Walk and Dig), a layered pose (Walk, Wave on the arms' mask). */
    BTBHGPUAnimationPose *single = btbh_gpu_animation_pose_create(library);
    BTBHGPUAnimationPose *blend = btbh_gpu_animation_pose_create(library);
    BTBHGPUAnimationPose *layered = btbh_gpu_animation_pose_create(library);
    assert(single != NULL && blend != NULL && layered != NULL);
    const uint32_t single_clip = RIG_DIG;
    float single_time = 0.55f;
    const float single_weight = 2.0f;
    assert(btbh_gpu_animation_pose_set_samples(single, &single_clip, &single_time, &single_weight, 1u) == 1u);
    const uint32_t blend_clips[2] = {RIG_WALK, RIG_DIG};
    float blend_times[2] = {0.3f, 0.55f};
    const float blend_weights[2] = {1.0f, 3.0f};
    assert(btbh_gpu_animation_pose_set_samples(blend, blend_clips, blend_times, blend_weights, 2u) == 1u);
    set_arms_mask(layered, 0.5f);
    const uint32_t layered_clips[2] = {RIG_WALK, RIG_WAVE};
    const float layered_times[2] = {0.3f, 0.2f};
    const float layered_weights[2] = {1.0f, 1.0f};
    const uint32_t layered_ids[2] = {0u, 1u};
    assert(btbh_gpu_animation_pose_set_layered_samples(layered, layered_clips, layered_times, layered_weights,
        layered_ids, 2u) == 1u);
    BTBHGPUAnimationPose *const poses[3] = {single, blend, layered};

    float expected[RIG_PALETTE_FLOATS];
    float actual[RIG_PALETTE_FLOATS];
    float drawn[RIG_PALETTE_FLOATS];
    float before[RIG_PALETTE_FLOATS];
    uint8_t sampled = 2u;
    BTBHGPUWindow *window = calloc(1u, sizeof(*window));
    assert(window != NULL);

    /* A window that keeps no palettes yet: every read samples, and none is made. */
    for (uint32_t index = 0u; index < 3u; ++index) {
        rig_expected(poses[index], expected);
        for (uint32_t read = 0u; read < 2u; ++read) {
            assert(rig_read(window, poses[index], actual, &sampled) == RIG_JOINTS && sampled == 1u);
            assert(memcmp(actual, expected, sizeof(actual)) == 0);
        }
    }
    assert(btbh_gpu_window_animation_pose_kept_palette(window, single, 0u, actual, RIG_JOINTS, NULL) == RIG_JOINTS);
    assert(window->bone_palette_cache == NULL);

    /* A skinned scene makes them (a library batch, Walk at 0.8: sampled and kept). */
    assert(draw_rig(window, library, NULL, RIG_WALK, 0.8f, drawn) == 0u);
    assert(window->bone_palette_cache != NULL && window_kept_palettes(window) == 1u);

    /* The read first: it samples and keeps; the next read and the draw copy, and nothing more is kept. */
    for (uint32_t index = 0u; index < 3u; ++index) {
        const uint32_t kept = window_kept_palettes(window);
        rig_expected(poses[index], expected);
        assert(rig_read(window, poses[index], actual, &sampled) == RIG_JOINTS && sampled == 1u);
        assert(memcmp(actual, expected, sizeof(actual)) == 0);
        assert(window_kept_palettes(window) == kept + 1u);
        assert(rig_read(window, poses[index], actual, &sampled) == RIG_JOINTS && sampled == 0u);
        assert(memcmp(actual, expected, sizeof(actual)) == 0);
        assert(draw_rig(window, NULL, poses[index], 0u, 0.0f, drawn) == 1u);
        assert(memcmp(drawn, expected, sizeof(drawn)) == 0);
        assert(window_kept_palettes(window) == kept + 1u);
    }
    finish_frame(window);

    /* New samples: the read samples them anew (sample_skin's new bits) and keeps them. */
    rig_expected(blend, before);
    blend_times[0] = 0.35f;
    assert(btbh_gpu_animation_pose_set_samples(blend, blend_clips, blend_times, blend_weights, 2u) == 1u);
    rig_expected(blend, expected);
    assert(memcmp(expected, before, sizeof(expected)) != 0);
    assert(rig_read(window, blend, actual, &sampled) == RIG_JOINTS && sampled == 1u);
    assert(memcmp(actual, expected, sizeof(actual)) == 0);
    assert(rig_read(window, blend, actual, &sampled) == RIG_JOINTS && sampled == 0u);
    assert(memcmp(actual, expected, sizeof(actual)) == 0);
    /* The same samples set again keep the key: copied. */
    assert(btbh_gpu_animation_pose_set_samples(blend, blend_clips, blend_times, blend_weights, 2u) == 1u);
    assert(rig_read(window, blend, actual, &sampled) == RIG_JOINTS && sampled == 0u);
    assert(memcmp(actual, expected, sizeof(actual)) == 0);
    /* A new mask the layered pose's samples name: sampled anew. */
    rig_expected(layered, before);
    set_arms_mask(layered, 0.25f);
    rig_expected(layered, expected);
    assert(memcmp(expected, before, sizeof(expected)) != 0);
    assert(rig_read(window, layered, actual, &sampled) == RIG_JOINTS && sampled == 1u);
    assert(memcmp(actual, expected, sizeof(actual)) == 0);
    /* The draw first: it samples and keeps, the read copies. */
    single_time = 0.6f;
    assert(btbh_gpu_animation_pose_set_samples(single, &single_clip, &single_time, &single_weight, 1u) == 1u);
    rig_expected(single, expected);
    const uint32_t kept_before_draw = window_kept_palettes(window);
    assert(draw_rig(window, NULL, single, 0u, 0.0f, drawn) == 0u);
    assert(memcmp(drawn, expected, sizeof(drawn)) == 0);
    assert(window_kept_palettes(window) == kept_before_draw + 1u);
    assert(rig_read(window, single, actual, &sampled) == RIG_JOINTS && sampled == 0u);
    assert(memcmp(actual, expected, sizeof(actual)) == 0);
    /* A pose of one sample shares the library's key at its clip and time: a library batch's palette is copied. */
    assert(draw_rig(window, library, NULL, RIG_WAVE, 0.4f, drawn) == 0u);
    BTBHGPUAnimationPose *wave = btbh_gpu_animation_pose_create(library);
    assert(wave != NULL);
    const uint32_t wave_clip = RIG_WAVE;
    const float wave_time = 0.4f;
    const float wave_weight = 7.0f;
    assert(btbh_gpu_animation_pose_set_samples(wave, &wave_clip, &wave_time, &wave_weight, 1u) == 1u);
    rig_expected(wave, expected);
    assert(rig_read(window, wave, actual, &sampled) == RIG_JOINTS && sampled == 0u);
    assert(memcmp(actual, expected, sizeof(actual)) == 0 && memcmp(drawn, expected, sizeof(drawn)) == 0);
    /* And the other way: a pose of one sample read first; a library batch at its clip and time copies the read's. */
    BTBHGPUAnimationPose *dig = btbh_gpu_animation_pose_create(library);
    assert(dig != NULL);
    const uint32_t dig_clip = RIG_DIG;
    const float dig_time = 0.9f;
    const float dig_weight = 0.5f;
    assert(btbh_gpu_animation_pose_set_samples(dig, &dig_clip, &dig_time, &dig_weight, 1u) == 1u);
    rig_expected(dig, expected);
    assert(rig_read(window, dig, actual, &sampled) == RIG_JOINTS && sampled == 1u);
    assert(memcmp(actual, expected, sizeof(actual)) == 0);
    const uint32_t kept_after_dig = window_kept_palettes(window);
    assert(draw_rig(window, library, NULL, RIG_DIG, 0.9f, drawn) == 1u);
    assert(memcmp(drawn, expected, sizeof(drawn)) == 0 && window_kept_palettes(window) == kept_after_dig);

    /* A read is a use of its palette: one each frame keeps the blend's while the others age out. */
    rig_expected(blend, expected);
    for (uint32_t frame = 0u; frame < 3u * BTBH_GPU_BONE_PALETTE_MAX_AGE; ++frame) {
        finish_frame(window);
        assert(rig_read(window, blend, actual, &sampled) == RIG_JOINTS && sampled == 0u);
        assert(memcmp(actual, expected, sizeof(actual)) == 0);
    }
    assert(window_kept_palettes(window) == 1u);
    /* Reads begin no use (a scene does, every BTBH_GPU_BONE_PALETTE_SCENES_PER_USE without a frame): a palette nobody
       reads stays through more reads than the scenes that would age it out. */
    assert(draw_rig(window, library, NULL, RIG_WALK, 0.8f, drawn) == 0u);
    assert(window_kept_palettes(window) == 2u);
    for (uint32_t read = 0u;
         read < 2u * BTBH_GPU_BONE_PALETTE_SCENES_PER_USE * BTBH_GPU_BONE_PALETTE_MAX_AGE;
         ++read) {
        assert(rig_read(window, blend, actual, &sampled) == RIG_JOINTS && sampled == 0u);
    }
    assert(window_kept_palettes(window) == 2u);

    /* The refusals: 0, the matrices and *sampled as they were, nothing kept; a capacity short of the joints also when
       the window keeps the palette. */
    const uint32_t kept_before_refusals = window_kept_palettes(window);
    BTBHGPUAnimationPose *empty = btbh_gpu_animation_pose_create(library);
    assert(empty != NULL);
    fill_sentinel(actual, RIG_PALETTE_FLOATS);
    sampled = 2u;
    assert(btbh_gpu_window_animation_pose_kept_palette(NULL, blend, 0u, actual, RIG_JOINTS, &sampled) == 0u);
    assert(btbh_gpu_window_animation_pose_kept_palette(window, NULL, 0u, actual, RIG_JOINTS, &sampled) == 0u);
    assert(btbh_gpu_window_animation_pose_kept_palette(window, blend, 0u, NULL, RIG_JOINTS, &sampled) == 0u);
    assert(btbh_gpu_window_animation_pose_kept_palette(window, blend, 0u, actual, RIG_JOINTS - 1u, &sampled) == 0u);
    assert(btbh_gpu_window_animation_pose_kept_palette(window, blend, 0u, actual, 0u, &sampled) == 0u);
    assert(btbh_gpu_window_animation_pose_kept_palette(window, blend, 1u, actual, RIG_JOINTS, &sampled) == 0u);
    assert(btbh_gpu_window_animation_pose_kept_palette(window, blend, UINT32_MAX, actual, RIG_JOINTS, &sampled) ==
        0u);
    assert(btbh_gpu_window_animation_pose_kept_palette(window, empty, 0u, actual, RIG_JOINTS, &sampled) == 0u);
    assert(is_sentinel(actual, RIG_PALETTE_FLOATS) && sampled == 2u);
    assert(window_kept_palettes(window) == kept_before_refusals);
    /* A bigger capacity writes the joints' matrices only. */
    float roomy[RIG_PALETTE_FLOATS + 16u];
    fill_sentinel(roomy, RIG_PALETTE_FLOATS + 16u);
    assert(btbh_gpu_window_animation_pose_kept_palette(window, blend, 0u, roomy, RIG_JOINTS + 1u, &sampled) ==
        RIG_JOINTS && sampled == 0u);
    assert(memcmp(roomy, expected, sizeof(expected)) == 0 && is_sentinel(&roomy[RIG_PALETTE_FLOATS], 16u));

    /* animation-samplers.gltf: every clip at one time on every skin with joints, through a pose of one sample and
       of two. Where sample_skin refuses, so does the read (nothing written or kept); elsewhere its palette, sampled
       and then copied. */
    (void)snprintf(path, sizeof(path), "%s/%s", BTBH_GPU_FIXTURE_DIR, "animation-samplers.gltf");
    memset(&report, 0, sizeof(report));
    BTBHGPUAnimationLibrary *samplers = btbh_gpu_animation_library_load(path, &report);
    assert(samplers != NULL && report.animation_count >= 2u);
    BTBHGPUAnimationPose *probe = btbh_gpu_animation_pose_create(samplers);
    assert(probe != NULL);
    uint32_t refused = 0u;
    uint32_t matched = 0u;
    for (uint32_t skin = 0u; skin < btbh_gpu_animation_library_skin_count(samplers); ++skin) {
        const uint32_t joint_count = btbh_gpu_animation_library_skin_joint_count(samplers, skin);
        if (joint_count == 0u) {
            continue;
        }
        float *want = malloc((size_t)joint_count * 16u * sizeof(float));
        float *got = malloc((size_t)joint_count * 16u * sizeof(float));
        assert(want != NULL && got != NULL);
        for (uint32_t clip = 0u; clip < report.animation_count; ++clip) {
            for (uint32_t count = 1u; count <= 2u; ++count) {
                const uint32_t clips[2] = {clip, 0u};
                const float times[2] = {0.5f, 0.25f};
                const float weights[2] = {1.0f, 0.5f};
                assert(btbh_gpu_animation_pose_set_samples(probe, clips, times, weights, count) == 1u);
                fill_sentinel(want, (size_t)joint_count * 16u);
                const bool samples = btbh_gpu_animation_pose_sample_skin(probe, skin, want, joint_count) != 0u;
                const uint32_t kept = window_kept_palettes(window);
                for (uint32_t read = 0u; read < 2u; ++read) {
                    fill_sentinel(got, (size_t)joint_count * 16u);
                    sampled = 2u;
                    const uint32_t result =
                        btbh_gpu_window_animation_pose_kept_palette(window, probe, skin, got, joint_count, &sampled);
                    if (samples) {
                        assert(result == joint_count && sampled == (read == 0u ? 1u : 0u));
                        assert(memcmp(got, want, (size_t)joint_count * 16u * sizeof(float)) == 0);
                        assert(window_kept_palettes(window) == kept + 1u);
                    } else {
                        assert(result == 0u && sampled == 2u && is_sentinel(got, (size_t)joint_count * 16u));
                        assert(window_kept_palettes(window) == kept);
                    }
                }
                refused += samples ? 0u : 1u;
                matched += samples ? 1u : 0u;
            }
        }
        free(got);
        free(want);
    }
    assert(refused > 0u && matched > 0u);
    printf("kept palette read: animation-samplers.gltf %u reads refused as sample_skin refuses, %u sample_skin's\n",
           refused, matched);

    /* The budget full of the last frame's palettes (a window of its own): a read that misses keeps nothing and evicts
       nothing, where a scene's store would evict them, and leaves the use open, so the frame's scene still keeps its
       own palette (it evicts the last frame's). */
    BTBHGPUWindow *full = calloc(1u, sizeof(*full));
    float *filler = malloc(4096u * 16u * sizeof(float));
    assert(full != NULL && filler != NULL);
    fill_palette(filler, 4096u, 9.0f);
    assert(draw_rig(full, library, NULL, RIG_WALK, 0.8f, drawn) == 0u);
    size_t held = 0u;
    btbh_gpu_bone_palette_cache_read(full->bone_palette_cache, NULL, NULL, &held, NULL);
    for (uint64_t serial = UINT64_MAX - 64u; held < BTBH_GPU_BONE_PALETTE_BUDGET; ++serial) {
        const size_t left = BTBH_GPU_BONE_PALETTE_BUDGET - held;
        const BTBHGPUBonePaletteKey key = test_key(serial, 0u, left < 4096u ? (uint32_t)left : 4096u);
        const uint32_t count = window_kept_palettes(full);
        btbh_gpu_bone_palette_cache_store(full->bone_palette_cache, &key, filler);
        assert(window_kept_palettes(full) == count + 1u);
        btbh_gpu_bone_palette_cache_read(full->bone_palette_cache, NULL, NULL, &held, NULL);
    }
    const uint32_t full_count = window_kept_palettes(full);
    finish_frame(full);
    rig_expected(blend, expected);
    assert(rig_read(full, blend, actual, &sampled) == RIG_JOINTS && sampled == 1u);
    assert(memcmp(actual, expected, sizeof(actual)) == 0);
    btbh_gpu_bone_palette_cache_read(full->bone_palette_cache, NULL, NULL, &held, NULL);
    assert(window_kept_palettes(full) == full_count && held == BTBH_GPU_BONE_PALETTE_BUDGET);
    assert(draw_rig(full, NULL, blend, 0u, 0.0f, drawn) == 0u);
    assert(memcmp(drawn, expected, sizeof(drawn)) == 0 && window_kept_palettes(full) == 1u);
    assert(rig_read(full, blend, actual, &sampled) == RIG_JOINTS && sampled == 0u);
    assert(memcmp(actual, expected, sizeof(actual)) == 0);
    btbh_gpu_bone_palette_cache_destroy(full->bone_palette_cache);
    free(full);
    free(filler);

    time_kept_palette(window, poses);

    btbh_gpu_bone_palette_cache_destroy(window->bone_palette_cache);
    free(window);
    btbh_gpu_animation_pose_destroy(probe);
    btbh_gpu_animation_library_destroy(samplers);
    btbh_gpu_animation_pose_destroy(empty);
    btbh_gpu_animation_pose_destroy(dig);
    btbh_gpu_animation_pose_destroy(wave);
    btbh_gpu_animation_pose_destroy(layered);
    btbh_gpu_animation_pose_destroy(blend);
    btbh_gpu_animation_pose_destroy(single);
    btbh_gpu_animation_library_destroy(library);
}

int main(int argc, char **argv) {
    static const char *const fixtures[] = {
        "blended-animation.gltf",
        "root-after-children-skin.gltf",
        "skinned-quad.gltf",
        "animation-samplers.gltf",
    };
    char path[1024];
    for (size_t index = 0u; index < sizeof(fixtures) / sizeof(fixtures[0]); ++index) {
        (void)snprintf(path, sizeof(path), "%s/%s", BTBH_GPU_FIXTURE_DIR, fixtures[index]);
        compare_file(path, true);
    }
    for (int index = 1; index < argc; ++index) {
        compare_file(argv[index], false);
    }
    test_palette_cache();
    test_store_if_room();
    (void)snprintf(path, sizeof(path), "%s/%s", BTBH_GPU_FIXTURE_DIR, "animation-samplers.gltf");
    test_pose_keys(path);
    test_prepare_bones(path);
    test_kept_palette();
    printf("btbh_gpu_animation_sampler: ok\n");
    return 0;
}
