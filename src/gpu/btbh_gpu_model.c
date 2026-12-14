#if defined(_WIN32) && !defined(_CRT_SECURE_NO_WARNINGS)
#define _CRT_SECURE_NO_WARNINGS
#endif

#include "btbh_gpu_internal.h"

#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#if defined(BTBH_GPU_HAS_ASSIMP)
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wignored-attributes"
#endif
#include <assimp/cimport.h>
#include <assimp/GltfMaterial.h>
#include <assimp/material.h>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#if defined(__clang__)
#pragma clang diagnostic pop
#endif
#endif
#define CGLTF_IMPLEMENTATION
#include "cgltf.h"
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

typedef struct BTBHGPUModelVertex {
    float position[3];
    float normal[3];
    float texture_coordinate[2];
    float tangent[4];
    float color[4];
    float joints[4];
    float weights[4];
} BTBHGPUModelVertex;

typedef struct BTBHGPUFloatAttribute {
    float *values;
    uint32_t component_count;
} BTBHGPUFloatAttribute;

bool btbh_gpu_model_assign_bone_weight(
    float joints[4],
    float weights[4],
    uint32_t bone_index,
    float influence
) {
    if (
        joints == NULL ||
        weights == NULL ||
        bone_index > UINT8_MAX ||
        !isfinite(influence) ||
        influence <= 0.0f
    ) {
        return false;
    }
    const float scaled = influence * 255.0f + 0.5f;
    const uint32_t quantized = scaled >= 255.0f
        ? 255u
        : (uint32_t) scaled;
    if (quantized == 0u) {
        return false;
    }

    int empty_slot = -1;
    uint32_t minimum_slot = 0u;
    float minimum_weight = weights[0];
    for (uint32_t slot = 1u; slot < 4u; slot += 1u) {
        if (weights[slot] == 0.0f && empty_slot < 0) {
            empty_slot = (int) slot;
        }
        if (weights[slot] < minimum_weight) {
            minimum_weight = weights[slot];
            minimum_slot = slot;
        }
    }
    const uint32_t destination = empty_slot >= 0
        ? (uint32_t) empty_slot
        : minimum_slot;
    if (empty_slot < 0 && (float) quantized <= minimum_weight) {
        return false;
    }
    joints[destination] = (float) bone_index;
    weights[destination] = (float) quantized;
    return true;
}

void btbh_gpu_model_pack_gltf_bone_weights(
    float joints[4],
    float weights[4]
) {
    if (joints == NULL || weights == NULL) {
        return;
    }
    float sorted_joints[4];
    float sorted_weights[4];
    memcpy(sorted_joints, joints, sizeof(sorted_joints));
    memcpy(sorted_weights, weights, sizeof(sorted_weights));
    for (uint32_t index = 1u; index < 4u; index += 1u) {
        const float joint = sorted_joints[index];
        const float weight = sorted_weights[index];
        uint32_t destination = index;
        while (
            destination > 0u &&
            sorted_joints[destination - 1u] > joint
        ) {
            sorted_joints[destination] =
                sorted_joints[destination - 1u];
            sorted_weights[destination] =
                sorted_weights[destination - 1u];
            destination -= 1u;
        }
        sorted_joints[destination] = joint;
        sorted_weights[destination] = weight;
    }

    memset(joints, 0, sizeof(float) * 4u);
    memset(weights, 0, sizeof(float) * 4u);
    for (uint32_t slot = 0u; slot < 4u; slot += 1u) {
        const float joint = sorted_joints[slot];
        if (
            !isfinite(joint) ||
            joint < 0.0f ||
            joint > (float) UINT8_MAX ||
            floorf(joint) != joint
        ) {
            continue;
        }
        (void) btbh_gpu_model_assign_bone_weight(
            joints,
            weights,
            (uint32_t) joint,
            sorted_weights[slot]
        );
    }
    btbh_gpu_model_normalize_bone_weights(joints, weights);
}

void btbh_gpu_model_normalize_bone_weights(
    float joints[4],
    float weights[4]
) {
    if (joints == NULL || weights == NULL) {
        return;
    }
    const uint32_t sum =
        (uint32_t) weights[0] +
        (uint32_t) weights[1] +
        (uint32_t) weights[2] +
        (uint32_t) weights[3];
    if (sum == 0u) {
        memset(joints, 0, sizeof(float) * 4u);
        memset(weights, 0, sizeof(float) * 4u);
        weights[0] = 1.0f;
        return;
    }
    // Whole 255ths that add up to exactly 255: each slot gets its share rounded down, and the 255ths
    // left over go one each to the slots with the largest remainders (the lower slot on a tie).
    // Rounding each slot on its own let multi-bone vertices add up to 254..257, and a sum off 1 moves
    // the vertex in proportion to its distance from the world origin.
    uint32_t quantized[4];
    uint32_t remainders[4];
    uint32_t total = 0u;
    for (uint32_t slot = 0u; slot < 4u; slot += 1u) {
        const uint32_t scaled = (uint32_t) weights[slot] * 255u;
        quantized[slot] = scaled / sum;
        remainders[slot] = scaled % sum;
        total += quantized[slot];
    }
    // Each slot loses less than one 255th, so fewer than four are left; the remainders add up to
    // exactly that many times `sum`, which gives every one of them a slot with a remainder.
    for (uint32_t left = 255u - total; left > 0u; left -= 1u) {
        uint32_t largest = 0u;
        for (uint32_t slot = 1u; slot < 4u; slot += 1u) {
            if (remainders[slot] > remainders[largest]) {
                largest = slot;
            }
        }
        quantized[largest] += 1u;
        remainders[largest] = 0u;
    }
    for (uint32_t slot = 0u; slot < 4u; slot += 1u) {
        weights[slot] = (float) quantized[slot] / 255.0f;
    }
}

/* Since 0.16.0 a library decodes, at load, what sampling a skin reads (btbh_gpu_animation_library_decode): each
   channel's key times and values as flat floats, read once through cgltf_accessor_read_float (normalised integers
   convert as they always did), each skin's joints and inverse bind matrices, and the nodes' rest transforms. Sampling
   reads those floats with the comparisons and the arithmetic it ran on cgltf's reader, in the same order, so a pose's
   palette is the same to the bit. */

/* One translation, rotation or scale channel with a target node, as its sampler decoded. */
typedef struct BTBHGPUAnimationTrack {
    /* The output's elements, component_count floats each (a cubic spline's: in-tangent, value, out-tangent a key),
       zero past the `written` floats its reader filled. */
    const float *values;
    size_t node;
    /* Its key times: the clip's time slot (BTBHGPUAnimationClip.time_sets). */
    uint32_t time_slot;
    /* 3, or 4 for a rotation. */
    uint8_t component_count;
    /* The floats a read of one element wrote: component_count, or fewer for an output narrower than its path (the
       rest of the target keeps what it held). */
    uint8_t written;
    /* BTBH_GPU_ANIMATION_LINEAR, _STEP or _CUBIC_SPLINE. */
    uint8_t interpolation;
    /* BTBH_GPU_ANIMATION_PATH_*. */
    uint8_t path;
} BTBHGPUAnimationTrack;

/* One set of key times, shared by every channel whose times are the same floats. */
typedef struct BTBHGPUAnimationKeyTimes {
    float *times;
    size_t count;
    uint64_t hash;
} BTBHGPUAnimationKeyTimes;

/* One output accessor decoded at a component count, shared by the channels that read it so. */
typedef struct BTBHGPUAnimationValues {
    const cgltf_accessor *accessor;
    float *values;
    uint32_t component_count;
    bool readable;
} BTBHGPUAnimationValues;

typedef struct BTBHGPUAnimationClip {
    /* Its sampled channels, in the file's order (a later channel on the same target wins, as it did). */
    BTBHGPUAnimationTrack *tracks;
    uint32_t track_count;
    /* The key times its tracks read: library key_times indices, one a slot. */
    uint32_t *time_sets;
    uint32_t time_slot_count;
    /* False when sampling it fails whatever the time (an unreadable accessor, a channel without keys), as reading it
       through cgltf did: every such failure is the accessor's, never a key's. */
    bool valid;
} BTBHGPUAnimationClip;

typedef struct BTBHGPUAnimationSkin {
    size_t *joint_nodes;
    /* 16 floats a joint, NULL when the skin has none (each joint's is the identity). */
    float *inverse_binds;
    /* False when a joint isn't a node, or its inverse bind matrices can't be read or are fewer than its joints:
       sampling it fails. */
    bool valid;
} BTBHGPUAnimationSkin;

struct BTBHGPUAnimationLibrary {
    cgltf_data *data;
    /* Unique among libraries and blended poses for the process's life (btbh_gpu_animation_next_serial): the key a
       palette is kept under across presents, which a later library at the same address can't take over. */
    uint64_t serial;
    BTBHGPUAnimationClip *clips;
    BTBHGPUAnimationKeyTimes *key_times;
    uint32_t key_time_count;
    BTBHGPUAnimationValues *values;
    uint32_t value_count;
    BTBHGPUAnimationSkin *skins;
    /* The nodes' rest transforms (each node's, or the identity's parts): 3, 4 and 3 floats a node. */
    float *rest_translations;
    float *rest_rotations;
    float *rest_scales;
    /* The most time slots of any clip: the segments a sample resolves. */
    uint32_t max_time_slots;
    /* What the decoded arrays hold, in bytes (btbh_gpu_animation_library_decoded_bytes). */
    size_t decoded_bytes;
};

struct BTBHGPUAnimationPose {
    const BTBHGPUAnimationLibrary *library;
    uint32_t *animation_indices;
    float *animation_times;
    float *animation_weights;
    /* Since 0.30.0 (RFC 0027): each sample's mask id, NULL when every sample is on mask 0 (set_samples, or
       set_layered_samples with NULL ids or every id 0), which blends as before 0.30.0. */
    uint32_t *mask_ids;
    uint32_t sample_count;
    /* A blend's (more than one sample) key for the palettes kept across presents: a new serial whenever its samples
       (their mask ids included) change, or a mask they name changes its bits. A pose of one sample is kept under its
       library's, clip's and time's key instead. */
    uint64_t serial;
    /* Since 0.30.0: the masks by id (btbh_gpu_animation_pose_set_mask), the library's node count of weights each,
       NULL when unset; masks[0] is never set (mask 0 is every node at 1). */
    float *masks[BTBH_GPU_ANIMATION_POSE_MASK_CAPACITY];
    /* Since 0.46.0: the host's local transforms (btbh_gpu_animation_pose_set_node_overrides): override_count nodes
       by library node index, in the call's order; each node's 10 floats in override_values (translation, rotation
       x, y, z, w normalised, scale); the parts override_parts names (BTBH_GPU_ANIMATION_OVERRIDE_* bits) taken over
       the blend's, the rest the blend's. NULL and 0 without overrides. */
    uint32_t *override_nodes;
    float *override_values;
    uint32_t override_count;
    uint8_t override_parts;
};

static void btbh_gpu_model_error(
    BTBHGPUModelReport *report,
    const char *message
) {
    report->result = BTBH_GPU_DEVICE_FAILURE;
    (void) snprintf(
        report->message,
        sizeof(report->message),
        "%s",
        message != NULL ? message : ""
    );
}

static cgltf_result btbh_gpu_model_file_read_inline(
    const cgltf_memory_options *memory_options,
    const cgltf_file_options *file_options,
    const char *path,
    cgltf_size *size,
    void **data
);

/* The file options' user data of an image's read (btbh_gpu_model_decode_texture); cgltf's own reads (the model file,
   its buffers) pass the options' NULL. (The load log tells them apart.) */
static char btbh_gpu_model_image_read_marker;

/* (Since 0.27.0 timed inside a timed load call, BTBH_GPU_LOG_LOADS: a model file's read or, with the marker, an image
   file's.) */
static cgltf_result btbh_gpu_model_file_read(
    const cgltf_memory_options *memory_options,
    const cgltf_file_options *file_options,
    const char *path,
    cgltf_size *size,
    void **data
) {
    const uint64_t since = btbh_gpu_load_clock();
    const cgltf_result result = btbh_gpu_model_file_read_inline(memory_options, file_options, path, size, data);
    btbh_gpu_load_step(
        file_options != NULL && file_options->user_data == &btbh_gpu_model_image_read_marker
            ? BTBH_GPU_LOAD_STEP_READ_IMAGE
            : BTBH_GPU_LOAD_STEP_READ_MODEL,
        since,
        result == cgltf_result_success ? (uint64_t)*size : 0u,
        0u
    );
    return result;
}

static cgltf_result btbh_gpu_model_file_read_inline(
    const cgltf_memory_options *memory_options,
    const cgltf_file_options *file_options,
    const char *path,
    cgltf_size *size,
    void **data
) {
    (void) file_options;
    SDL_IOStream *stream = SDL_IOFromFile(path, "rb");
    if (stream == NULL) {
        return cgltf_result_file_not_found;
    }
    const Sint64 length = SDL_GetIOSize(stream);
    if (
        length <= 0 ||
        (uint64_t) length > (uint64_t) SIZE_MAX
    ) {
        SDL_CloseIO(stream);
        return cgltf_result_io_error;
    }
    void *bytes = memory_options->alloc_func != NULL
        ? memory_options->alloc_func(
            memory_options->user_data,
            (cgltf_size) length
        )
        : malloc((size_t) length);
    if (bytes == NULL) {
        SDL_CloseIO(stream);
        return cgltf_result_out_of_memory;
    }
    const size_t read_count = SDL_ReadIO(
        stream,
        bytes,
        (size_t) length
    );
    SDL_CloseIO(stream);
    if (read_count != (size_t) length) {
        if (memory_options->free_func != NULL) {
            memory_options->free_func(
                memory_options->user_data,
                bytes
            );
        } else {
            free(bytes);
        }
        return cgltf_result_io_error;
    }
    *size = (cgltf_size) length;
    *data = bytes;
    return cgltf_result_success;
}

static void btbh_gpu_model_file_release(
    const cgltf_memory_options *memory_options,
    const cgltf_file_options *file_options,
    void *data
) {
    (void) file_options;
    if (memory_options->free_func != NULL) {
        memory_options->free_func(memory_options->user_data, data);
    } else {
        free(data);
    }
}

static uint8_t btbh_gpu_model_color_channel(float value) {
    const float clamped = fmaxf(0.0f, fminf(1.0f, value));
    return (uint8_t)lroundf(clamped * 255.0f);
}

static void btbh_gpu_model_material_default(
    BTBHGPUModelMaterialInfo *material
) {
    (void)memset(material, 0, sizeof(*material));
    material->albedo_red = 255u;
    material->albedo_green = 255u;
    material->albedo_blue = 255u;
    material->albedo_alpha = 255u;
    material->emission_red = 255u;
    material->emission_green = 255u;
    material->emission_blue = 255u;
    material->emission_alpha = 255u;
    material->normal_scale = 1.0f;
    material->occlusion = 1.0f;
    material->roughness = 1.0f;
    material->metalness = 0.0f;
    material->alpha_cutoff = 0.01f;
}

static char *btbh_gpu_model_resolve_texture_path(
    const char *model_path,
    const char *uri
) {
    if (
        model_path == NULL ||
        uri == NULL ||
        uri[0] == '\0' ||
        strncmp(uri, "data:", 5u) == 0
    ) {
        return NULL;
    }
    const char *forward_slash = strrchr(model_path, '/');
    const char *backward_slash = strrchr(model_path, '\\');
    const char *slash = forward_slash;
    if (
        slash == NULL ||
        (backward_slash != NULL && backward_slash > slash)
    ) {
        slash = backward_slash;
    }
    const size_t prefix_length = slash != NULL
        ? (size_t)(slash - model_path) + 1u
        : 0u;
    const size_t uri_length = strlen(uri);
    if (
        uri_length == SIZE_MAX ||
        prefix_length > SIZE_MAX - uri_length - 1u
    ) {
        return NULL;
    }
    char *resolved = malloc(prefix_length + uri_length + 1u);
    if (resolved == NULL) {
        return NULL;
    }
    if (prefix_length > 0u) {
        (void)memcpy(resolved, model_path, prefix_length);
    }
    (void)memcpy(
        resolved + prefix_length,
        uri,
        uri_length + 1u
    );
    (void)cgltf_decode_uri(resolved + prefix_length);
    return resolved;
}

/* In place and lexical (the file system is not asked): '\' becomes '/', empty and "." segments
   go, and "name/.." pairs cancel. The root ("/", "//", "X:/") stays and nothing climbs above it.
   Two spellings of one file can still differ (letter case, links): they then load twice, as
   without sharing. */
static void btbh_gpu_model_normalize_texture_path(char *path) {
    for (char *cursor = path; *cursor != '\0'; cursor += 1) {
        if (*cursor == '\\') {
            *cursor = '/';
        }
    }
    size_t root = 0u;
    if (path[0] == '/') {
        root = path[1] == '/' ? 2u : 1u;
    } else if (
        ((path[0] >= 'A' && path[0] <= 'Z') ||
            (path[0] >= 'a' && path[0] <= 'z')) &&
        path[1] == ':' &&
        path[2] == '/'
    ) {
        root = 3u;
    }
    size_t read = root;
    size_t write = root;
    while (path[read] != '\0') {
        size_t end = read;
        while (path[end] != '\0' && path[end] != '/') {
            end += 1u;
        }
        const size_t length = end - read;
        const bool current = length == 1u && path[read] == '.';
        const bool parent =
            length == 2u && path[read] == '.' && path[read + 1u] == '.';
        bool append = length > 0u && !current;
        if (parent && write > root) {
            size_t start = write;
            while (start > root && path[start - 1u] != '/') {
                start -= 1u;
            }
            const bool previous_is_parent =
                write - start == 2u &&
                path[start] == '.' &&
                path[start + 1u] == '.';
            if (!previous_is_parent) {
                write = start > root ? start - 1u : root;
                append = false;
            }
        } else if (parent && root > 0u) {
            append = false;
        }
        if (append) {
            if (write > root) {
                path[write] = '/';
                write += 1u;
            }
            (void)memmove(path + write, path + read, length);
            write += length;
        }
        read = path[end] == '/' ? end + 1u : end;
    }
    path[write] = '\0';
}

/* The share key of a resolved external texture path: a normalised copy; NULL when the copy cannot
   be allocated (the texture is then loaded unshared). */
static char *btbh_gpu_model_texture_share_key(const char *texture_path) {
    const size_t length = strlen(texture_path);
    char *key = malloc(length + 1u);
    if (key == NULL) {
        return NULL;
    }
    (void)memcpy(key, texture_path, length + 1u);
    btbh_gpu_model_normalize_texture_path(key);
    return key;
}

static bool btbh_gpu_model_texture_share_path_equal(
    const char *left,
    const char *right
) {
    if (left == NULL || right == NULL) {
        return left == right;
    }
    return strcmp(left, right) == 0;
}

static BTBHGPUModelTextureShare *btbh_gpu_model_texture_share_find(
    const BTBHGPUWindow *window,
    const char *path,
    const char *second_path,
    SDL_GPUTextureFormat format,
    bool composed_orm
) {
    for (
        BTBHGPUModelTextureShare *share = window->model_texture_share_head;
        share != NULL;
        share = share->next
    ) {
        if (
            share->format == format &&
            share->composed_orm == composed_orm &&
            btbh_gpu_model_texture_share_path_equal(share->path, path) &&
            btbh_gpu_model_texture_share_path_equal(
                share->second_path,
                second_path
            )
        ) {
            return share;
        }
    }
    return NULL;
}

/* Hands `texture` (just loaded for one material slot) to a new share. Takes the paths either way;
   when the share cannot be allocated the texture stays the model's own, as without sharing. */
static void btbh_gpu_model_texture_share_add(
    BTBHGPUWindow *window,
    BTBHGPUTexture *texture,
    char *path,
    char *second_path,
    SDL_GPUTextureFormat format,
    bool composed_orm
) {
    BTBHGPUModelTextureShare *share = calloc(1, sizeof(*share));
    if (share == NULL) {
        free(path);
        free(second_path);
        return;
    }
    share->owner = window;
    share->texture = texture;
    share->path = path;
    share->second_path = second_path;
    share->format = format;
    share->composed_orm = composed_orm;
    share->reference_count = 1u;
    share->next = window->model_texture_share_head;
    if (window->model_texture_share_head != NULL) {
        window->model_texture_share_head->previous = share;
    }
    window->model_texture_share_head = share;
    texture->share = share;
}

static void btbh_gpu_model_texture_share_free(
    BTBHGPUModelTextureShare *share
) {
    BTBHGPUWindow *owner = share->owner;
    if (owner != NULL) {
        if (share->previous != NULL) {
            share->previous->next = share->next;
        } else if (owner->model_texture_share_head == share) {
            owner->model_texture_share_head = share->next;
        }
        if (share->next != NULL) {
            share->next->previous = share->previous;
        }
    }
    if (share->texture != NULL) {
        share->texture->share = NULL;
        btbh_gpu_texture_destroy(share->texture);
    }
    free(share->path);
    free(share->second_path);
    free(share);
}

/* What a model's destroy does with each of its material textures: a shared one loses this slot's
   count (and is freed with the last), any other is destroyed as before. */
static void btbh_gpu_model_texture_release(BTBHGPUTexture *texture) {
    BTBHGPUModelTextureShare *share = texture->share;
    if (share == NULL) {
        btbh_gpu_texture_destroy(texture);
        return;
    }
    if (share->reference_count > 1u) {
        share->reference_count -= 1u;
        return;
    }
    btbh_gpu_model_texture_share_free(share);
}

/* The share key of one ORM source: true with *key NULL for no image, true with a key for an
   external image; false for anything else (an embedded or data-URI image, a texture without an
   image, no memory), which loads the ORM texture unshared. */
static bool btbh_gpu_model_orm_share_key(
    const cgltf_texture_view *view,
    const char *model_path,
    char **key
) {
    *key = NULL;
    if (view == NULL || view->texture == NULL) {
        return true;
    }
    const cgltf_image *image = view->texture->image;
    if (image == NULL || image->buffer_view != NULL) {
        return false;
    }
    char *texture_path = btbh_gpu_model_resolve_texture_path(
        model_path,
        image->uri
    );
    if (texture_path == NULL) {
        return false;
    }
    btbh_gpu_model_normalize_texture_path(texture_path);
    *key = texture_path;
    return true;
}

bool btbh_gpu_model_compose_orm_rgba8(
    const uint8_t *occlusion_pixels,
    uint32_t occlusion_width,
    uint32_t occlusion_height,
    const uint8_t *metallic_roughness_pixels,
    uint32_t metallic_roughness_width,
    uint32_t metallic_roughness_height,
    uint8_t **composed_pixels,
    uint32_t *composed_width,
    uint32_t *composed_height
) {
    if (
        composed_pixels == NULL ||
        composed_width == NULL ||
        composed_height == NULL
    ) {
        return false;
    }
    *composed_pixels = NULL;
    *composed_width = 0u;
    *composed_height = 0u;
    const bool has_occlusion =
        occlusion_pixels != NULL &&
        occlusion_width > 0u &&
        occlusion_height > 0u;
    const bool has_metallic_roughness =
        metallic_roughness_pixels != NULL &&
        metallic_roughness_width > 0u &&
        metallic_roughness_height > 0u;
    if (
        has_occlusion != (
            occlusion_pixels != NULL ||
            occlusion_width > 0u ||
            occlusion_height > 0u
        ) ||
        has_metallic_roughness != (
            metallic_roughness_pixels != NULL ||
            metallic_roughness_width > 0u ||
            metallic_roughness_height > 0u
        ) ||
        (!has_occlusion && !has_metallic_roughness)
    ) {
        return false;
    }
    const uint32_t width =
        occlusion_width > metallic_roughness_width
            ? occlusion_width
            : metallic_roughness_width;
    const uint32_t height =
        occlusion_height > metallic_roughness_height
            ? occlusion_height
            : metallic_roughness_height;
    const uint64_t byte_count =
        (uint64_t)width * (uint64_t)height * UINT64_C(4);
    if (byte_count > SIZE_MAX) {
        return false;
    }
    uint8_t *output = malloc((size_t)byte_count);
    if (output == NULL) {
        return false;
    }
    for (uint32_t y = 0u; y < height; y += 1u) {
        const uint32_t occlusion_y = has_occlusion
            ? (uint32_t)(
                (uint64_t)y * occlusion_height / height
            )
            : 0u;
        const uint32_t metallic_roughness_y =
            has_metallic_roughness
                ? (uint32_t)(
                    (uint64_t)y * metallic_roughness_height /
                    height
                )
                : 0u;
        for (uint32_t x = 0u; x < width; x += 1u) {
            const uint32_t occlusion_x = has_occlusion
                ? (uint32_t)(
                    (uint64_t)x * occlusion_width / width
                )
                : 0u;
            const uint32_t metallic_roughness_x =
                has_metallic_roughness
                    ? (uint32_t)(
                        (uint64_t)x * metallic_roughness_width /
                        width
                    )
                    : 0u;
            const size_t destination =
                ((size_t)y * width + x) * 4u;
            const size_t occlusion_source =
                ((size_t)occlusion_y * occlusion_width +
                    occlusion_x) * 4u;
            const size_t metallic_roughness_source =
                ((size_t)metallic_roughness_y *
                    metallic_roughness_width +
                    metallic_roughness_x) * 4u;
            output[destination] = has_occlusion
                ? occlusion_pixels[occlusion_source]
                : 255u;
            output[destination + 1u] = has_metallic_roughness
                ? metallic_roughness_pixels[
                    metallic_roughness_source + 1u
                ]
                : 255u;
            output[destination + 2u] = has_metallic_roughness
                ? metallic_roughness_pixels[
                    metallic_roughness_source + 2u
                ]
                : 255u;
            output[destination + 3u] = 255u;
        }
    }
    *composed_pixels = output;
    *composed_width = width;
    *composed_height = height;
    return true;
}

/* (Since 0.37.0 shared by load_ex's material loop and the prepare) A texture view's image source as the loop finds it
   before it reads or decodes anything: none (no texture), a refusal (the loop's message), an external image (its path
   resolved against the model's: owned) or an embedded one (its bytes in cgltf's buffers). `orm`: an ORM source's
   (btbh_gpu_model_decode_texture's messages), else a single texture's (btbh_gpu_model_load_texture's). */
typedef enum BTBHGPUModelSourceKind {
    BTBH_GPU_MODEL_SOURCE_NONE = 0,
    BTBH_GPU_MODEL_SOURCE_REFUSED,
    BTBH_GPU_MODEL_SOURCE_EXTERNAL,
    BTBH_GPU_MODEL_SOURCE_EMBEDDED
} BTBHGPUModelSourceKind;

typedef struct BTBHGPUModelSource {
    BTBHGPUModelSourceKind kind;
    const char *message;         /* a refusal's (a string literal) */
    char *path;                  /* an external image's, resolved (owned) */
    const uint8_t *bytes;        /* an embedded image's */
    size_t size;
} BTBHGPUModelSource;

static void btbh_gpu_model_texture_source(
    const cgltf_texture_view *view,
    const char *model_path,
    bool orm,
    BTBHGPUModelSource *source
) {
    memset(source, 0, sizeof(*source));
    if (view == NULL || view->texture == NULL) {
        return;
    }
    const cgltf_image *image = view->texture->image;
    source->kind = BTBH_GPU_MODEL_SOURCE_REFUSED;
    if (image == NULL) {
        source->message = "glTF texture does not reference an image";
        return;
    }
    if (image->buffer_view != NULL) {
        const cgltf_buffer_view *buffer_view = image->buffer_view;
        const bool in_range =
            buffer_view->buffer != NULL &&
            buffer_view->buffer->data != NULL &&
            buffer_view->offset <= buffer_view->buffer->size &&
            buffer_view->size <= buffer_view->buffer->size - buffer_view->offset;
        const bool sized =
            buffer_view->size > 0u &&
            buffer_view->size <= (cgltf_size)INT_MAX;
        if (!in_range || (orm && !sized)) {
            source->message = "glTF embedded texture buffer view is invalid";
            return;
        }
        if (!sized) {
            source->message = "glTF embedded texture buffer view size is invalid";
            return;
        }
        source->kind = BTBH_GPU_MODEL_SOURCE_EMBEDDED;
        source->bytes = (const uint8_t *)buffer_view->buffer->data + buffer_view->offset;
        source->size = (size_t)buffer_view->size;
        return;
    }
    source->path = btbh_gpu_model_resolve_texture_path(model_path, image->uri);
    if (source->path == NULL) {
        source->message =
            image->uri != NULL && strncmp(image->uri, "data:", 5u) == 0
                ? "GPU glTF import does not support data-URI textures"
                : "Could not resolve external glTF texture path";
        return;
    }
    source->kind = BTBH_GPU_MODEL_SOURCE_EXTERNAL;
}

/* (Since 0.27.0) An ORM source's decode job: its pixels (the set's, read only, given back after the composition), or
   the messages the inline read and decode below give for the same failure. */
static bool btbh_gpu_model_decode_texture_job(
    const BTBHGPUDecodeResult *result,
    bool external,
    uint8_t **pixels,
    uint32_t *width,
    uint32_t *height,
    BTBHGPUModelReport *model_report
) {
    if (external && (!result->read_ok || result->encoded_size == 0u || result->encoded_size > (size_t)INT_MAX)) {
        if (result->read_error_set) {
            /* (The worker's read error on the calling thread too, as 0.26.1's inline read left it.) */
            SDL_SetError("%s", result->read_error);
        }
        btbh_gpu_model_error(model_report, "Could not read external glTF texture");
        return false;
    }
    if (result->pixels == NULL) {
        btbh_gpu_model_error(model_report, "Could not decode glTF texture for ORM composition");
        return false;
    }
    *pixels = (uint8_t *)(uintptr_t)result->pixels;
    *width = result->width;
    *height = result->height;
    return true;
}

/* An ORM source's RGBA8 pixels (*pixels NULL when the view has no texture). Since 0.27.0 from the load's decode job
   when it has one (*job set, failed or not: the caller gives it back, and doesn't free its pixels); else read and
   decoded here into pixels the caller frees. */
static bool btbh_gpu_model_decode_texture(
    const cgltf_texture_view *view,
    const char *model_path,
    BTBHGPUDecodeSet *decode_set,
    uint8_t **pixels,
    uint32_t *width,
    uint32_t *height,
    const BTBHGPUDecodeResult **job,
    BTBHGPUModelReport *model_report
) {
    *pixels = NULL;
    *width = 0u;
    *height = 0u;
    *job = NULL;
    /* (Since 0.37.0 its source and refusals: btbh_gpu_model_texture_source.) */
    BTBHGPUModelSource source;
    btbh_gpu_model_texture_source(view, model_path, true, &source);
    if (source.kind == BTBH_GPU_MODEL_SOURCE_NONE) {
        return true;
    }
    if (source.kind == BTBH_GPU_MODEL_SOURCE_REFUSED) {
        btbh_gpu_model_error(model_report, source.message);
        return false;
    }
    const uint8_t *encoded = NULL;
    size_t encoded_size = 0u;
    void *external_bytes = NULL;
    if (source.kind == BTBH_GPU_MODEL_SOURCE_EMBEDDED) {
        encoded = source.bytes;
        encoded_size = source.size;
        /* (Since 0.27.0 decoded on a worker when the load queued it.) */
        const BTBHGPUDecodeResult *taken = btbh_gpu_decode_set_take_memory(decode_set, encoded, encoded_size);
        if (taken != NULL) {
            *job = taken;
            return btbh_gpu_model_decode_texture_job(taken, false, pixels, width, height, model_report);
        }
        btbh_gpu_load_decoded_source(NULL, encoded_size);
    } else {
        char *texture_path = source.path;
        /* (Since 0.27.0 read and decoded on a worker when the load queued it.) */
        const BTBHGPUDecodeResult *taken = btbh_gpu_decode_set_take_file(decode_set, texture_path);
        if (taken != NULL) {
            free(texture_path);
            *job = taken;
            return btbh_gpu_model_decode_texture_job(taken, true, pixels, width, height, model_report);
        }
        cgltf_memory_options memory_options = {0};
        cgltf_file_options file_options = {0};
        file_options.user_data = &btbh_gpu_model_image_read_marker;
        cgltf_size external_size = 0u;
        const cgltf_result read_result = btbh_gpu_model_file_read(
            &memory_options,
            &file_options,
            texture_path,
            &external_size,
            &external_bytes
        );
        if (read_result == cgltf_result_success) {
            btbh_gpu_load_decoded_source(texture_path, 0u);
        }
        free(texture_path);
        if (
            read_result != cgltf_result_success ||
            external_size == 0u ||
            external_size > (cgltf_size)INT_MAX
        ) {
            free(external_bytes);
            btbh_gpu_model_error(
                model_report,
                "Could not read external glTF texture"
            );
            return false;
        }
        encoded = external_bytes;
        encoded_size = (size_t)external_size;
    }
    const bool decoded = btbh_gpu_texture_decode_memory_rgba8(
        encoded,
        encoded_size,
        pixels,
        width,
        height
    );
    free(external_bytes);
    if (!decoded) {
        btbh_gpu_model_error(
            model_report,
            "Could not decode glTF texture for ORM composition"
        );
        return false;
    }
    return true;
}

/* (Since 0.27.0) Whether two texture views read the same image source, so one decode serves both: the same glTF
   image, the same buffer view, or two external images whose resolved paths are spelled the same (as the load would
   read them; two spellings of one file are read twice, as before). */
static bool btbh_gpu_model_same_image(
    const cgltf_texture_view *a,
    const cgltf_texture_view *b,
    const char *model_path
) {
    if (a == NULL || b == NULL || a->texture == NULL || b->texture == NULL || a->texture->image == NULL ||
        b->texture->image == NULL) {
        return false;
    }
    const cgltf_image *left = a->texture->image;
    const cgltf_image *right = b->texture->image;
    if (left == right) {
        return true;
    }
    if (left->buffer_view != NULL || right->buffer_view != NULL) {
        return left->buffer_view == right->buffer_view;
    }
    char *left_path = btbh_gpu_model_resolve_texture_path(model_path, left->uri);
    char *right_path = btbh_gpu_model_resolve_texture_path(model_path, right->uri);
    const bool same = left_path != NULL && right_path != NULL && strcmp(left_path, right_path) == 0;
    free(right_path);
    free(left_path);
    return same;
}

static bool btbh_gpu_model_load_orm_texture(
    BTBHGPUWindow *window,
    const cgltf_texture_view *occlusion_view,
    const cgltf_texture_view *metallic_roughness_view,
    const char *model_path,
    bool share,
    BTBHGPUDecodeSet *decode_set,
    BTBHGPUTexture **texture,
    BTBHGPUModelReport *model_report
) {
    *texture = NULL;
    if (
        (occlusion_view == NULL ||
            occlusion_view->texture == NULL) &&
        (metallic_roughness_view == NULL ||
            metallic_roughness_view->texture == NULL)
    ) {
        return true;
    }
    /* Shared by the pair of external images it is composed from: the composition depends on
       nothing else. An embedded image keeps the texture the model's own. */
    char *occlusion_key = NULL;
    char *metallic_roughness_key = NULL;
    const bool shared =
        share &&
        btbh_gpu_model_orm_share_key(
            occlusion_view,
            model_path,
            &occlusion_key
        ) &&
        btbh_gpu_model_orm_share_key(
            metallic_roughness_view,
            model_path,
            &metallic_roughness_key
        );
    if (shared) {
        BTBHGPUModelTextureShare *existing =
            btbh_gpu_model_texture_share_find(
                window,
                occlusion_key,
                metallic_roughness_key,
                SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                true
            );
        if (existing != NULL) {
            existing->reference_count += 1u;
            *texture = existing->texture;
            btbh_gpu_load_share(BTBH_GPU_LOAD_SHARE_HIT,
                (uint64_t)existing->texture->width * existing->texture->height * 4u);
            free(metallic_roughness_key);
            free(occlusion_key);
            return true;
        }
    }
    uint8_t *occlusion = NULL;
    uint32_t occlusion_width = 0u;
    uint32_t occlusion_height = 0u;
    const BTBHGPUDecodeResult *occlusion_job = NULL;
    uint8_t *metallic_roughness = NULL;
    uint32_t metallic_roughness_width = 0u;
    uint32_t metallic_roughness_height = 0u;
    const BTBHGPUDecodeResult *metallic_roughness_job = NULL;
    bool metallic_roughness_is_occlusion = false;
    uint8_t *composed = NULL;
    uint32_t composed_width = 0u;
    uint32_t composed_height = 0u;
    bool success = btbh_gpu_model_decode_texture(
        occlusion_view,
        model_path,
        decode_set,
        &occlusion,
        &occlusion_width,
        &occlusion_height,
        &occlusion_job,
        model_report
    );
    if (success && occlusion != NULL &&
        btbh_gpu_model_same_image(occlusion_view, metallic_roughness_view, model_path)) {
        /* (Since 0.27.0: one image as both, decoded once; the composition reads both read only, so the texels are the
           same. v2's cocoon decoded its embedded ORM image twice.) */
        metallic_roughness = occlusion;
        metallic_roughness_width = occlusion_width;
        metallic_roughness_height = occlusion_height;
        metallic_roughness_is_occlusion = true;
    } else if (success) {
        success = btbh_gpu_model_decode_texture(
            metallic_roughness_view,
            model_path,
            decode_set,
            &metallic_roughness,
            &metallic_roughness_width,
            &metallic_roughness_height,
            &metallic_roughness_job,
            model_report
        );
    }
    if (success) {
        const uint64_t compose_since = btbh_gpu_load_clock();
        success = btbh_gpu_model_compose_orm_rgba8(
            occlusion,
            occlusion_width,
            occlusion_height,
            metallic_roughness,
            metallic_roughness_width,
            metallic_roughness_height,
            &composed,
            &composed_width,
            &composed_height
        );
        btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_CONVERT, compose_since, (uint64_t)composed_width * composed_height * 4u,
            (uint64_t)composed_width * composed_height);
        if (!success) {
            btbh_gpu_model_error(
                model_report,
                "Could not compose glTF ORM texture"
            );
        }
    }
    if (success) {
        BTBHGPUTextureReport texture_report = {0};
        *texture = btbh_gpu_window_texture_create_rgba8_mipmapped(
            window,
            composed,
            composed_width,
            composed_height,
            BTBH_GPU_TEXTURE_FILTER_TRILINEAR,
            BTBH_GPU_TEXTURE_WRAP_REPEAT,
            &texture_report
        );
        success = *texture != NULL;
        if (!success) {
            btbh_gpu_model_error(
                model_report,
                texture_report.message[0] != '\0'
                    ? texture_report.message
                    : "Could not upload composed glTF ORM texture"
            );
        }
    }
    free(composed);
    /* (A job's pixels are the load's decode set's: given back, not freed.) */
    if (metallic_roughness_job != NULL) {
        btbh_gpu_decode_set_give_back(decode_set, metallic_roughness_job);
    } else if (!metallic_roughness_is_occlusion) {
        free(metallic_roughness);
    }
    if (occlusion_job != NULL) {
        btbh_gpu_decode_set_give_back(decode_set, occlusion_job);
    } else {
        free(occlusion);
    }
    if (success) {
        btbh_gpu_load_share(
            shared ? BTBH_GPU_LOAD_SHARE_MISS : share ? BTBH_GPU_LOAD_SHARE_EMBEDDED : BTBH_GPU_LOAD_SHARE_UNSHARED,
            (uint64_t)composed_width * composed_height * 4u);
    }
    if (success && shared) {
        btbh_gpu_model_texture_share_add(
            window,
            *texture,
            occlusion_key,
            metallic_roughness_key,
            SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
            true
        );
    } else {
        free(metallic_roughness_key);
        free(occlusion_key);
    }
    return success;
}

static bool btbh_gpu_model_load_texture(
    BTBHGPUWindow *window,
    const cgltf_texture_view *view,
    const char *model_path,
    SDL_GPUTextureFormat format,
    bool share,
    BTBHGPUDecodeSet *decode_set,
    BTBHGPUTexture **texture,
    BTBHGPUModelReport *model_report
) {
    *texture = NULL;
    /* (Since 0.37.0 its source and refusals: btbh_gpu_model_texture_source.) */
    BTBHGPUModelSource source;
    btbh_gpu_model_texture_source(view, model_path, false, &source);
    if (source.kind == BTBH_GPU_MODEL_SOURCE_NONE) {
        return true;
    }
    if (source.kind == BTBH_GPU_MODEL_SOURCE_REFUSED) {
        btbh_gpu_model_error(model_report, source.message);
        return false;
    }
    if (source.kind == BTBH_GPU_MODEL_SOURCE_EXTERNAL) {
        char *texture_path = source.path;
        /* Shared by its normalised path and format: an sRGB albedo or emission texture never
           shares with a linear normal one of the same image. */
        char *share_key = share
            ? btbh_gpu_model_texture_share_key(texture_path)
            : NULL;
        if (share_key != NULL) {
            BTBHGPUModelTextureShare *existing =
                btbh_gpu_model_texture_share_find(
                    window,
                    share_key,
                    NULL,
                    format,
                    false
                );
            if (existing != NULL) {
                existing->reference_count += 1u;
                *texture = existing->texture;
                btbh_gpu_load_share(BTBH_GPU_LOAD_SHARE_HIT,
                    (uint64_t)existing->texture->width * existing->texture->height * 4u);
                free(share_key);
                free(texture_path);
                return true;
            }
        }
        BTBHGPUTextureReport texture_report = {0};
        /* (Since 0.27.0 read and decoded on a worker when the load queued it; made here, as inline.) */
        const BTBHGPUDecodeResult *job = btbh_gpu_decode_set_take_file(decode_set, texture_path);
        if (job != NULL) {
            *texture = btbh_gpu_window_texture_load_decoded(
                window,
                job,
                1u,
                BTBH_GPU_TEXTURE_FILTER_TRILINEAR,
                BTBH_GPU_TEXTURE_WRAP_REPEAT,
                format,
                &texture_report
            );
            btbh_gpu_decode_set_give_back(decode_set, job);
        } else {
            *texture = btbh_gpu_window_texture_load_format(
                window,
                texture_path,
                1u,
                BTBH_GPU_TEXTURE_FILTER_TRILINEAR,
                BTBH_GPU_TEXTURE_WRAP_REPEAT,
                format,
                &texture_report
            );
        }
        free(texture_path);
        if (*texture != NULL) {
            btbh_gpu_load_share(share_key != NULL ? BTBH_GPU_LOAD_SHARE_MISS : BTBH_GPU_LOAD_SHARE_UNSHARED,
                (uint64_t)(*texture)->width * (*texture)->height * 4u);
            if (share_key != NULL) {
                btbh_gpu_model_texture_share_add(
                    window,
                    *texture,
                    share_key,
                    NULL,
                    format,
                    false
                );
            }
            return true;
        }
        free(share_key);
        btbh_gpu_model_error(
            model_report,
            texture_report.message[0] != '\0'
                ? texture_report.message
                : "Could not decode or upload external glTF texture"
        );
        return false;
    }
    const uint8_t *encoded = source.bytes;
    BTBHGPUTextureReport texture_report = {0};
    /* (Since 0.27.0 decoded on a worker when the load queued it; made here, as inline.) */
    const BTBHGPUDecodeResult *job =
        btbh_gpu_decode_set_take_memory(decode_set, encoded, source.size);
    if (job != NULL) {
        *texture = btbh_gpu_window_texture_load_decoded(
            window,
            job,
            1u,
            BTBH_GPU_TEXTURE_FILTER_TRILINEAR,
            BTBH_GPU_TEXTURE_WRAP_REPEAT,
            format,
            &texture_report
        );
        btbh_gpu_decode_set_give_back(decode_set, job);
    } else {
        btbh_gpu_load_decoded_source(NULL, source.size);
        *texture = btbh_gpu_window_texture_load_memory_format(
            window,
            encoded,
            source.size,
            1u,
            BTBH_GPU_TEXTURE_FILTER_TRILINEAR,
            BTBH_GPU_TEXTURE_WRAP_REPEAT,
            format,
            &texture_report
        );
    }
    if (*texture != NULL) {
        btbh_gpu_load_share(BTBH_GPU_LOAD_SHARE_EMBEDDED, (uint64_t)(*texture)->width * (*texture)->height * 4u);
        return true;
    }
    btbh_gpu_model_error(
        model_report,
        texture_report.message[0] != '\0'
            ? texture_report.message
            : "Could not decode or upload embedded glTF texture"
    );
    return false;
}

/* (Since 0.27.0) A share the material loop will have made by the time it reaches a later slot of this model: the
   walk's pending ones, keyed as btbh_gpu_model_texture_share_find keys them. */
typedef struct BTBHGPUModelPendingShare {
    char *path;
    char *second_path;
    SDL_GPUTextureFormat format;
    bool composed_orm;
} BTBHGPUModelPendingShare;

typedef struct BTBHGPUModelDecodeQueue {
    BTBHGPUDecodeSet *set;
    BTBHGPUWindow *window;
    const char *model_path;
    bool share;
    BTBHGPUModelPendingShare *pending;   /* grown as the walk needs (the 0.27.0 review: no fixed 6 KB a load) */
    uint32_t pending_count;
    uint32_t pending_capacity;
} BTBHGPUModelDecodeQueue;

static bool btbh_gpu_model_decode_queue_shared(
    const BTBHGPUModelDecodeQueue *queue,
    const char *path,
    const char *second_path,
    SDL_GPUTextureFormat format,
    bool composed_orm
) {
    if (btbh_gpu_model_texture_share_find(queue->window, path, second_path, format, composed_orm) != NULL) {
        return true;
    }
    for (uint32_t index = 0u; index < queue->pending_count; ++index) {
        const BTBHGPUModelPendingShare *pending = &queue->pending[index];
        if (pending->format == format && pending->composed_orm == composed_orm &&
            btbh_gpu_model_texture_share_path_equal(pending->path, path) &&
            btbh_gpu_model_texture_share_path_equal(pending->second_path, second_path)) {
            return true;
        }
    }
    return false;
}

/* Takes the keys either way. When the list can't grow (no memory) the slot is simply queued (its source then counts
   one use the loop won't take: its pixels wait for the set's end, or the bound frees them). */
static void btbh_gpu_model_decode_queue_pend(
    BTBHGPUModelDecodeQueue *queue,
    char *path,
    char *second_path,
    SDL_GPUTextureFormat format,
    bool composed_orm
) {
    if (queue->pending_count == queue->pending_capacity) {
        const uint32_t capacity = queue->pending_capacity == 0u ? 16u : queue->pending_capacity * 2u;
        BTBHGPUModelPendingShare *grown =
            (BTBHGPUModelPendingShare *)realloc(queue->pending, capacity * sizeof(*grown));
        if (grown == NULL) {
            free(path);
            free(second_path);
            return;
        }
        queue->pending = grown;
        queue->pending_capacity = capacity;
    }
    BTBHGPUModelPendingShare *pending = &queue->pending[queue->pending_count++];
    pending->path = path;
    pending->second_path = second_path;
    pending->format = format;
    pending->composed_orm = composed_orm;
}

/* An image the loop would read and decode (btbh_gpu_model_decode_texture's and btbh_gpu_model_load_texture's
   sources): a valid embedded one by its bytes, an external one by its resolved path; one more use of it if queued
   already. What the loop would refuse is left to it (it reports it as before). */
static void btbh_gpu_model_decode_queue_image(BTBHGPUModelDecodeQueue *queue, const cgltf_texture_view *view) {
    if (view == NULL || view->texture == NULL || view->texture->image == NULL) {
        return;
    }
    const cgltf_image *image = view->texture->image;
    if (image->buffer_view != NULL) {
        const cgltf_buffer_view *buffer_view = image->buffer_view;
        if (buffer_view->buffer != NULL && buffer_view->buffer->data != NULL &&
            buffer_view->offset <= buffer_view->buffer->size &&
            buffer_view->size <= buffer_view->buffer->size - buffer_view->offset && buffer_view->size > 0u &&
            buffer_view->size <= (cgltf_size)INT_MAX) {
            (void)btbh_gpu_decode_set_add_memory(queue->set,
                (const uint8_t *)buffer_view->buffer->data + buffer_view->offset, (size_t)buffer_view->size);
        }
        return;
    }
    char *texture_path = btbh_gpu_model_resolve_texture_path(queue->model_path, image->uri);
    if (texture_path != NULL) {
        (void)btbh_gpu_decode_set_add_file(queue->set, texture_path);
        free(texture_path);
    }
}

/* A single texture's slot (albedo, normal, emission), as btbh_gpu_model_load_texture: its image queued unless the
   share cache will give it. */
static void btbh_gpu_model_decode_queue_texture(
    BTBHGPUModelDecodeQueue *queue,
    const cgltf_texture_view *view,
    SDL_GPUTextureFormat format
) {
    if (view == NULL || view->texture == NULL || view->texture->image == NULL) {
        return;
    }
    const cgltf_image *image = view->texture->image;
    if (image->buffer_view == NULL && queue->share) {
        char *texture_path = btbh_gpu_model_resolve_texture_path(queue->model_path, image->uri);
        char *key = texture_path != NULL ? btbh_gpu_model_texture_share_key(texture_path) : NULL;
        free(texture_path);
        if (key != NULL) {
            if (btbh_gpu_model_decode_queue_shared(queue, key, NULL, format, false)) {
                free(key);
                return;
            }
            btbh_gpu_model_decode_queue_pend(queue, key, NULL, format, false);
        }
    }
    btbh_gpu_model_decode_queue_image(queue, view);
}

/* An ORM slot, as btbh_gpu_model_load_orm_texture: its sources queued unless the share cache will give its
   composition; one image as both is one source, read once. */
static void btbh_gpu_model_decode_queue_orm(
    BTBHGPUModelDecodeQueue *queue,
    const cgltf_texture_view *occlusion_view,
    const cgltf_texture_view *metallic_roughness_view
) {
    if ((occlusion_view == NULL || occlusion_view->texture == NULL) &&
        (metallic_roughness_view == NULL || metallic_roughness_view->texture == NULL)) {
        return;
    }
    char *occlusion_key = NULL;
    char *metallic_roughness_key = NULL;
    const bool shared = queue->share &&
        btbh_gpu_model_orm_share_key(occlusion_view, queue->model_path, &occlusion_key) &&
        btbh_gpu_model_orm_share_key(metallic_roughness_view, queue->model_path, &metallic_roughness_key);
    if (shared) {
        if (btbh_gpu_model_decode_queue_shared(queue, occlusion_key, metallic_roughness_key,
                SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, true)) {
            free(metallic_roughness_key);
            free(occlusion_key);
            return;
        }
        btbh_gpu_model_decode_queue_pend(queue, occlusion_key, metallic_roughness_key,
            SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, true);
    } else {
        free(metallic_roughness_key);
        free(occlusion_key);
    }
    btbh_gpu_model_decode_queue_image(queue, occlusion_view);
    if (!btbh_gpu_model_same_image(occlusion_view, metallic_roughness_view, queue->model_path)) {
        btbh_gpu_model_decode_queue_image(queue, metallic_roughness_view);
    }
}

/* Since 0.27.0: walks the model's materials as btbh_gpu_model_load_gltf_materials will and queues every image source
   it will read and decode on the load's set (btbh_gpu_internal.h). */
static void btbh_gpu_model_decode_queue(
    BTBHGPUDecodeSet *set,
    BTBHGPUWindow *window,
    const cgltf_data *data,
    const char *model_path,
    bool share
) {
    if (set == NULL) {
        return;
    }
    const uint64_t since = btbh_gpu_load_clock();
    BTBHGPUModelDecodeQueue walk;
    SDL_zero(walk);
    BTBHGPUModelDecodeQueue *queue = &walk;
    queue->set = set;
    queue->window = window;
    queue->model_path = model_path;
    queue->share = share;
    for (cgltf_size index = 0u; index < data->materials_count; index += 1u) {
        const cgltf_material *source = &data->materials[index];
        if (source->has_pbr_metallic_roughness) {
            btbh_gpu_model_decode_queue_texture(queue, &source->pbr_metallic_roughness.base_color_texture,
                SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB);
        }
        btbh_gpu_model_decode_queue_orm(queue, &source->occlusion_texture,
            &source->pbr_metallic_roughness.metallic_roughness_texture);
        btbh_gpu_model_decode_queue_texture(queue, &source->normal_texture, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM);
        btbh_gpu_model_decode_queue_texture(queue, &source->emissive_texture, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB);
    }
    for (uint32_t index = 0u; index < queue->pending_count; ++index) {
        free(queue->pending[index].path);
        free(queue->pending[index].second_path);
    }
    free(queue->pending);
    btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_DECODE_QUEUE, since, 0u, 0u);
}

/* (Since 0.37.0 shared by load_ex and the prepare) A glTF material's factors, everything but its textures, into
   `destination`, which holds the default (btbh_gpu_model_material_default). */
static void btbh_gpu_model_material_factors(
    BTBHGPUModelMaterialInfo *destination,
    const cgltf_material *source
) {
    destination->roughness = source
        ->pbr_metallic_roughness.roughness_factor;
    destination->metalness = source
        ->pbr_metallic_roughness.metallic_factor;
    if (source->occlusion_texture.texture != NULL) {
        destination->occlusion =
            source->occlusion_texture.scale;
    }
    if (source->has_pbr_metallic_roughness) {
        const cgltf_float *factor = source
            ->pbr_metallic_roughness.base_color_factor;
        destination->albedo_red =
            btbh_gpu_model_color_channel(factor[0]);
        destination->albedo_green =
            btbh_gpu_model_color_channel(factor[1]);
        destination->albedo_blue =
            btbh_gpu_model_color_channel(factor[2]);
        destination->albedo_alpha =
            btbh_gpu_model_color_channel(factor[3]);
    }
    if (source->normal_texture.texture != NULL) {
        destination->normal_scale = source->normal_texture.scale;
    }
    destination->emission_red =
        btbh_gpu_model_color_channel(source->emissive_factor[0]);
    destination->emission_green =
        btbh_gpu_model_color_channel(source->emissive_factor[1]);
    destination->emission_blue =
        btbh_gpu_model_color_channel(source->emissive_factor[2]);
    destination->emission_energy =
        source->has_emissive_strength
            ? source->emissive_strength.emissive_strength
            : 1.0f;
    destination->unlit_enabled = source->unlit ? 1u : 0u;
    destination->double_sided_enabled =
        source->double_sided ? 1u : 0u;
    if (source->alpha_mode == cgltf_alpha_mode_mask) {
        destination->alpha_cutoff = source->alpha_cutoff;
    } else if (source->alpha_mode == cgltf_alpha_mode_blend) {
        destination->transparency_enabled = 1u;
    }
}

/* Each material's factors (btbh_gpu_model_material_factors), then its textures in the slots' order: the albedo (with
   PBR metallic-roughness), the ORM, the normal, the emission. (Before 0.37.0 the factors were set between the
   textures; nothing they set depends on a texture.) */
static bool btbh_gpu_model_load_gltf_materials(
    BTBHGPUModel *model,
    const cgltf_data *data,
    const char *model_path,
    bool load_material_textures,
    bool share_external_textures,
    BTBHGPUDecodeSet *decode_set,
    BTBHGPUModelReport *report
) {
    model->materials = calloc(
        model->material_count,
        sizeof(*model->materials)
    );
    if (model->materials == NULL) {
        btbh_gpu_model_error(
            report,
            "Could not allocate GPU model materials"
        );
        return false;
    }
    for (
        uint32_t index = 0u;
        index < model->material_count;
        index += 1u
    ) {
        btbh_gpu_model_material_default(&model->materials[index]);
    }
    for (
        cgltf_size source_index = 0u;
        source_index < data->materials_count;
        source_index += 1u
    ) {
        const cgltf_material *source =
            &data->materials[source_index];
        BTBHGPUModelMaterialInfo *destination =
            &model->materials[source_index + 1u];
        btbh_gpu_model_material_factors(destination, source);
        if (source->has_pbr_metallic_roughness) {
            if (load_material_textures && !btbh_gpu_model_load_texture(
                    model->owner,
                    &source->pbr_metallic_roughness.base_color_texture,
                    model_path,
                    SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB,
                    share_external_textures,
                    decode_set,
                    &destination->albedo_texture,
                    report
                )) {
                return false;
            }
        }
        if (load_material_textures && !btbh_gpu_model_load_orm_texture(
                model->owner,
                &source->occlusion_texture,
                &source->pbr_metallic_roughness
                    .metallic_roughness_texture,
                model_path,
                share_external_textures,
                decode_set,
                &destination->orm_texture,
                report
            )) {
            return false;
        }
        if (load_material_textures && !btbh_gpu_model_load_texture(
                    model->owner,
                    &source->normal_texture,
                    model_path,
                    SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                    share_external_textures,
                    decode_set,
                    &destination->normal_texture,
                    report
                )) {
            return false;
        }
        if (load_material_textures && !btbh_gpu_model_load_texture(
                model->owner,
                &source->emissive_texture,
                model_path,
                SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB,
                share_external_textures,
                decode_set,
                &destination->emission_texture,
                report
            )) {
            return false;
        }
    }
    return true;
}

bool btbh_gpu_geometry_copy(
    SDL_GPUDevice *device,
    SDL_GPUBuffer *buffer,
    uint32_t offset,
    const void *bytes,
    uint32_t size
) {
    uint32_t staging_offset = 0u;
    SDL_GPUTransferBuffer *transfer = btbh_gpu_staging_acquire(device, size, &staging_offset);
    if (transfer == NULL) {
        return false;
    }
    void *mapped = SDL_MapGPUTransferBuffer(device, transfer, false);
    if (mapped == NULL) {
        btbh_gpu_staging_abandon(device, transfer);
        return false;
    }
    memcpy((uint8_t *)mapped + staging_offset, bytes, size);
    SDL_UnmapGPUTransferBuffer(device, transfer);
    /* (Since 0.26.1 into the device thread's upload batch, submitted with the next ones before anything later runs:
       btbh_gpu_internal.h. Otherwise a command buffer of its own, as before.) */
    SDL_GPUCommandBuffer *command = NULL;
    SDL_GPUCopyPass *copy = NULL;
    const BTBHGPUUploadBatchUse use = btbh_gpu_upload_batch_begin(device, &transfer, 1u, size, &copy);
    if (use == BTBH_GPU_UPLOAD_OWN) {
        command = SDL_AcquireGPUCommandBuffer(device);
        copy = command != NULL ? SDL_BeginGPUCopyPass(command) : NULL;
    }
    if (copy == NULL) {
        if (command != NULL) {
            (void) SDL_CancelGPUCommandBuffer(command);
        }
        btbh_gpu_staging_abandon(device, transfer);
        return false;
    }
    SDL_GPUTransferBufferLocation source = {0};
    source.transfer_buffer = transfer;
    source.offset = staging_offset;
    SDL_GPUBufferRegion destination = {0};
    destination.buffer = buffer;
    destination.offset = offset;
    destination.size = size;
    SDL_UploadToGPUBuffer(copy, &source, &destination, false);
    if (use == BTBH_GPU_UPLOAD_BATCHED) {
        btbh_gpu_upload_batch_add(device, BTBH_GPU_UPLOAD_KIND_ARENA, &transfer, 1u, size);
        return true;
    }
    SDL_EndGPUCopyPass(copy);
    btbh_gpu_upload_count_own(BTBH_GPU_UPLOAD_KIND_ARENA);
    return btbh_gpu_staging_submit(device, command, transfer);
}

/* ---- The geometry arenas (RFC 0011; since 0.40.0, RFC 0034, freed ranges reused, the floor, the reserve) ---- */

void btbh_gpu_window_geometry_arenas_init(BTBHGPUWindow *window) {
    if (window == NULL) {
        return;
    }
    SDL_zero(window->vertex_arena);
    SDL_zero(window->index_arena);
    window->vertex_arena.window = window;
    window->vertex_arena.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
    window->vertex_arena.block_bytes = BTBH_GPU_GEOMETRY_VERTEX_BLOCK_BYTES;
    window->vertex_arena.floor_bytes = BTBH_GPU_GEOMETRY_VERTEX_BLOCK_BYTES;
    window->index_arena.window = window;
    window->index_arena.usage = SDL_GPU_BUFFERUSAGE_INDEX;
    window->index_arena.block_bytes = BTBH_GPU_GEOMETRY_INDEX_BLOCK_BYTES;
    window->index_arena.floor_bytes = BTBH_GPU_GEOMETRY_INDEX_BLOCK_BYTES;
}

static uint64_t btbh_gpu_geometry_block_free_bytes(const BTBHGPUGeometryBlock *block) {
    uint64_t bytes = 0u;
    for (uint32_t index = 0u; index < block->run_count; index += 1u) {
        bytes += block->runs[index].size;
    }
    return bytes;
}

static uint64_t btbh_gpu_geometry_arena_free_bytes(const BTBHGPUGeometryArena *arena) {
    uint64_t bytes = 0u;
    for (uint32_t index = 0u; index < arena->block_count; index += 1u) {
        bytes += btbh_gpu_geometry_block_free_bytes(arena->blocks[index]);
    }
    return bytes;
}

/* Room for one more run at `at` (the later ones moved up): false when there is no memory. */
static bool btbh_gpu_geometry_runs_insert(BTBHGPUGeometryBlock *block, uint32_t at, BTBHGPUGeometryRun run) {
    if (block->run_count == block->run_capacity) {
        const uint32_t capacity = block->run_capacity == 0u ? 8u : block->run_capacity * 2u;
        BTBHGPUGeometryRun *runs = realloc(block->runs, (size_t)capacity * sizeof(*runs));
        if (runs == NULL) {
            return false;
        }
        block->runs = runs;
        block->run_capacity = capacity;
    }
    memmove(&block->runs[at + 1u], &block->runs[at], (size_t)(block->run_count - at) * sizeof(*block->runs));
    block->runs[at] = run;
    block->run_count += 1u;
    return true;
}

static void btbh_gpu_geometry_runs_remove(BTBHGPUGeometryBlock *block, uint32_t at) {
    memmove(&block->runs[at], &block->runs[at + 1u], (size_t)(block->run_count - at - 1u) * sizeof(*block->runs));
    block->run_count -= 1u;
}

/* [offset, offset + size) made free in its block, merged with the free runs it touches. (No memory for a new run: the
   bytes stay out of use, which is safe.) */
static void btbh_gpu_geometry_block_free_range(BTBHGPUGeometryBlock *block, uint32_t offset, uint32_t size) {
    uint32_t at = 0u;
    while (at < block->run_count && block->runs[at].offset < offset) {
        at += 1u;
    }
    const bool joins_previous = at > 0u && block->runs[at - 1u].offset + block->runs[at - 1u].size == offset;
    const bool joins_next = at < block->run_count && offset + size == block->runs[at].offset;
    if (joins_previous && joins_next) {
        block->runs[at - 1u].size += size + block->runs[at].size;
        btbh_gpu_geometry_runs_remove(block, at);
    } else if (joins_previous) {
        block->runs[at - 1u].size += size;
    } else if (joins_next) {
        block->runs[at].offset = offset;
        block->runs[at].size += size;
    } else {
        const BTBHGPUGeometryRun run = { offset, size };
        (void)btbh_gpu_geometry_runs_insert(block, at, run);
    }
}

static void btbh_gpu_geometry_block_drop(BTBHGPUGeometryBlock *block, SDL_GPUDevice *device) {
    if (block->buffer != NULL && device != NULL) {
        SDL_ReleaseGPUBuffer(device, block->buffer);
    }
    free(block->runs);
    free(block);
}

/* Releases the arena's emptied blocks (no range live or retired): each one is kept while the free room without it would
   fall below the floor, else released. Of those that can go, the largest goes first; one too large to go (its room is
   needed for the floor) is kept, and a smaller one may still go (since 0.40.0's review: until then the trim stopped at
   the largest). */
static void btbh_gpu_geometry_arena_trim(BTBHGPUGeometryArena *arena, SDL_GPUDevice *device) {
    for (;;) {
        const uint64_t free_bytes = btbh_gpu_geometry_arena_free_bytes(arena);
        uint32_t chosen = UINT32_MAX;
        for (uint32_t index = 0u; index < arena->block_count; index += 1u) {
            const BTBHGPUGeometryBlock *block = arena->blocks[index];
            if (block->live != 0u || block->retired != 0u) {
                continue;
            }
            const uint64_t block_free = btbh_gpu_geometry_block_free_bytes(block);
            if (free_bytes < block_free || free_bytes - block_free < arena->floor_bytes) {
                continue;  /* (kept for the floor) */
            }
            if (chosen == UINT32_MAX || block->capacity > arena->blocks[chosen]->capacity) {
                chosen = index;
            }
        }
        if (chosen == UINT32_MAX) {
            return;
        }
        BTBHGPUGeometryBlock *block = arena->blocks[chosen];
        memmove(&arena->blocks[chosen], &arena->blocks[chosen + 1u],
            (size_t)(arena->block_count - chosen - 1u) * sizeof(*arena->blocks));
        arena->block_count -= 1u;
        arena->blocks_released += 1u;
        btbh_gpu_geometry_block_drop(block, device);
    }
}

void btbh_gpu_geometry_arena_settle(BTBHGPUGeometryArena *arena, SDL_GPUDevice *device) {
    if (arena == NULL) {
        return;
    }
    const bool pending = arena->window != NULL && arena->window->pending_command != NULL && device != NULL;
    if (!pending && arena->retired_count > 0u) {
        for (uint32_t index = 0u; index < arena->retired_count; index += 1u) {
            BTBHGPUGeometryRetired *retired = &arena->retired[index];
            btbh_gpu_geometry_block_free_range(retired->block, retired->offset, retired->size);
            retired->block->retired -= 1u;
        }
        arena->retired_count = 0u;
        arena->retired_bytes = 0u;
    }
    btbh_gpu_geometry_arena_trim(arena, device);
}

/* (Test-only, btbh_gpu_geometry_test_fail_opens_after) The block opens left before they fail; UINT32_MAX: never. */
static SDL_AtomicInt btbh_gpu_geometry_test_opens_left = { -1 };

void btbh_gpu_geometry_test_fail_opens_after(uint32_t opens) {
    (void)SDL_SetAtomicInt(&btbh_gpu_geometry_test_opens_left, opens == UINT32_MAX ? -1 : (int)SDL_min(opens, 0x7fffffffu));
}

/* A new empty block of `size` bytes at the arena's end (counted as opened): NULL when SDL or memory failed. */
static BTBHGPUGeometryBlock *btbh_gpu_geometry_arena_open(
    SDL_GPUDevice *device,
    BTBHGPUGeometryArena *arena,
    uint32_t size
) {
    const int opens_left = SDL_GetAtomicInt(&btbh_gpu_geometry_test_opens_left);
    if (opens_left == 0) {
        SDL_SetError("%s", "A geometry block open failed (btbh_gpu_geometry_test_fail_opens_after)");
        return NULL;
    }
    if (opens_left > 0) {
        (void)SDL_AddAtomicInt(&btbh_gpu_geometry_test_opens_left, -1);
    }
    if (arena->block_count == arena->block_capacity) {
        const uint32_t capacity = arena->block_capacity == 0u ? 8u : arena->block_capacity * 2u;
        BTBHGPUGeometryBlock **blocks = realloc(arena->blocks, (size_t)capacity * sizeof(*blocks));
        if (blocks == NULL) {
            return NULL;
        }
        arena->blocks = blocks;
        arena->block_capacity = capacity;
    }
    BTBHGPUGeometryBlock *block = calloc(1, sizeof(*block));
    if (block == NULL) {
        return NULL;
    }
    const BTBHGPUGeometryRun whole = { 0u, size };
    if (!btbh_gpu_geometry_runs_insert(block, 0u, whole)) {
        free(block);
        return NULL;
    }
    SDL_GPUBufferCreateInfo buffer_info = {0};
    buffer_info.usage = arena->usage;
    buffer_info.size = size;
    block->buffer = SDL_CreateGPUBuffer(device, &buffer_info);
    if (block->buffer == NULL) {
        free(block->runs);
        free(block);
        return NULL;
    }
    block->arena = arena;
    block->capacity = size;
    arena->blocks[arena->block_count] = block;
    arena->block_count += 1u;
    arena->blocks_opened += 1u;
    btbh_gpu_load_note_block_opened();
    return block;
}

/* The smallest free run of any block holding `size` bytes at a multiple of `alignment` (ties: the lowest block, then
   the lowest offset): false when none does. */
static bool btbh_gpu_geometry_arena_fit(
    const BTBHGPUGeometryArena *arena,
    uint32_t alignment,
    uint32_t size,
    uint32_t *block_index,
    uint32_t *run_index,
    uint32_t *start
) {
    bool found = false;
    uint32_t best = 0u;
    for (uint32_t b = 0u; b < arena->block_count; b += 1u) {
        const BTBHGPUGeometryBlock *block = arena->blocks[b];
        for (uint32_t r = 0u; r < block->run_count; r += 1u) {
            const BTBHGPUGeometryRun run = block->runs[r];
            const uint64_t aligned = ((uint64_t)run.offset + alignment - 1u) / alignment * alignment;
            if (aligned + size > (uint64_t)run.offset + run.size || (found && run.size >= best)) {
                continue;
            }
            found = true;
            best = run.size;
            *block_index = b;
            *run_index = r;
            *start = (uint32_t)aligned;
        }
    }
    return found;
}

/* [start, start + size) taken out of the run (its block's), which holds it: what is left before and after stays
 * free. */
static void btbh_gpu_geometry_block_take(BTBHGPUGeometryBlock *block, uint32_t run_index, uint32_t start,
    uint32_t size) {
    const BTBHGPUGeometryRun run = block->runs[run_index];
    const uint32_t end = start + size;
    const uint32_t run_end = run.offset + run.size;
    const bool before = start > run.offset;
    const bool after = end < run_end;
    if (before && after) {
        block->runs[run_index].size = start - run.offset;
        const BTBHGPUGeometryRun rest = { end, run_end - end };
        if (!btbh_gpu_geometry_runs_insert(block, run_index + 1u, rest)) {
            /* (No memory: the tail stays out of use, which is safe.) */
        }
    } else if (before) {
        block->runs[run_index].size = start - run.offset;
    } else if (after) {
        block->runs[run_index].offset = end;
        block->runs[run_index].size = run_end - end;
    } else {
        btbh_gpu_geometry_runs_remove(block, run_index);
    }
}

BTBHGPUGeometryBlock *btbh_gpu_geometry_arena_upload(
    SDL_GPUDevice *device,
    BTBHGPUGeometryArena *arena,
    uint32_t alignment,
    const void *bytes,
    uint32_t size,
    uint32_t *offset
) {
    if (device == NULL || arena == NULL || bytes == NULL || size == 0u || alignment == 0u || arena->usage == 0u) {
        return NULL;
    }
    btbh_gpu_geometry_arena_settle(arena, device);
    uint32_t block_index = 0u;
    uint32_t run_index = 0u;
    uint32_t start = 0u;
    bool opened = false;
    if (!btbh_gpu_geometry_arena_fit(arena, alignment, size, &block_index, &run_index, &start)) {
        const uint32_t block_bytes = size > arena->block_bytes ? size : arena->block_bytes;
        if (btbh_gpu_geometry_arena_open(device, arena, block_bytes) == NULL) {
            return NULL;
        }
        opened = true;
        block_index = arena->block_count - 1u;
        run_index = 0u;
        start = 0u;
    }
    BTBHGPUGeometryBlock *block = arena->blocks[block_index];
    if (!btbh_gpu_geometry_copy(device, block->buffer, start, bytes, size)) {
        if (opened) {
            /* (The new block goes again: nothing was placed in it.) */
            arena->block_count -= 1u;
            arena->blocks_released += 1u;
            btbh_gpu_geometry_block_drop(block, device);
        }
        return NULL;
    }
    btbh_gpu_geometry_block_take(block, run_index, start, size);
    block->used_bytes += size;
    block->live += 1u;
    *offset = start;
    return block;
}

void btbh_gpu_geometry_range_release(
    BTBHGPUGeometryBlock *block,
    uint32_t offset,
    uint32_t size,
    SDL_GPUDevice *device
) {
    if (block == NULL || block->live == 0u) {
        return;
    }
    BTBHGPUGeometryArena *arena = block->arena;
    block->live -= 1u;
    block->used_bytes -= size <= block->used_bytes ? size : block->used_bytes;
    if (device == NULL) {
        /* (The device is shut down: its buffers are gone. The range is forgotten, and an emptied block with it.) */
        btbh_gpu_geometry_block_free_range(block, offset, size);
        if (block->live == 0u && block->retired == 0u) {
            for (uint32_t index = 0u; index < arena->block_count; index += 1u) {
                if (arena->blocks[index] == block) {
                    memmove(&arena->blocks[index], &arena->blocks[index + 1u],
                        (size_t)(arena->block_count - index - 1u) * sizeof(*arena->blocks));
                    arena->block_count -= 1u;
                    arena->blocks_released += 1u;
                    btbh_gpu_geometry_block_drop(block, NULL);
                    break;
                }
            }
        }
        return;
    }
    if (arena->window != NULL && arena->window->pending_command != NULL) {
        /* A frame recorded and not yet submitted may read it, and an upload now would be submitted before that frame
           (the upload batch goes first): retired until the frame is submitted or dropped. */
        if (arena->retired_count == arena->retired_capacity) {
            const uint32_t capacity = arena->retired_capacity == 0u ? 64u : arena->retired_capacity * 2u;
            BTBHGPUGeometryRetired *retired = realloc(arena->retired, (size_t)capacity * sizeof(*retired));
            if (retired == NULL) {
                /* (No memory: the range stays out of use, which is safe.) */
                btbh_gpu_geometry_arena_trim(arena, device);
                return;
            }
            arena->retired = retired;
            arena->retired_capacity = capacity;
        }
        BTBHGPUGeometryRetired *entry = &arena->retired[arena->retired_count];
        entry->block = block;
        entry->offset = offset;
        entry->size = size;
        arena->retired_count += 1u;
        arena->retired_bytes += size;
        block->retired += 1u;
        return;
    }
    /* No frame pending: every frame that read it is submitted, and SDL's barrier orders a later write after them. */
    btbh_gpu_geometry_block_free_range(block, offset, size);
    btbh_gpu_geometry_arena_settle(arena, device);
}

static bool btbh_gpu_model_upload_vertices(
    BTBHGPUModel *model,
    BTBHGPUModelPrimitive *destination,
    const void *vertices,
    uint32_t vertex_size
) {
    uint32_t offset = 0u;
    const uint64_t upload_since = btbh_gpu_load_clock();
    destination->vertex_block = btbh_gpu_geometry_arena_upload(
        model->owner->device->gpu,
        &model->owner->vertex_arena,
        (uint32_t) sizeof(BTBHGPUModelVertex),
        vertices,
        vertex_size,
        &offset
    );
    btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_GEOMETRY_UPLOAD, upload_since, vertex_size, 0u);
    if (destination->vertex_block == NULL) {
        return false;
    }
    destination->vertex_buffer = destination->vertex_block->buffer;
    destination->vertex_base =
        (int32_t) (offset / (uint32_t) sizeof(BTBHGPUModelVertex));
    destination->vertex_range_bytes = vertex_size;
    return true;
}

static bool btbh_gpu_model_upload_indices(
    BTBHGPUModel *model,
    BTBHGPUModelPrimitive *destination,
    const uint32_t *indices,
    uint32_t index_size
) {
    uint32_t offset = 0u;
    const uint64_t upload_since = btbh_gpu_load_clock();
    destination->index_block = btbh_gpu_geometry_arena_upload(
        model->owner->device->gpu,
        &model->owner->index_arena,
        (uint32_t) sizeof(uint32_t),
        indices,
        index_size,
        &offset
    );
    btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_GEOMETRY_UPLOAD, upload_since, index_size, 0u);
    if (destination->index_block == NULL) {
        return false;
    }
    destination->index_buffer = destination->index_block->buffer;
    destination->first_index = offset / (uint32_t) sizeof(uint32_t);
    destination->index_range_bytes = index_size;
    return true;
}

static void btbh_gpu_geometry_arena_free(
    BTBHGPUGeometryArena *arena,
    SDL_GPUDevice *device
) {
    for (uint32_t index = 0u; index < arena->block_count; index += 1u) {
        btbh_gpu_geometry_block_drop(arena->blocks[index], device);
    }
    free(arena->blocks);
    free(arena->retired);
    arena->blocks = NULL;
    arena->block_count = 0u;
    arena->block_capacity = 0u;
    arena->retired = NULL;
    arena->retired_count = 0u;
    arena->retired_capacity = 0u;
    arena->retired_bytes = 0u;
}

void btbh_gpu_window_release_geometry_arenas(BTBHGPUWindow *window) {
    if (window == NULL) {
        return;
    }
    SDL_GPUDevice *device =
        window->device != NULL && !window->device->shutdown
            ? window->device->gpu
            : NULL;
    btbh_gpu_geometry_arena_free(&window->vertex_arena, device);
    btbh_gpu_geometry_arena_free(&window->index_arena, device);
}

static void btbh_gpu_model_unlink(BTBHGPUModel *model) {
    BTBHGPUWindow *owner = model->owner;
    if (owner == NULL) {
        return;
    }
    if (model->previous != NULL) {
        model->previous->next = model->next;
    } else if (owner->model_head == model) {
        owner->model_head = model->next;
    }
    if (model->next != NULL) {
        model->next->previous = model->previous;
    }
    model->owner = NULL;
    model->previous = NULL;
    model->next = NULL;
}

static void btbh_gpu_model_release_handles(
    BTBHGPUModel *model,
    SDL_GPUDevice *device
) {
    if (model->materials != NULL) {
        for (
            uint32_t index = 0u;
            index < model->material_count;
            index += 1u
        ) {
            BTBHGPUModelMaterialInfo *material =
                &model->materials[index];
            if (material->albedo_texture != NULL) {
                btbh_gpu_model_texture_release(material->albedo_texture);
                material->albedo_texture = NULL;
            }
            if (material->emission_texture != NULL) {
                btbh_gpu_model_texture_release(material->emission_texture);
                material->emission_texture = NULL;
            }
            if (material->normal_texture != NULL) {
                btbh_gpu_model_texture_release(material->normal_texture);
                material->normal_texture = NULL;
            }
            if (material->orm_texture != NULL) {
                btbh_gpu_model_texture_release(material->orm_texture);
                material->orm_texture = NULL;
            }
        }
    }
    if (model->primitives == NULL) {
        return;
    }
    for (uint32_t index = 0; index < model->primitive_count; index += 1u) {
        BTBHGPUModelPrimitive *primitive = &model->primitives[index];
        btbh_gpu_geometry_range_release(
            primitive->index_block, primitive->first_index * (uint32_t) sizeof(uint32_t), primitive->index_range_bytes,
            device);
        btbh_gpu_geometry_range_release(
            primitive->vertex_block, (uint32_t) primitive->vertex_base * (uint32_t) sizeof(BTBHGPUModelVertex),
            primitive->vertex_range_bytes, device);
        primitive->index_block = NULL;
        primitive->vertex_block = NULL;
        primitive->index_buffer = NULL;
        primitive->vertex_buffer = NULL;
        free(primitive->positions);
        free(primitive->indices);
        free(primitive->joint_bounds);
        primitive->positions = NULL;
        primitive->indices = NULL;
        primitive->joint_bounds = NULL;
        primitive->joint_bound_count = 0u;
    }
}

static const cgltf_accessor *btbh_gpu_model_attribute(
    const cgltf_primitive *primitive,
    cgltf_attribute_type type,
    cgltf_int set_index
) {
    for (
        cgltf_size index = 0;
        index < primitive->attributes_count;
        index += 1
    ) {
        const cgltf_attribute *attribute = &primitive->attributes[index];
        if (attribute->type == type && attribute->index == set_index) {
            return attribute->data;
        }
    }
    return NULL;
}

static bool btbh_gpu_model_unpack_attribute(
    const cgltf_accessor *accessor,
    uint32_t vertex_count,
    BTBHGPUFloatAttribute *attribute
) {
    memset(attribute, 0, sizeof(*attribute));
    if (accessor == NULL) {
        return true;
    }
    const cgltf_size component_count =
        cgltf_num_components(accessor->type);
    if (
        accessor->count != vertex_count ||
        component_count == 0 ||
        component_count > 4 ||
        accessor->count > SIZE_MAX / component_count ||
        accessor->count * component_count >
            SIZE_MAX / sizeof(float)
    ) {
        return false;
    }
    const cgltf_size float_count =
        accessor->count * component_count;
    attribute->values = malloc(float_count * sizeof(float));
    if (attribute->values == NULL) {
        return false;
    }
    if (
        cgltf_accessor_unpack_floats(
            accessor,
            attribute->values,
            float_count
        ) != float_count
    ) {
        free(attribute->values);
        memset(attribute, 0, sizeof(*attribute));
        return false;
    }
    attribute->component_count = (uint32_t) component_count;
    return true;
}

static void btbh_gpu_model_copy_attribute(
    const BTBHGPUFloatAttribute *attribute,
    uint32_t index,
    float *destination,
    uint32_t destination_count
) {
    if (attribute->values == NULL) {
        return;
    }
    const uint32_t count =
        attribute->component_count < destination_count
            ? attribute->component_count
            : destination_count;
    memcpy(
        destination,
        attribute->values +
            (size_t) index * attribute->component_count,
        (size_t) count * sizeof(float)
    );
}

static void btbh_gpu_model_release_attribute(
    BTBHGPUFloatAttribute *attribute
) {
    free(attribute->values);
    memset(attribute, 0, sizeof(*attribute));
}

static void btbh_gpu_model_transform_position(
    float position[3],
    const float transform[16]
) {
    const float x = position[0];
    const float y = position[1];
    const float z = position[2];
    position[0] =
        transform[0] * x +
        transform[4] * y +
        transform[8] * z +
        transform[12];
    position[1] =
        transform[1] * x +
        transform[5] * y +
        transform[9] * z +
        transform[13];
    position[2] =
        transform[2] * x +
        transform[6] * y +
        transform[10] * z +
        transform[14];
}

static void btbh_gpu_model_normal_matrix(
    const float transform[16],
    float normal_matrix[9]
) {
    const float a = transform[0];
    const float b = transform[4];
    const float c = transform[8];
    const float d = transform[1];
    const float e = transform[5];
    const float f = transform[9];
    const float g = transform[2];
    const float h = transform[6];
    const float i = transform[10];
    const float determinant =
        a * (e * i - f * h) -
        b * (d * i - f * g) +
        c * (d * h - e * g);
    const float cofactors[9] = {
        e * i - f * h,
        f * g - d * i,
        d * h - e * g,
        c * h - b * i,
        a * i - c * g,
        b * g - a * h,
        b * f - c * e,
        c * d - a * f,
        a * e - b * d
    };
    /* The inverse transpose: the cofactors over the determinant. (0.30.0) Where the determinant is at most
       FLT_EPSILON (a node scaled about 0.005 or less, a part in millimetres) or not finite, the cofactors times a
       power of two that brings the largest to 0.5..1, with the determinant's sign (as `reverse` reads it, below 0 or
       not). Before 0.30.0 they were taken as they are, which dropped the sign: a small mirroring node's normals
       pointed inward. A power of two leaves every product and so the normalised normal as the plain cofactors gave
       it, and a tiny node's normals still normalise (btbh_gpu_model_transform_direction leaves a direction of
       FLT_EPSILON or less as it is). Cofactors not finite: the identity. */
    float scale;
    if (fabsf(determinant) > FLT_EPSILON && isfinite(determinant)) {
        scale = 1.0f / determinant;
    } else {
        float largest = 0.0f;
        bool finite = true;
        for (uint32_t index = 0u; index < 9u; index += 1u) {
            finite = finite && isfinite(cofactors[index]);
            largest = fmaxf(largest, fabsf(cofactors[index]));
        }
        if (!finite) {
            for (uint32_t index = 0u; index < 9u; index += 1u) {
                normal_matrix[index] = index % 4u == 0u ? 1.0f : 0.0f;
            }
            return;
        }
        int exponent = 0;
        (void) frexpf(largest, &exponent);
        if (exponent < -126) {
            exponent = -126;
        }
        scale = ldexpf(determinant < 0.0f ? -1.0f : 1.0f, -exponent);
    }
    for (uint32_t index = 0u; index < 9u; index += 1u) {
        normal_matrix[index] = cofactors[index] * scale;
    }
}

static void btbh_gpu_model_transform_direction(
    float direction[3],
    const float normal_matrix[9]
) {
    const float x = direction[0];
    const float y = direction[1];
    const float z = direction[2];
    direction[0] =
        normal_matrix[0] * x +
        normal_matrix[1] * y +
        normal_matrix[2] * z;
    direction[1] =
        normal_matrix[3] * x +
        normal_matrix[4] * y +
        normal_matrix[5] * z;
    direction[2] =
        normal_matrix[6] * x +
        normal_matrix[7] * y +
        normal_matrix[8] * z;
    const float length = sqrtf(
        direction[0] * direction[0] +
        direction[1] * direction[1] +
        direction[2] * direction[2]
    );
    if (length > FLT_EPSILON) {
        direction[0] /= length;
        direction[1] /= length;
        direction[2] /= length;
    }
}

static void btbh_gpu_model_transform_tangent(
    float tangent[4],
    const float transform[16]
) {
    const float x = tangent[0];
    const float y = tangent[1];
    const float z = tangent[2];
    tangent[0] =
        transform[0] * x +
        transform[4] * y +
        transform[8] * z;
    tangent[1] =
        transform[1] * x +
        transform[5] * y +
        transform[9] * z;
    tangent[2] =
        transform[2] * x +
        transform[6] * y +
        transform[10] * z;
    const float length = sqrtf(
        tangent[0] * tangent[0] +
        tangent[1] * tangent[1] +
        tangent[2] * tangent[2]
    );
    if (length > FLT_EPSILON) {
        tangent[0] /= length;
        tangent[1] /= length;
        tangent[2] /= length;
    }
    const float determinant =
        transform[0] * (
            transform[5] * transform[10] -
            transform[9] * transform[6]
        ) -
        transform[4] * (
            transform[1] * transform[10] -
            transform[9] * transform[2]
        ) +
        transform[8] * (
            transform[1] * transform[6] -
            transform[5] * transform[2]
        );
    if (determinant < 0.0f) {
        tangent[3] = -tangent[3];
    }
}

/* (Since 0.37.0 the bounds as arrays: a model's, or a prepared model's.) */
static void btbh_gpu_model_include_position(
    float minimum[3],
    float maximum[3],
    const float position[3]
) {
    for (uint32_t axis = 0; axis < 3u; axis += 1u) {
        if (position[axis] < minimum[axis]) {
            minimum[axis] = position[axis];
        }
        if (position[axis] > maximum[axis]) {
            maximum[axis] = position[axis];
        }
    }
}

/* (0.27.0, the phone TAAU's moving bodies) The primitive's per-joint bounds (BTBHGPUModelPrimitive.joint_bounds) from
   its decoded vertices: each joint slot with a weight above 0 grows its joint's box by the vertex's position. A failed
   allocation leaves none (the model's bounds stand in). */
static void btbh_gpu_model_store_joint_bounds(
    BTBHGPUModelPrimitive *destination,
    const BTBHGPUModelVertex *vertices,
    uint32_t vertex_count
) {
    uint32_t joint_count = 0u;
    for (uint32_t index = 0u; index < vertex_count; index += 1u) {
        for (uint32_t slot = 0u; slot < 4u; slot += 1u) {
            const float joint = vertices[index].joints[slot];
            if (vertices[index].weights[slot] > 0.0f && joint >= 0.0f && joint <= (float) UINT8_MAX &&
                (uint32_t) joint + 1u > joint_count) {
                joint_count = (uint32_t) joint + 1u;
            }
        }
    }
    if (joint_count == 0u) {
        return;
    }
    float *bounds = malloc((size_t) joint_count * 6u * sizeof(float));
    if (bounds == NULL) {
        return;
    }
    for (uint32_t joint = 0u; joint < joint_count; joint += 1u) {
        for (uint32_t axis = 0u; axis < 3u; axis += 1u) {
            bounds[joint * 6u + axis] = FLT_MAX;
            bounds[joint * 6u + 3u + axis] = -FLT_MAX;
        }
    }
    for (uint32_t index = 0u; index < vertex_count; index += 1u) {
        const BTBHGPUModelVertex *vertex = &vertices[index];
        for (uint32_t slot = 0u; slot < 4u; slot += 1u) {
            const float joint = vertex->joints[slot];
            if (!(vertex->weights[slot] > 0.0f) || joint < 0.0f || joint > (float) UINT8_MAX) {
                continue;
            }
            float *box = &bounds[(uint32_t) joint * 6u];
            for (uint32_t axis = 0u; axis < 3u; axis += 1u) {
                box[axis] = fminf(box[axis], vertex->position[axis]);
                box[3u + axis] = fmaxf(box[3u + axis], vertex->position[axis]);
            }
        }
    }
    destination->joint_bounds = bounds;
    destination->joint_bound_count = joint_count;
}

/* (0.30.0) glTF 2.0, 3.7.2.1 (Meshes, Overview): "When normals are not specified, client implementations MUST calculate
   flat normals and the provided tangents (if present) MUST be ignored." Before 0.30.0 every vertex of a primitive
   without NORMAL took (0, 1, 0). A triangle's flat normal: the unit normal round which its corners a, b, c, in the
   file's order and space, turn counter-clockwise (glTF's front face), so outward; false for a triangle without area or
   with a corner not finite, which keeps the default. (+ 0.0f: no negative zero, as a file's axis has none.) */
static bool btbh_gpu_model_flat_normal(
    const float a[3],
    const float b[3],
    const float c[3],
    float normal[3]
) {
    const double ab[3] = {(double) b[0] - a[0], (double) b[1] - a[1], (double) b[2] - a[2]};
    const double ac[3] = {(double) c[0] - a[0], (double) c[1] - a[1], (double) c[2] - a[2]};
    const double cross[3] = {
        ab[1] * ac[2] - ab[2] * ac[1],
        ab[2] * ac[0] - ab[0] * ac[2],
        ab[0] * ac[1] - ab[1] * ac[0]
    };
    const double length = sqrt(cross[0] * cross[0] + cross[1] * cross[1] + cross[2] * cross[2]);
    if (!(length > 0.0) || !isfinite(length)) {
        return false;
    }
    for (uint32_t axis = 0u; axis < 3u; axis += 1u) {
        normal[axis] = (float) (cross[axis] / length) + 0.0f;
    }
    return true;
}

/* (0.30.0) A flat triangle's tangent from its uvs (TEXCOORD_0), glTF's TANGENT being ignored without NORMAL: what
   MikkTSpace (glTF's SHOULD) gives a triangle whose vertices are its own. The direction in which u grows across the
   triangle, at right angles to its normal; w the handedness, so that the bitangent, cross(normal, tangent) times w,
   points up the image: v shrinking, as glTF's uvs run down an image and its normal textures' +Y is up. `corners` and
   `uvs` in the file's order and space. False where the uvs have no area or u grows along the normal (not finite
   either): btbh_gpu_model_flat_tangent stands in. */
static bool btbh_gpu_model_uv_tangent(
    const float *const corners[3],
    const float *const uvs[3],
    const float normal[3],
    float tangent[4]
) {
    double ab[3];
    double ac[3];
    for (uint32_t axis = 0u; axis < 3u; axis += 1u) {
        ab[axis] = (double) corners[1][axis] - corners[0][axis];
        ac[axis] = (double) corners[2][axis] - corners[0][axis];
    }
    const double du_b = (double) uvs[1][0] - uvs[0][0];
    const double dv_b = (double) uvs[1][1] - uvs[0][1];
    const double du_c = (double) uvs[2][0] - uvs[0][0];
    const double dv_c = (double) uvs[2][1] - uvs[0][1];
    const double area = du_b * dv_c - du_c * dv_b;
    if (!(fabs(area) > 0.0) || !isfinite(area)) {
        return false;
    }
    /* The position's derivatives along u and v in the triangle's plane. */
    double along_u[3];
    double along_v[3];
    for (uint32_t axis = 0u; axis < 3u; axis += 1u) {
        along_u[axis] = (ab[axis] * dv_c - ac[axis] * dv_b) / area;
        along_v[axis] = (ac[axis] * du_b - ab[axis] * du_c) / area;
    }
    const double into_normal = along_u[0] * normal[0] + along_u[1] * normal[1] + along_u[2] * normal[2];
    double direction[3];
    double length_squared = 0.0;
    for (uint32_t axis = 0u; axis < 3u; axis += 1u) {
        direction[axis] = along_u[axis] - normal[axis] * into_normal;
        length_squared += direction[axis] * direction[axis];
    }
    const double length = sqrt(length_squared);
    if (!(length > 0.0) || !isfinite(length)) {
        return false;
    }
    for (uint32_t axis = 0u; axis < 3u; axis += 1u) {
        direction[axis] /= length;
    }
    const double bitangent[3] = {
        normal[1] * direction[2] - normal[2] * direction[1],
        normal[2] * direction[0] - normal[0] * direction[2],
        normal[0] * direction[1] - normal[1] * direction[0]
    };
    const double up_v = bitangent[0] * along_v[0] + bitangent[1] * along_v[1] + bitangent[2] * along_v[2];
    for (uint32_t axis = 0u; axis < 3u; axis += 1u) {
        tangent[axis] = (float) direction[axis] + 0.0f;
    }
    tangent[3] = up_v > 0.0 ? -1.0f : 1.0f;
    return true;
}

/* (0.30.0) A flat normal's tangent where its uvs give none (btbh_gpu_model_uv_tangent) or the primitive has no
   TEXCOORD_0: the loader's default tangent (+x, w 1) at right angles to the normal (+z instead where the normal lies
   within about 26 degrees of the x axis), as a primitive with NORMAL and without TANGENT keeps +x. */
static void btbh_gpu_model_flat_tangent(const float normal[3], float tangent[4]) {
    const bool along_x = fabsf(normal[0]) >= 0.9f;
    const float axis[3] = {along_x ? 0.0f : 1.0f, 0.0f, along_x ? 1.0f : 0.0f};
    const float along = normal[0] * axis[0] + normal[1] * axis[1] + normal[2] * axis[2];
    float length_squared = 0.0f;
    for (uint32_t index = 0u; index < 3u; index += 1u) {
        tangent[index] = axis[index] - normal[index] * along;
        length_squared += tangent[index] * tangent[index];
    }
    const float length = sqrtf(length_squared);
    for (uint32_t index = 0u; index < 3u; index += 1u) {
        tangent[index] /= length;
    }
    tangent[3] = 1.0f;
}

/* (0.30.0) Flat normals for a primitive without NORMAL. `vertices` holds each triangle's three corners in a row,
   `corner_count` of them (a last one or two left over keep the default), baked as the loop in
   btbh_gpu_model_decode_vertices bakes them; corner c came from the file's vertex sources[c] (sources NULL: c), whose
   position in the file's space `file_positions` holds, and its uv `file_uvs` (NULL without TEXCOORD_0). In the file's
   order, before any reversal: each triangle's normal (btbh_gpu_model_flat_normal) goes through `normal_matrix` as a
   file's NORMAL does, its tangent (btbh_gpu_model_uv_tangent, else btbh_gpu_model_flat_tangent) through `transform` as
   a file's TANGENT does, so they are outward for the renderer's clockwise front and at right angles. A triangle
   without area (or with a corner not finite) keeps the loop's default: (0, 1, 0) and +x through the same. */
static void btbh_gpu_model_set_flat_normals(
    BTBHGPUModelVertex *vertices,
    uint32_t corner_count,
    const uint32_t *sources,
    const float *file_positions,
    const float *file_uvs,
    const float normal_matrix[9],
    const float transform[16]
) {
    for (uint32_t first = 0u; first + 2u < corner_count; first += 3u) {
        const float *corners[3];
        const float *uvs[3];
        for (uint32_t corner = 0u; corner < 3u; corner += 1u) {
            const uint32_t source = sources != NULL ? sources[first + corner] : first + corner;
            corners[corner] = &file_positions[(size_t) source * 3u];
            uvs[corner] = file_uvs != NULL ? &file_uvs[(size_t) source * 2u] : NULL;
        }
        float normal[3];
        if (!btbh_gpu_model_flat_normal(corners[0], corners[1], corners[2], normal)) {
            continue;
        }
        float tangent[4];
        if (file_uvs == NULL || !btbh_gpu_model_uv_tangent(corners, uvs, normal, tangent)) {
            btbh_gpu_model_flat_tangent(normal, tangent);
        }
        btbh_gpu_model_transform_direction(normal, normal_matrix);
        btbh_gpu_model_transform_tangent(tangent, transform);
        for (uint32_t corner = 0u; corner < 3u; corner += 1u) {
            memcpy(vertices[first + corner].normal, normal, sizeof(normal));
            memcpy(vertices[first + corner].tangent, tangent, sizeof(tangent));
        }
    }
}

/* (Since 0.37.0) A primitive's vertices unpacked (btbh_gpu_model_unpack_vertices), before their upload: load_ex uploads
   them at once (btbh_gpu_model_decode_vertices), a prepared model keeps them for its create. */
typedef struct BTBHGPUModelUnpacked {
    BTBHGPUModelVertex *vertices;  /* the file's vertices, baked (the joint boxes are theirs) */
    BTBHGPUModelVertex *drawn;     /* the vertices drawn: `vertices`, or a vertex a corner (flat normals) */
    uint32_t vertex_count;
    uint32_t drawn_count;
} BTBHGPUModelUnpacked;

static void btbh_gpu_model_unpacked_free(BTBHGPUModelUnpacked *unpacked) {
    if (unpacked->drawn != unpacked->vertices) {
        free(unpacked->drawn);
    }
    free(unpacked->vertices);
    memset(unpacked, 0, sizeof(*unpacked));
}

/* The primitive's vertices, baked with `world_transform`, into `unpacked` (the caller's to free), the bounds
   `minimum` and `maximum` grown by them. `indices` and `index_count` hold its indices (btbh_gpu_model_read_indices;
   NULL and 0 without). A primitive without NORMAL takes flat normals (0.30.0, see btbh_gpu_model_flat_normal): an
   index-less one in place (its triangles have three vertices each already); an indexed one is expanded, one vertex a
   corner in its indices' order, each with its source vertex's uv, colour, joints and weights, and its indices are
   replaced by 0, 1, 2, ... (freed and set here; the caller still owns them). Its bounds and joint boxes are its source
   vertices', as for any primitive. `mesh` and `primitive_index` name it in an error. False, with nothing in
   `unpacked`, when it can't be unpacked. (Before 0.37.0 the start of btbh_gpu_model_decode_vertices, which uploads.) */
static bool btbh_gpu_model_unpack_vertices(
    float minimum[3],
    float maximum[3],
    const cgltf_data *data,
    const cgltf_mesh *mesh,
    cgltf_size primitive_index,
    const float world_transform[16],
    bool reverse,
    uint32_t **indices,
    uint32_t *index_count,
    BTBHGPUModelUnpacked *unpacked
) {
    memset(unpacked, 0, sizeof(*unpacked));
    const cgltf_primitive *primitive = &mesh->primitives[primitive_index];
    const cgltf_accessor *positions = btbh_gpu_model_attribute(
        primitive,
        cgltf_attribute_type_position,
        0
    );
    if (
        positions == NULL ||
        positions->count == 0 ||
        positions->count > UINT32_MAX ||
        positions->count >
            (cgltf_size) (UINT32_MAX / sizeof(BTBHGPUModelVertex))
    ) {
        return false;
    }

    const uint32_t vertex_count = (uint32_t) positions->count;
    BTBHGPUModelVertex *vertices = calloc(
        vertex_count,
        sizeof(*vertices)
    );
    if (vertices == NULL) {
        return false;
    }

    const cgltf_accessor *accessors[7] = {
        positions,
        btbh_gpu_model_attribute(
            primitive,
            cgltf_attribute_type_normal,
            0
        ),
        btbh_gpu_model_attribute(
            primitive,
            cgltf_attribute_type_texcoord,
            0
        ),
        btbh_gpu_model_attribute(
            primitive,
            cgltf_attribute_type_tangent,
            0
        ),
        btbh_gpu_model_attribute(
            primitive,
            cgltf_attribute_type_color,
            0
        ),
        btbh_gpu_model_attribute(
            primitive,
            cgltf_attribute_type_joints,
            0
        ),
        btbh_gpu_model_attribute(
            primitive,
            cgltf_attribute_type_weights,
            0
        )
    };
    /* (0.30.0) Without NORMAL: flat normals, and the file's TANGENT ignored (glTF's rule, at
       btbh_gpu_model_flat_normal). */
    const bool flat = accessors[1] == NULL;
    if (flat) {
        accessors[3] = NULL;
    }
    BTBHGPUFloatAttribute attributes[7] = {0};
    bool valid = true;
    for (uint32_t index = 0; valid && index < 7u; index += 1u) {
        valid = btbh_gpu_model_unpack_attribute(
            accessors[index],
            vertex_count,
            &attributes[index]
        );
    }
    if (!valid || attributes[0].component_count != 3u) {
        for (uint32_t index = 0; index < 7u; index += 1u) {
            btbh_gpu_model_release_attribute(&attributes[index]);
        }
        free(vertices);
        return false;
    }

    float normal_matrix[9];
    btbh_gpu_model_normal_matrix(world_transform, normal_matrix);
    for (uint32_t index = 0; index < vertex_count; index += 1u) {
        BTBHGPUModelVertex *vertex = &vertices[index];
        vertex->normal[1] = 1.0f;
        vertex->tangent[0] = 1.0f;
        vertex->tangent[3] = 1.0f;
        vertex->color[0] = 1.0f;
        vertex->color[1] = 1.0f;
        vertex->color[2] = 1.0f;
        vertex->color[3] = 1.0f;
        vertex->weights[0] = 1.0f;
        btbh_gpu_model_copy_attribute(
            &attributes[0], index, vertex->position, 3
        );
        btbh_gpu_model_copy_attribute(
            &attributes[1], index, vertex->normal, 3
        );
        btbh_gpu_model_copy_attribute(
            &attributes[2], index, vertex->texture_coordinate, 2
        );
        btbh_gpu_model_copy_attribute(
            &attributes[3], index, vertex->tangent, 4
        );
        btbh_gpu_model_copy_attribute(
            &attributes[4], index, vertex->color, 4
        );
        btbh_gpu_model_copy_attribute(
            &attributes[5], index, vertex->joints, 4
        );
        btbh_gpu_model_copy_attribute(
            &attributes[6], index, vertex->weights, 4
        );
        btbh_gpu_model_pack_gltf_bone_weights(
            vertex->joints,
            vertex->weights
        );
        btbh_gpu_model_transform_position(
            vertex->position,
            world_transform
        );
        btbh_gpu_model_transform_direction(
            vertex->normal,
            normal_matrix
        );
        btbh_gpu_model_transform_tangent(
            vertex->tangent,
            world_transform
        );
        btbh_gpu_model_include_position(minimum, maximum, vertex->position);
    }
    /* (0.30.0) The vertices drawn: `vertices` itself, or for an indexed primitive without NORMAL a vertex a corner. */
    BTBHGPUModelVertex *drawn = vertices;
    uint32_t drawn_count = vertex_count;
    /* (A TEXCOORD_0 of two components: its uvs give the flat tangents.) */
    const float *file_uvs = attributes[2].component_count == 2u ? attributes[2].values : NULL;
    if (flat && *indices != NULL) {
        const uint32_t corner_count = *index_count;
        const uint32_t corner_limit = UINT32_MAX / (uint32_t) sizeof(BTBHGPUModelVertex);
        uint32_t *sequence = NULL;
        drawn = NULL;
        if (corner_count <= corner_limit) {
            drawn = malloc((size_t) corner_count * sizeof(*drawn));
            sequence = malloc((size_t) corner_count * sizeof(*sequence));
        }
        if (drawn == NULL || sequence == NULL) {
            const unsigned mesh_number = (unsigned) (mesh - data->meshes);
            const char *name = mesh->name != NULL ? mesh->name : "";
            if (corner_count > corner_limit) {
                SDL_SetError("glTF mesh %u \"%s\" primitive %u has no NORMAL and %u corners: its flat normals want a "
                    "vertex a corner, more than %u", mesh_number, name, (unsigned) primitive_index,
                    (unsigned) corner_count, (unsigned) corner_limit);
            } else {
                SDL_SetError("glTF mesh %u \"%s\" primitive %u has no NORMAL: no memory for its flat normals' %u "
                    "vertices", mesh_number, name, (unsigned) primitive_index, (unsigned) corner_count);
            }
            free(drawn);
            free(sequence);
            for (uint32_t index = 0; index < 7u; index += 1u) {
                btbh_gpu_model_release_attribute(&attributes[index]);
            }
            free(vertices);
            return false;
        }
        for (uint32_t corner = 0u; corner < corner_count; corner += 1u) {
            drawn[corner] = vertices[(*indices)[corner]];
            sequence[corner] = corner;
        }
        btbh_gpu_model_set_flat_normals(drawn, corner_count, *indices, attributes[0].values, file_uvs, normal_matrix,
            world_transform);
        free(*indices);
        *indices = sequence;
        drawn_count = corner_count;
    } else if (flat) {
        btbh_gpu_model_set_flat_normals(vertices, vertex_count, NULL, attributes[0].values, file_uvs, normal_matrix,
            world_transform);
    }
    for (uint32_t index = 0; index < 7u; index += 1u) {
        btbh_gpu_model_release_attribute(&attributes[index]);
    }
    /* A primitive without indices draws its vertices in order: its triangles are reversed here, as
       btbh_gpu_model_decode_indices reverses an indexed one's (see there). */
    if (reverse && primitive->indices == NULL) {
        for (uint32_t first = 0u; first + 2u < drawn_count; first += 3u) {
            const BTBHGPUModelVertex corner = drawn[first + 1u];
            drawn[first + 1u] = drawn[first + 2u];
            drawn[first + 2u] = corner;
        }
    }
    unpacked->vertices = vertices;
    unpacked->drawn = drawn;
    unpacked->vertex_count = vertex_count;
    unpacked->drawn_count = drawn_count;
    return true;
}

/* The drawn vertices' positions and the joint boxes (btbh_gpu_model_store_joint_bounds) of unpacked vertices into
   `destination`, with its vertex count: what load_ex keeps of them after their upload. False, with none, when the
   positions can't be allocated. */
static bool btbh_gpu_model_keep_vertices(
    const BTBHGPUModelUnpacked *unpacked,
    BTBHGPUModelPrimitive *destination
) {
    const uint32_t drawn_count = unpacked->drawn_count;
    destination->positions = malloc(
        drawn_count * 3u * (uint32_t) sizeof(float)
    );
    if (destination->positions == NULL) {
        return false;
    }
    for (uint32_t index = 0u; index < drawn_count; index += 1u) {
        memcpy(
            &destination->positions[index * 3u],
            unpacked->drawn[index].position,
            3u * sizeof(float)
        );
    }
    btbh_gpu_model_store_joint_bounds(destination, unpacked->vertices, unpacked->vertex_count);
    destination->vertex_count = drawn_count;
    return true;
}

/* load_ex's primitive vertices: unpacked (btbh_gpu_model_unpack_vertices, the model's bounds grown), uploaded into the
   window's vertex arena, then kept (btbh_gpu_model_keep_vertices), in that order (before 0.37.0 one function). */
static bool btbh_gpu_model_decode_vertices(
    BTBHGPUModel *model,
    const cgltf_data *data,
    const cgltf_mesh *mesh,
    cgltf_size primitive_index,
    const float world_transform[16],
    bool reverse,
    uint32_t **indices,
    uint32_t *index_count,
    BTBHGPUModelPrimitive *destination
) {
    BTBHGPUModelUnpacked unpacked;
    if (!btbh_gpu_model_unpack_vertices(model->minimum, model->maximum, data, mesh, primitive_index, world_transform,
            reverse, indices, index_count, &unpacked)) {
        return false;
    }
    const bool kept =
        btbh_gpu_model_upload_vertices(
            model,
            destination,
            unpacked.drawn,
            unpacked.drawn_count * (uint32_t) sizeof(BTBHGPUModelVertex)
        ) &&
        btbh_gpu_model_keep_vertices(&unpacked, destination);
    btbh_gpu_model_unpacked_free(&unpacked);
    return kept;
}

/* (0.28.0) The renderer's front faces wind clockwise round their outward normal (the model pipelines'
   SDL_GPU_FRONTFACE_CLOCKWISE; custom meshes and the Assimp path's triangles are made so), a glTF's counter-clockwise
   (under a node whose global transform's determinant is positive). Before 0.28.0 the glTF path kept glTF's order, so
   under BTBH_GPU_SCENE_CULL_BACK every glTF primitive, skinned or not, showed its inside. `reverse` swaps each
   triangle's second and third corners, on the GPU and in the copy btbh_gpu_model_mesh_copy_indices gives: it is set
   for every primitive except an unskinned one whose baked transform mirrors (a negative determinant), which the bake
   has already turned clockwise. `indices` (btbh_gpu_model_read_indices', or 0, 1, 2, ... for a primitive without
   NORMAL: btbh_gpu_model_decode_vertices) become destination->indices on success; the caller frees them otherwise. */
static void btbh_gpu_model_reverse_indices(
    uint32_t *indices,
    uint32_t index_count,
    bool reverse
) {
    if (indices == NULL || !reverse) {
        return;
    }
    for (uint32_t first = 0u; first + 2u < index_count; first += 3u) {
        const uint32_t corner = indices[first + 1u];
        indices[first + 1u] = indices[first + 2u];
        indices[first + 2u] = corner;
    }
}

/* (Since 0.37.0 the reversal, btbh_gpu_model_reverse_indices, is a function of its own: a prepared model reverses its
   indices off the device thread, and its create uploads them.) */
static bool btbh_gpu_model_decode_indices(
    BTBHGPUModel *model,
    uint32_t *indices,
    uint32_t index_count,
    bool reverse,
    BTBHGPUModelPrimitive *destination
) {
    if (indices == NULL) {
        return true;
    }
    btbh_gpu_model_reverse_indices(indices, index_count, reverse);
    if (!btbh_gpu_model_upload_indices(
            model,
            destination,
            indices,
            index_count * (uint32_t) sizeof(uint32_t)
        )) {
        return false;
    }
    destination->indices = indices;
    destination->index_count = index_count;
    return true;
}

/* A primitive's indices (NULL and 0 without), after a sparse accessor's fixup, each below its POSITION count. False,
   with none, when they can't be read or one is out of range. */
static bool btbh_gpu_model_read_indices(
    const cgltf_primitive *primitive,
    uint32_t **indices_out,
    uint32_t *index_count_out
) {
    *indices_out = NULL;
    *index_count_out = 0u;
    if (primitive->indices == NULL) {
        return true;
    }
    const cgltf_accessor *positions = btbh_gpu_model_attribute(
        primitive,
        cgltf_attribute_type_position,
        0
    );
    if (
        positions == NULL ||
        primitive->indices->count == 0 ||
        primitive->indices->count > UINT32_MAX ||
        primitive->indices->count >
            (cgltf_size) (UINT32_MAX / sizeof(uint32_t))
    ) {
        return false;
    }
    const uint32_t index_count = (uint32_t) primitive->indices->count;
    const uint32_t index_size =
        index_count * (uint32_t) sizeof(uint32_t);
    uint32_t *indices = malloc(index_size);
    if (indices == NULL) {
        return false;
    }
    const cgltf_accessor *accessor = primitive->indices;
    bool valid = true;
    if (accessor->buffer_view == NULL) {
        memset(indices, 0, index_size);
    } else {
        cgltf_accessor base_accessor = *accessor;
        base_accessor.is_sparse = 0;
        valid = cgltf_accessor_unpack_indices(
            &base_accessor,
            indices,
            sizeof(uint32_t),
            index_count
        ) == index_count;
    }
    if (valid && accessor->is_sparse) {
        const cgltf_accessor_sparse *sparse = &accessor->sparse;
        const uint8_t *sparse_indices =
            cgltf_buffer_view_data(sparse->indices_buffer_view);
        const uint8_t *sparse_values =
            cgltf_buffer_view_data(sparse->values_buffer_view);
        const cgltf_size sparse_index_stride =
            cgltf_component_size(sparse->indices_component_type);
        const cgltf_size sparse_value_stride =
            cgltf_component_size(accessor->component_type);
        valid =
            sparse_indices != NULL &&
            sparse_values != NULL &&
            sparse_index_stride > 0 &&
            sparse_value_stride > 0;
        if (valid) {
            sparse_indices += sparse->indices_byte_offset;
            sparse_values += sparse->values_byte_offset;
        }
        for (
            cgltf_size sparse_index = 0;
            valid && sparse_index < sparse->count;
            sparse_index += 1
        ) {
            const cgltf_size destination_index =
                cgltf_component_read_index(
                    sparse_indices,
                    sparse->indices_component_type
                );
            const cgltf_size value = cgltf_component_read_index(
                sparse_values,
                accessor->component_type
            );
            if (
                destination_index >= index_count ||
                value > UINT32_MAX
            ) {
                valid = false;
                break;
            }
            indices[destination_index] = (uint32_t) value;
            sparse_indices += sparse_index_stride;
            sparse_values += sparse_value_stride;
        }
    }
    for (
        uint32_t index = 0;
        valid && index < index_count;
        index += 1u
    ) {
        valid = indices[index] < positions->count;
    }
    if (!valid) {
        free(indices);
        return false;
    }
    *indices_out = indices;
    *index_count_out = index_count;
    return true;
}

static uint32_t btbh_gpu_model_primitive_count(
    const cgltf_data *data
) {
    uint32_t count = 0;
    for (
        cgltf_size node_index = 0;
        node_index < data->nodes_count;
        node_index += 1
    ) {
        const cgltf_mesh *mesh = data->nodes[node_index].mesh;
        if (mesh == NULL) {
            continue;
        }
        for (
            cgltf_size primitive_index = 0;
            primitive_index < mesh->primitives_count;
            primitive_index += 1
        ) {
            const cgltf_primitive *primitive =
                &mesh->primitives[primitive_index];
            if (
                primitive->type == cgltf_primitive_type_triangles &&
                btbh_gpu_model_attribute(
                    primitive,
                    cgltf_attribute_type_position,
                    0
                ) != NULL &&
                count < UINT32_MAX
            ) {
                count += 1u;
            }
        }
    }
    return count;
}

/* (Since 0.37.0 shared by load_ex and the prepare) A primitive the model draws: triangles with a POSITION, the ones
   btbh_gpu_model_primitive_count counts. */
static bool btbh_gpu_model_primitive_drawn(const cgltf_primitive *primitive) {
    return primitive->type == cgltf_primitive_type_triangles &&
        btbh_gpu_model_attribute(primitive, cgltf_attribute_type_position, 0) != NULL;
}

static const float btbh_gpu_model_identity_transform[16] = {
    1.0f, 0.0f, 0.0f, 0.0f,
    0.0f, 1.0f, 0.0f, 0.0f,
    0.0f, 0.0f, 1.0f, 0.0f,
    0.0f, 0.0f, 0.0f, 1.0f
};

/* (Since 0.37.0 shared by load_ex and the prepare) A node's bake: `world_transform` its global transform, and the
   transform its primitives' vertices take, returned. A skinned primitive's vertices aren't baked (its joints place them
   each frame): the identity, reversed. An unskinned one's are baked with the node's global transform: reversed unless
   that mirrors (see btbh_gpu_model_decode_indices). */
static const float *btbh_gpu_model_node_bake(
    const cgltf_node *node,
    float world_transform[16],
    bool *reverse
) {
    cgltf_node_transform_world(node, world_transform);
    const float determinant =
        world_transform[0] * (world_transform[5] * world_transform[10] - world_transform[9] * world_transform[6]) -
        world_transform[4] * (world_transform[1] * world_transform[10] - world_transform[9] * world_transform[2]) +
        world_transform[8] * (world_transform[1] * world_transform[6] - world_transform[5] * world_transform[2]);
    *reverse = node->skin != NULL || !(determinant < 0.0f);
    return node->skin != NULL
        ? btbh_gpu_model_identity_transform
        : world_transform;
}

/* (Since 0.37.0 shared by load_ex and the prepare) A drawn primitive's skin (its node's, -1 without) and material slot
   (its material's index + 1, 0 for the default material). */
static void btbh_gpu_model_primitive_slots(
    const cgltf_data *data,
    const cgltf_node *node,
    const cgltf_primitive *primitive,
    BTBHGPUModelPrimitive *destination
) {
    destination->skin_index = node->skin != NULL
        ? (int32_t)(node->skin - data->skins)
        : -1;
    destination->material_slot = primitive->material != NULL
        ? (int32_t) (
            primitive->material - data->materials + 1
        )
        : 0;
}

#if defined(BTBH_GPU_HAS_ASSIMP)
static uint8_t btbh_gpu_model_assimp_color_channel(float value) {
    const float clamped = fmaxf(0.0f, fminf(1.0f, value));
    return (uint8_t)(clamped * 255.0f);
}

static void btbh_gpu_model_load_assimp_material(
    BTBHGPUModelMaterialInfo *destination,
    const struct aiMaterial *source
) {
    struct aiColor4D color;
    if (
        aiGetMaterialColor(
            source,
            AI_MATKEY_BASE_COLOR,
            &color
        ) == AI_SUCCESS ||
        aiGetMaterialColor(
            source,
            AI_MATKEY_COLOR_DIFFUSE,
            &color
        ) == AI_SUCCESS
    ) {
        destination->albedo_red =
            btbh_gpu_model_assimp_color_channel(color.r);
        destination->albedo_green =
            btbh_gpu_model_assimp_color_channel(color.g);
        destination->albedo_blue =
            btbh_gpu_model_assimp_color_channel(color.b);
        destination->albedo_alpha =
            btbh_gpu_model_assimp_color_channel(color.a);
    }

    float opacity = 1.0f;
    if (
        destination->albedo_alpha == 255u &&
        aiGetMaterialFloat(
            source,
            AI_MATKEY_OPACITY,
            &opacity
        ) == AI_SUCCESS
    ) {
        destination->albedo_alpha =
            btbh_gpu_model_assimp_color_channel(opacity);
    }

    bool has_emission = false;
    if (
        aiGetMaterialColor(
            source,
            AI_MATKEY_COLOR_EMISSIVE,
            &color
        ) == AI_SUCCESS
    ) {
        destination->emission_red =
            btbh_gpu_model_assimp_color_channel(color.r);
        destination->emission_green =
            btbh_gpu_model_assimp_color_channel(color.g);
        destination->emission_blue =
            btbh_gpu_model_assimp_color_channel(color.b);
        has_emission =
            destination->emission_red != 0u ||
            destination->emission_green != 0u ||
            destination->emission_blue != 0u;
    }
    float emission_energy = 0.0f;
    if (
        aiGetMaterialFloat(
            source,
            AI_MATKEY_EMISSIVE_INTENSITY,
            &emission_energy
        ) == AI_SUCCESS
    ) {
        destination->emission_energy = emission_energy;
    } else if (has_emission) {
        destination->emission_energy = 1.0f;
    }

    float roughness = 0.0f;
    if (
        aiGetMaterialFloat(
            source,
            AI_MATKEY_ROUGHNESS_FACTOR,
            &roughness
        ) == AI_SUCCESS
    ) {
        destination->roughness = roughness;
    } else {
        float shininess = 0.0f;
        if (
            aiGetMaterialFloat(
                source,
                AI_MATKEY_SHININESS,
                &shininess
            ) == AI_SUCCESS &&
            shininess > 0.0f
        ) {
            const float normalized =
                fminf(shininess / 1000.0f, 1.0f);
            float derived = 1.0f - sqrtf(normalized);
            float strength = 1.0f;
            if (
                aiGetMaterialFloat(
                    source,
                    AI_MATKEY_SHININESS_STRENGTH,
                    &strength
                ) == AI_SUCCESS
            ) {
                strength = fminf(fmaxf(strength, 0.0f), 1.0f);
                derived +=
                    (1.0f - derived) * (1.0f - strength);
            }
            destination->roughness =
                fminf(fmaxf(derived, 0.0f), 1.0f);
        }
    }

    float metalness = 0.0f;
    if (
        aiGetMaterialFloat(
            source,
            AI_MATKEY_METALLIC_FACTOR,
            &metalness
        ) == AI_SUCCESS
    ) {
        destination->metalness = metalness;
    }
    float normal_scale = 0.0f;
    if (
        aiGetMaterialFloat(
            source,
            AI_MATKEY_BUMPSCALING,
            &normal_scale
        ) == AI_SUCCESS
    ) {
        destination->normal_scale = normal_scale;
    }
    int shading_mode = 0;
    if (
        aiGetMaterialInteger(
            source,
            AI_MATKEY_SHADING_MODEL,
            &shading_mode
        ) == AI_SUCCESS
    ) {
        destination->unlit_enabled =
            shading_mode == aiShadingMode_Unlit ? 1u : 0u;
    }
}

static uint32_t btbh_gpu_model_assimp_primitive_count(
    const struct aiScene *scene
) {
    uint32_t count = 0;
    for (
        unsigned int index = 0;
        index < scene->mNumMeshes;
        index += 1u
    ) {
        const struct aiMesh *mesh = scene->mMeshes[index];
        if (
            mesh != NULL &&
            mesh->mVertices != NULL &&
            mesh->mNumVertices > 0u &&
            mesh->mNumFaces > 0u &&
            (mesh->mPrimitiveTypes & aiPrimitiveType_TRIANGLE) != 0u &&
            count < UINT32_MAX
        ) {
            count += 1u;
        }
    }
    return count;
}

static bool btbh_gpu_model_decode_assimp_vertices(
    BTBHGPUModel *model,
    const struct aiMesh *mesh,
    BTBHGPUModelPrimitive *destination
) {
    if (
        mesh->mNumVertices == 0u ||
        mesh->mNumVertices >
            UINT32_MAX / (uint32_t) sizeof(BTBHGPUModelVertex)
    ) {
        return false;
    }
    const uint32_t vertex_count = (uint32_t) mesh->mNumVertices;
    const uint32_t vertex_size =
        vertex_count * (uint32_t) sizeof(BTBHGPUModelVertex);
    BTBHGPUModelVertex *vertices = calloc(
        vertex_count,
        sizeof(*vertices)
    );
    if (vertices == NULL) {
        return false;
    }

    for (uint32_t index = 0; index < vertex_count; index += 1u) {
        BTBHGPUModelVertex *vertex = &vertices[index];
        const struct aiVector3D *position = &mesh->mVertices[index];
        vertex->position[0] = position->x;
        vertex->position[1] = position->y;
        vertex->position[2] = position->z;
        vertex->normal[1] = 1.0f;
        vertex->tangent[0] = 1.0f;
        vertex->tangent[3] = 1.0f;
        vertex->color[0] = 1.0f;
        vertex->color[1] = 1.0f;
        vertex->color[2] = 1.0f;
        vertex->color[3] = 1.0f;

        if (mesh->mNormals != NULL) {
            vertex->normal[0] = mesh->mNormals[index].x;
            vertex->normal[1] = mesh->mNormals[index].y;
            vertex->normal[2] = mesh->mNormals[index].z;
        }
        if (mesh->mTextureCoords[0] != NULL) {
            vertex->texture_coordinate[0] =
                mesh->mTextureCoords[0][index].x;
            vertex->texture_coordinate[1] =
                mesh->mTextureCoords[0][index].y;
        }
        if (mesh->mTangents != NULL) {
            vertex->tangent[0] = mesh->mTangents[index].x;
            vertex->tangent[1] = mesh->mTangents[index].y;
            vertex->tangent[2] = mesh->mTangents[index].z;
            if (
                mesh->mNormals != NULL &&
                mesh->mBitangents != NULL
            ) {
                const float cross_x =
                    vertex->normal[1] * vertex->tangent[2] -
                    vertex->normal[2] * vertex->tangent[1];
                const float cross_y =
                    vertex->normal[2] * vertex->tangent[0] -
                    vertex->normal[0] * vertex->tangent[2];
                const float cross_z =
                    vertex->normal[0] * vertex->tangent[1] -
                    vertex->normal[1] * vertex->tangent[0];
                const struct aiVector3D *bitangent =
                    &mesh->mBitangents[index];
                const float handedness =
                    cross_x * bitangent->x +
                    cross_y * bitangent->y +
                    cross_z * bitangent->z;
                vertex->tangent[3] =
                    handedness < 0.0f ? -1.0f : 1.0f;
            }
        }
        if (mesh->mColors[0] != NULL) {
            vertex->color[0] = mesh->mColors[0][index].r;
            vertex->color[1] = mesh->mColors[0][index].g;
            vertex->color[2] = mesh->mColors[0][index].b;
            vertex->color[3] = mesh->mColors[0][index].a;
        }
        btbh_gpu_model_include_position(model->minimum, model->maximum, vertex->position);
    }
    if (mesh->mNumBones > UINT8_MAX + 1u) {
        free(vertices);
        return false;
    }
    for (uint32_t bone_index = 0u;
         bone_index < mesh->mNumBones;
         bone_index += 1u) {
        const struct aiBone *bone = mesh->mBones[bone_index];
        if (bone == NULL) {
            continue;
        }
        for (uint32_t weight_index = 0u;
             weight_index < bone->mNumWeights;
             weight_index += 1u) {
            const struct aiVertexWeight *influence =
                &bone->mWeights[weight_index];
            if (influence->mVertexId >= vertex_count) {
                continue;
            }
            (void) btbh_gpu_model_assign_bone_weight(
                vertices[influence->mVertexId].joints,
                vertices[influence->mVertexId].weights,
                bone_index,
                influence->mWeight
            );
        }
    }
    for (uint32_t index = 0u; index < vertex_count; index += 1u) {
        btbh_gpu_model_normalize_bone_weights(
            vertices[index].joints,
            vertices[index].weights
        );
    }

    if (!btbh_gpu_model_upload_vertices(
            model,
            destination,
            vertices,
            vertex_size
        )) {
        free(vertices);
        return false;
    }
    destination->positions = malloc(
        vertex_count * 3u * (uint32_t) sizeof(float)
    );
    if (destination->positions == NULL) {
        free(vertices);
        return false;
    }
    for (uint32_t index = 0u; index < vertex_count; index += 1u) {
        memcpy(
            &destination->positions[index * 3u],
            vertices[index].position,
            3u * sizeof(float)
        );
    }
    btbh_gpu_model_store_joint_bounds(destination, vertices, vertex_count);
    free(vertices);
    destination->vertex_count = vertex_count;
    return true;
}

static bool btbh_gpu_model_decode_assimp_indices(
    BTBHGPUModel *model,
    const struct aiMesh *mesh,
    BTBHGPUModelPrimitive *destination
) {
    if (
        mesh->mNumFaces == 0u ||
        mesh->mNumFaces > UINT32_MAX / 3u ||
        mesh->mNumFaces * 3u >
            UINT32_MAX / (uint32_t) sizeof(uint32_t)
    ) {
        return false;
    }
    const uint32_t index_count = (uint32_t) mesh->mNumFaces * 3u;
    const uint32_t index_size =
        index_count * (uint32_t) sizeof(uint32_t);
    uint32_t *indices = malloc(index_size);
    if (indices == NULL) {
        return false;
    }
    bool valid = true;
    for (
        uint32_t face_index = 0;
        valid && face_index < (uint32_t) mesh->mNumFaces;
        face_index += 1u
    ) {
        const struct aiFace *face = &mesh->mFaces[face_index];
        valid =
            face->mNumIndices == 3u &&
            face->mIndices != NULL;
        for (
            uint32_t corner = 0;
            valid && corner < 3u;
            corner += 1u
        ) {
            const unsigned int source_index = face->mIndices[corner];
            valid = source_index < destination->vertex_count;
            if (valid) {
                const uint32_t destination_corner =
                    corner == 1u ? 2u : (corner == 2u ? 1u : 0u);
                indices[face_index * 3u + destination_corner] =
                    (uint32_t) source_index;
            }
        }
    }
    if (valid) {
        valid = btbh_gpu_model_upload_indices(
            model,
            destination,
            indices,
            index_size
        );
    }
    if (!valid) {
        free(indices);
        return false;
    }
    destination->indices = indices;
    destination->index_count = index_count;
    return true;
}
#endif

/* Both loaders name their models with it (the cost log's per-model lines), so it stands between the assimp blocks:
   inside one, a build without assimp didn't link (before 0.33.0). */
void btbh_gpu_model_set_debug_name(BTBHGPUModel *model, const char *path) {
    if (model == NULL || path == NULL) {
        return;
    }
    const char *start = path;
    int separators = 0;
    for (const char *cursor = path + strlen(path); cursor > path; --cursor) {
        if (cursor[-1] == '/' || cursor[-1] == '\\') {
            separators += 1;
            if (separators == 2) {
                start = cursor;
                break;
            }
        }
    }
    (void)snprintf(model->debug_name, sizeof(model->debug_name), "%s", start);
}

#if defined(BTBH_GPU_HAS_ASSIMP)
static BTBHGPUModel *btbh_gpu_window_model_load_assimp(
    BTBHGPUWindow *window,
    const char *path,
    BTBHGPUModelReport *report
) {
    const unsigned int import_flags =
        aiProcess_Triangulate |
        aiProcess_JoinIdenticalVertices |
        aiProcess_GenUVCoords |
        aiProcess_FlipUVs |
        aiProcess_RemoveRedundantMaterials |
        aiProcess_GenSmoothNormals |
        aiProcess_CalcTangentSpace |
        aiProcess_PreTransformVertices |
        aiProcess_SortByPType |
        aiProcess_ImproveCacheLocality;
    const struct aiScene *scene = aiImportFile(path, import_flags);
    if (scene == NULL) {
        btbh_gpu_model_error(report, aiGetErrorString());
        return NULL;
    }

    const uint32_t primitive_count =
        btbh_gpu_model_assimp_primitive_count(scene);
    if (primitive_count == 0u) {
        aiReleaseImport(scene);
        btbh_gpu_model_error(
            report,
            "Assimp model contains no triangle meshes"
        );
        return NULL;
    }

    BTBHGPUModel *model = calloc(1, sizeof(*model));
    if (model == NULL) {
        aiReleaseImport(scene);
        btbh_gpu_model_error(report, "Could not allocate GPU model resource");
        return NULL;
    }
    btbh_gpu_model_set_debug_name(model, path);
    model->primitives = calloc(
        primitive_count,
        sizeof(*model->primitives)
    );
    if (model->primitives == NULL) {
        aiReleaseImport(scene);
        free(model);
        btbh_gpu_model_error(report, "Could not allocate GPU model meshes");
        return NULL;
    }
    model->owner = window;
    model->next = window->model_head;
    if (window->model_head != NULL) {
        window->model_head->previous = model;
    }
    window->model_head = model;
    model->primitive_count = primitive_count;
    model->material_count = scene->mNumMaterials > 0u
        ? (uint32_t) scene->mNumMaterials
        : 1u;
    model->materials = calloc(
        model->material_count,
        sizeof(*model->materials)
    );
    if (model->materials == NULL) {
        aiReleaseImport(scene);
        btbh_gpu_model_error(
            report,
            "Could not allocate GPU model materials"
        );
        btbh_gpu_model_destroy(model);
        return NULL;
    }
    for (
        uint32_t material_index = 0u;
        material_index < model->material_count;
        material_index += 1u
    ) {
        btbh_gpu_model_material_default(
            &model->materials[material_index]
        );
        if (
            material_index < scene->mNumMaterials &&
            scene->mMaterials[material_index] != NULL
        ) {
            btbh_gpu_model_load_assimp_material(
                &model->materials[material_index],
                scene->mMaterials[material_index]
            );
        }
    }
    for (uint32_t axis = 0; axis < 3u; axis += 1u) {
        model->minimum[axis] = FLT_MAX;
        model->maximum[axis] = -FLT_MAX;
    }

    uint32_t output_index = 0u;
    bool valid = true;
    for (
        unsigned int mesh_index = 0;
        valid && mesh_index < scene->mNumMeshes;
        mesh_index += 1u
    ) {
        const struct aiMesh *mesh = scene->mMeshes[mesh_index];
        if (
            mesh == NULL ||
            mesh->mVertices == NULL ||
        mesh->mNumVertices == 0u ||
        mesh->mNumFaces == 0u ||
        mesh->mFaces == NULL ||
        (mesh->mPrimitiveTypes & aiPrimitiveType_TRIANGLE) == 0u
        ) {
            continue;
        }
        BTBHGPUModelPrimitive *destination =
            &model->primitives[output_index];
        destination->skin_index = -1;
        destination->material_slot =
            mesh->mMaterialIndex < model->material_count
                ? (int32_t) mesh->mMaterialIndex
                : 0;
        valid =
            btbh_gpu_model_decode_assimp_vertices(
                model,
                mesh,
                destination
            ) &&
            btbh_gpu_model_decode_assimp_indices(
                model,
                mesh,
                destination
            );
        output_index += 1u;
    }
    aiReleaseImport(scene);

    if (!valid || output_index != primitive_count) {
        btbh_gpu_model_error(
            report,
            "Could not upload Assimp model meshes"
        );
        btbh_gpu_model_destroy(model);
        return NULL;
    }

    report->result = BTBH_GPU_OK;
    report->minimum_x = model->minimum[0];
    report->minimum_y = model->minimum[1];
    report->minimum_z = model->minimum[2];
    report->maximum_x = model->maximum[0];
    report->maximum_y = model->maximum[1];
    report->maximum_z = model->maximum[2];
    report->mesh_count = model->primitive_count;
    report->material_count = model->material_count;
    return model;
}
#endif

/* (The load log) The time since `since` (0: not timed) into `step`, what `inner` summed meanwhile (counted on its own)
   apart. */
static void btbh_gpu_model_note_apart(
    BTBHGPULoadStep step,
    uint64_t since,
    BTBHGPULoadStep inner,
    uint64_t inner_before
) {
    if (since == 0u) {
        return;
    }
    const uint64_t now = SDL_GetTicksNS();
    const uint64_t inside = btbh_gpu_load_step_total(inner) - inner_before;
    const uint64_t elapsed = now > since ? now - since : 0u;
    btbh_gpu_load_step_ns(step, elapsed > inside ? elapsed - inside : 0u, 0u, 0u, false);
}

/* After a parse that succeeded: cgltf's buffers (resolved against `path`) and validation, each timed (the load log)
   with its file reads apart. */
static cgltf_result btbh_gpu_model_parse_rest(
    const cgltf_options *options,
    const char *path,
    cgltf_data *data
) {
    uint64_t since = btbh_gpu_load_clock();
    const uint64_t reads = btbh_gpu_load_step_total(BTBH_GPU_LOAD_STEP_READ_MODEL);
    cgltf_result result = cgltf_load_buffers(options, data, path);
    btbh_gpu_model_note_apart(BTBH_GPU_LOAD_STEP_BUFFERS, since, BTBH_GPU_LOAD_STEP_READ_MODEL, reads);
    if (result == cgltf_result_success) {
        since = btbh_gpu_load_clock();
        result = cgltf_validate(data);
        btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_VALIDATE, since, 0u, 0u);
    }
    return result;
}

/* cgltf's parse, buffers and validation, each timed (the load log) with its file reads apart. */
static cgltf_result btbh_gpu_model_parse(
    const cgltf_options *options,
    const char *path,
    cgltf_data **data
) {
    const uint64_t since = btbh_gpu_load_clock();
    const uint64_t reads = btbh_gpu_load_step_total(BTBH_GPU_LOAD_STEP_READ_MODEL);
    cgltf_result result = cgltf_parse_file(options, path, data);
    btbh_gpu_model_note_apart(BTBH_GPU_LOAD_STEP_PARSE, since, BTBH_GPU_LOAD_STEP_READ_MODEL, reads);
    if (result == cgltf_result_success) {
        result = btbh_gpu_model_parse_rest(options, path, *data);
    }
    return result;
}

/* (Since 0.37.0, btbh_gpu_model_prepare_memory) The same from the file's bytes: cgltf_parse in place of
   cgltf_parse_file, then the same buffers and validation. A GLB's binary chunk stays in `bytes` (cgltf points into
   them), so they must outlive every read of the data's buffers. */
static cgltf_result btbh_gpu_model_parse_memory(
    const cgltf_options *options,
    const void *bytes,
    size_t byte_count,
    const char *path,
    cgltf_data **data
) {
    const uint64_t since = btbh_gpu_load_clock();
    cgltf_result result = cgltf_parse(options, bytes, (cgltf_size) byte_count, data);
    btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_PARSE, since, 0u, 0u);
    if (result == cgltf_result_success) {
        result = btbh_gpu_model_parse_rest(options, path, *data);
    }
    return result;
}

static BTBHGPUModel *btbh_gpu_window_model_load_ex_body(
    BTBHGPUWindow *window,
    const char *path,
    uint32_t import_flags,
    BTBHGPUModelReport *report
);

/* (Since 0.27.0 a load call of the load log, BTBH_GPU_LOG_LOADS.) */
BTBHGPUModel *btbh_gpu_window_model_load_ex(
    BTBHGPUWindow *window,
    const char *path,
    uint32_t import_flags,
    BTBHGPUModelReport *report
) {
    BTBHGPULoadScope load_scope;
    btbh_gpu_load_scope_begin(&load_scope, BTBH_GPU_LOAD_CALL_MODEL, path);
    btbh_gpu_load_scope_window(&load_scope, window);
    BTBHGPUModel *model = btbh_gpu_window_model_load_ex_body(window, path, import_flags, report);
    btbh_gpu_load_scope_end(&load_scope, model != NULL);
    return model;
}

static BTBHGPUModel *btbh_gpu_window_model_load_ex_body(
    BTBHGPUWindow *window,
    const char *path,
    uint32_t import_flags,
    BTBHGPUModelReport *report
) {
    if (
        window == NULL ||
        window->device == NULL ||
        window->device->gpu == NULL ||
        window->device->shutdown ||
        !window->claimed ||
        path == NULL ||
        report == NULL
    ) {
        return NULL;
    }
    memset(report, 0, sizeof(*report));
    /* (Since 0.37.0's delta review, as the prepare and the create: a failure that sets no SDL error of its own (a
       POSITION that isn't VEC3, an image file that is empty) reports none, never an error the thread held from before
       the call. The model file's read cleared it already when it read anything: SDL_ReadIO clears SDL's error.) */
    SDL_ClearError();

    cgltf_options options = {0};
    options.file.read = btbh_gpu_model_file_read;
    options.file.release = btbh_gpu_model_file_release;
    cgltf_data *data = NULL;
    cgltf_result result = btbh_gpu_model_parse(&options, path, &data);
    if (result != cgltf_result_success || data == NULL) {
        cgltf_free(data);
#if defined(BTBH_GPU_HAS_ASSIMP)
        return btbh_gpu_window_model_load_assimp(
            window,
            path,
            report
        );
#else
        btbh_gpu_model_error(report, "Could not parse glTF model");
        return NULL;
#endif
    }

    if (data->materials_count >= UINT32_MAX) {
        cgltf_free(data);
        btbh_gpu_model_error(report, "glTF material count exceeds GPU limits");
        return NULL;
    }
    const uint32_t primitive_count =
        btbh_gpu_model_primitive_count(data);
    if (primitive_count == 0u) {
        cgltf_free(data);
        btbh_gpu_model_error(
            report,
            "glTF model contains no instantiated triangle meshes"
        );
        return NULL;
    }

    BTBHGPUModel *model = calloc(1, sizeof(*model));
    if (model == NULL) {
        cgltf_free(data);
        btbh_gpu_model_error(report, "Could not allocate GPU model resource");
        return NULL;
    }
    btbh_gpu_model_set_debug_name(model, path);
    model->primitives = calloc(
        primitive_count,
        sizeof(*model->primitives)
    );
    if (model->primitives == NULL) {
        cgltf_free(data);
        free(model);
        btbh_gpu_model_error(report, "Could not allocate GPU model meshes");
        return NULL;
    }
    model->owner = window;
    model->next = window->model_head;
    if (window->model_head != NULL) {
        window->model_head->previous = model;
    }
    window->model_head = model;
    model->primitive_count = primitive_count;
    model->material_count = (uint32_t) data->materials_count + 1u;
    const bool load_material_textures =
        (import_flags & BTBH_GPU_MODEL_IMPORT_IGNORE_MATERIAL_TEXTURES) == 0u;
    const bool share_external_textures =
        (import_flags & BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES) != 0u;
    /* (Since 0.27.0: the images the material loop will read and decode, queued for the decode workers; the loop takes
       their pixels and makes every texture here, as before. NULL with BTBH_GPU_DECODE_THREADS=0. The set ends before
       cgltf_free on every path: its embedded jobs point into cgltf's buffers.) */
    BTBHGPUDecodeSet *decode_set = NULL;
    if (load_material_textures && data->materials_count > 0u) {
        decode_set = btbh_gpu_decode_set_create();
        btbh_gpu_model_decode_queue(decode_set, window, data, path, share_external_textures);
    }
    const bool materials_loaded = btbh_gpu_model_load_gltf_materials(
        model,
        data,
        path,
        load_material_textures,
        share_external_textures,
        decode_set,
        report
    );
    btbh_gpu_decode_set_destroy(decode_set);
    if (!materials_loaded) {
        cgltf_free(data);
        btbh_gpu_model_destroy(model);
        return NULL;
    }
    for (uint32_t axis = 0; axis < 3u; axis += 1u) {
        model->minimum[axis] = FLT_MAX;
        model->maximum[axis] = -FLT_MAX;
    }

    const uint64_t geometry_since = btbh_gpu_load_clock();
    const uint64_t geometry_uploads = btbh_gpu_load_step_total(BTBH_GPU_LOAD_STEP_GEOMETRY_UPLOAD);
    uint32_t output_index = 0u;
    bool valid = true;
    for (
        cgltf_size node_index = 0;
        valid && node_index < data->nodes_count;
        node_index += 1
    ) {
        const cgltf_node *node = &data->nodes[node_index];
        const cgltf_mesh *mesh = node->mesh;
        if (mesh == NULL) {
            continue;
        }
        /* (Its bake: btbh_gpu_model_node_bake.) */
        float world_transform[16];
        bool reverse = false;
        const float *vertex_transform = btbh_gpu_model_node_bake(node, world_transform, &reverse);
        for (
            cgltf_size primitive_index = 0;
            valid && primitive_index < mesh->primitives_count;
            primitive_index += 1
        ) {
            const cgltf_primitive *primitive =
                &mesh->primitives[primitive_index];
            if (!btbh_gpu_model_primitive_drawn(primitive)) {
                continue;
            }
            BTBHGPUModelPrimitive *destination =
                &model->primitives[output_index];
            btbh_gpu_model_primitive_slots(data, node, primitive, destination);
            uint32_t *indices = NULL;
            uint32_t index_count = 0u;
            valid =
                btbh_gpu_model_read_indices(
                    primitive,
                    &indices,
                    &index_count
                ) &&
                btbh_gpu_model_decode_vertices(
                    model,
                    data,
                    mesh,
                    primitive_index,
                    vertex_transform,
                    reverse,
                    &indices,
                    &index_count,
                    destination
                ) &&
                btbh_gpu_model_decode_indices(
                    model,
                    indices,
                    index_count,
                    reverse,
                    destination
                );
            if (destination->indices != indices) {
                free(indices);
            }
            output_index += 1u;
        }
    }
    btbh_gpu_model_note_apart(BTBH_GPU_LOAD_STEP_GEOMETRY_DECODE, geometry_since, BTBH_GPU_LOAD_STEP_GEOMETRY_UPLOAD,
        geometry_uploads);
    cgltf_free(data);

    if (!valid || output_index != primitive_count) {
        btbh_gpu_model_error(report, SDL_GetError());
        btbh_gpu_model_destroy(model);
        return NULL;
    }

    report->result = BTBH_GPU_OK;
    report->minimum_x = model->minimum[0];
    report->minimum_y = model->minimum[1];
    report->minimum_z = model->minimum[2];
    report->maximum_x = model->maximum[0];
    report->maximum_y = model->maximum[1];
    report->maximum_z = model->maximum[2];
    report->mesh_count = model->primitive_count;
    report->material_count = model->material_count;
    return model;
}

BTBHGPUModel *btbh_gpu_window_model_load(
    BTBHGPUWindow *window,
    const char *path,
    BTBHGPUModelReport *report
) {
    return btbh_gpu_window_model_load_ex(window, path, 0u, report);
}

/* ------------------------------------------------------------ A model prepared on any thread (since 0.37.0) */
/* RFC 0025 phase 1 (btbh_gpu.h, btbh_gpu_model_prepare): what btbh_gpu_window_model_load_ex does that needs no window,
   run on any thread into a BTBHGPUModelPrepared with load_ex's code (the parse, btbh_gpu_model_material_factors,
   btbh_gpu_model_texture_source and the share keys, btbh_gpu_model_unpack_vertices and _keep_vertices,
   btbh_gpu_model_reverse_indices, the decode set, btbh_gpu_model_compose_orm_rgba8); its create, on the device thread,
   makes the textures and uploads the primitives with load_ex's calls in load_ex's order. */

/* A material image a prepare decoded: an external file by its resolved path (its exact spelling), an embedded one by
   its bytes (the decode set's keys), decoded once however many slots read it. */
typedef struct BTBHGPUPreparedImage {
    char *path;                  /* resolved (owned); NULL for an embedded image */
    const uint8_t *memory;       /* an embedded image's bytes, in cgltf's buffers: during the prepare only */
    size_t memory_size;
    BTBHGPUDecodeResult result;  /* what its read and decode gave: read_error owned, pixels `pixels` */
    uint8_t *pixels;             /* owned (btbh_gpu_decode_pixels_free); NULL when its decode failed, or freed once
                                    only ORMs read it (they are composed in the prepare) */
    uint32_t single_slots;       /* the single texture slots that make a texture of it */
} BTBHGPUPreparedImage;

/* An ORM a prepare composed, once for every slot with the same pair of images. */
typedef struct BTBHGPUPreparedOrm {
    uint32_t occlusion;          /* the images' index + 1, 0 for none */
    uint32_t metallic_roughness;
    uint8_t *pixels;             /* owned */
    uint32_t width;
    uint32_t height;
} BTBHGPUPreparedOrm;

typedef enum BTBHGPUPreparedSlotKind {
    BTBH_GPU_PREPARED_SLOT_REFUSED = 0,  /* load_ex's message at its turn (SDL's error set again first) */
    BTBH_GPU_PREPARED_SLOT_SINGLE,       /* a texture of an image: its outcome the image's result */
    BTBH_GPU_PREPARED_SLOT_ORM           /* a composed ORM's texture */
} BTBHGPUPreparedSlotKind;

typedef enum BTBHGPUPreparedField {
    BTBH_GPU_PREPARED_FIELD_ALBEDO = 0,
    BTBH_GPU_PREPARED_FIELD_ORM,
    BTBH_GPU_PREPARED_FIELD_NORMAL,
    BTBH_GPU_PREPARED_FIELD_EMISSION
} BTBHGPUPreparedField;

/* A material texture slot that has a texture, in load order (btbh_gpu_model_load_gltf_materials'; a slot without one
   makes nothing and isn't kept). */
typedef struct BTBHGPUPreparedSlot {
    uint32_t material;           /* the materials' index: the glTF material's + 1 */
    BTBHGPUPreparedField field;
    BTBHGPUPreparedSlotKind kind;
    SDL_GPUTextureFormat format;
    bool share_asked;            /* the window's share cache is asked first, by these keys (owned) */
    char *share_path;
    char *share_second_path;
    bool embedded;               /* a single texture of an embedded image (never shared) */
    uint32_t image;              /* SINGLE: the images' index */
    uint32_t orm;                /* ORM: the ORMs' index */
    char *message;               /* REFUSED (owned) */
    char *error;                 /* REFUSED: SDL's error to set first, or NULL (owned) */
    /* (An ORM's sources until the images are decoded: the images' index + 1, 0 for none; a refusal of its
       metallic-roughness alone waits for its occlusion's outcome, as load_ex meets them.) */
    uint32_t occlusion_image;
    uint32_t metallic_roughness_image;
    const char *metallic_roughness_refusal;
} BTBHGPUPreparedSlot;

typedef struct BTBHGPUPreparedPrimitive {
    BTBHGPUModelPrimitive kept;    /* what the model keeps of it (its GPU half unset) */
    BTBHGPUModelVertex *vertices;  /* its drawn vertices, which the create uploads (owned) */
} BTBHGPUPreparedPrimitive;

struct BTBHGPUModelPrepared {
    char *path;
    uint32_t import_flags;
    bool spent;                  /* a create made a model of it */
    BTBHGPUPreparedPrimitive *primitives;
    uint32_t primitive_count;
    BTBHGPUModelMaterialInfo *materials;  /* the factors (textures NULL) */
    uint32_t material_count;
    float minimum[3];
    float maximum[3];
    BTBHGPUPreparedSlot *slots;
    uint32_t slot_count;
    uint32_t slot_capacity;
    BTBHGPUPreparedImage *images;
    uint32_t image_count;
    uint32_t image_capacity;
    BTBHGPUPreparedOrm *orms;
    uint32_t orm_count;
    uint32_t orm_capacity;
    /* (Since 0.40.0, RFC 0034) What the create places in the arenas, kept at the create for a spent model (the kept
       arrays move into the model). */
    bool geometry_summed;
    uint64_t geometry_vertex_bytes;
    uint64_t geometry_index_bytes;
    uint64_t geometry_largest_range_bytes;
};

static void btbh_gpu_model_refuse(
    BTBHGPUModelReport *report,
    const char *message
) {
    report->result = BTBH_GPU_INVALID_ARGUMENT;
    (void) snprintf(report->message, sizeof(report->message), "%s", message);
}

static char *btbh_gpu_model_string_copy(const char *text) {
    if (text == NULL) {
        return NULL;
    }
    const size_t length = strlen(text);
    char *copy = malloc(length + 1u);
    if (copy != NULL) {
        (void)memcpy(copy, text, length + 1u);
    }
    return copy;
}

/* `items` grown to room for one more (at `*capacity`, doubled from 8): the new array, or NULL with `items` left. */
static void *btbh_gpu_model_grown(void *items, uint32_t *capacity, size_t item_size) {
    const uint32_t grown = *capacity == 0u ? 8u : *capacity * 2u;
    if (grown <= *capacity || (size_t)grown > SIZE_MAX / item_size) {
        return NULL;
    }
    void *larger = realloc(items, (size_t)grown * item_size);
    if (larger != NULL) {
        *capacity = grown;
    }
    return larger;
}

/* A source's image (the images' index), added the first time and then queued on the decode set; UINT32_MAX when it
   can't be (no memory). Takes `path` (resolved, owned; NULL for embedded bytes) either way. */
static uint32_t btbh_gpu_model_prepared_image(
    BTBHGPUModelPrepared *prepared,
    BTBHGPUDecodeSet *set,
    char *path,
    const uint8_t *memory,
    size_t memory_size
) {
    for (uint32_t index = 0u; index < prepared->image_count; index += 1u) {
        const BTBHGPUPreparedImage *image = &prepared->images[index];
        if (path != NULL
                ? image->path != NULL && strcmp(image->path, path) == 0
                : image->path == NULL && image->memory == memory && image->memory_size == memory_size) {
            free(path);
            return index;
        }
    }
    if (prepared->image_count == prepared->image_capacity) {
        BTBHGPUPreparedImage *grown =
            btbh_gpu_model_grown(prepared->images, &prepared->image_capacity, sizeof(*grown));
        if (grown == NULL) {
            free(path);
            return UINT32_MAX;
        }
        prepared->images = grown;
    }
    BTBHGPUPreparedImage *image = &prepared->images[prepared->image_count];
    memset(image, 0, sizeof(*image));
    image->path = path;
    image->memory = path == NULL ? memory : NULL;
    image->memory_size = path == NULL ? memory_size : 0u;
    /* (Not queued, no set or no memory: decoded on the preparing thread, btbh_gpu_decode_here.) */
    if (path != NULL) {
        (void)btbh_gpu_decode_set_add_file(set, path);
    } else {
        (void)btbh_gpu_decode_set_add_memory(set, memory, memory_size);
    }
    return prepared->image_count++;
}

/* A new slot, zeroed but for these; NULL without memory. */
static BTBHGPUPreparedSlot *btbh_gpu_model_prepared_slot(
    BTBHGPUModelPrepared *prepared,
    uint32_t material,
    BTBHGPUPreparedField field,
    SDL_GPUTextureFormat format
) {
    if (prepared->slot_count == prepared->slot_capacity) {
        BTBHGPUPreparedSlot *grown = btbh_gpu_model_grown(prepared->slots, &prepared->slot_capacity, sizeof(*grown));
        if (grown == NULL) {
            return NULL;
        }
        prepared->slots = grown;
    }
    BTBHGPUPreparedSlot *slot = &prepared->slots[prepared->slot_count++];
    memset(slot, 0, sizeof(*slot));
    slot->material = material;
    slot->field = field;
    slot->format = format;
    return slot;
}

/* A single texture's slot (albedo, normal, emission) as btbh_gpu_model_load_texture finds it: its refusal, or its
   image with its share key. False without memory. */
static bool btbh_gpu_model_prepare_single(
    BTBHGPUModelPrepared *prepared,
    BTBHGPUDecodeSet *set,
    uint32_t material,
    BTBHGPUPreparedField field,
    const cgltf_texture_view *view,
    const char *model_path,
    SDL_GPUTextureFormat format,
    bool share
) {
    BTBHGPUModelSource source;
    btbh_gpu_model_texture_source(view, model_path, false, &source);
    if (source.kind == BTBH_GPU_MODEL_SOURCE_NONE) {
        return true;
    }
    BTBHGPUPreparedSlot *slot = btbh_gpu_model_prepared_slot(prepared, material, field, format);
    if (slot == NULL) {
        free(source.path);
        return false;
    }
    if (source.kind == BTBH_GPU_MODEL_SOURCE_REFUSED) {
        slot->kind = BTBH_GPU_PREPARED_SLOT_REFUSED;
        slot->message = btbh_gpu_model_string_copy(source.message);
        return slot->message != NULL;
    }
    slot->kind = BTBH_GPU_PREPARED_SLOT_SINGLE;
    if (source.kind == BTBH_GPU_MODEL_SOURCE_EXTERNAL) {
        /* (load_texture's key: the normalised path; none, unshared, without memory for it.) */
        slot->share_path = share ? btbh_gpu_model_texture_share_key(source.path) : NULL;
        slot->share_asked = slot->share_path != NULL;
        slot->image = btbh_gpu_model_prepared_image(prepared, set, source.path, NULL, 0u);
    } else {
        slot->embedded = true;
        slot->image = btbh_gpu_model_prepared_image(prepared, set, NULL, source.bytes, source.size);
    }
    if (slot->image == UINT32_MAX) {
        return false;
    }
    prepared->images[slot->image].single_slots += 1u;
    return true;
}

/* An ORM slot as btbh_gpu_model_load_orm_texture finds it: its share keys, its occlusion's refusal, or its sources
   (one image as both is one source). False without memory. */
static bool btbh_gpu_model_prepare_orm(
    BTBHGPUModelPrepared *prepared,
    BTBHGPUDecodeSet *set,
    uint32_t material,
    const cgltf_texture_view *occlusion_view,
    const cgltf_texture_view *metallic_roughness_view,
    const char *model_path,
    bool share
) {
    if ((occlusion_view == NULL || occlusion_view->texture == NULL) &&
        (metallic_roughness_view == NULL || metallic_roughness_view->texture == NULL)) {
        return true;
    }
    BTBHGPUPreparedSlot *slot = btbh_gpu_model_prepared_slot(prepared, material, BTBH_GPU_PREPARED_FIELD_ORM,
        SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM);
    if (slot == NULL) {
        return false;
    }
    char *occlusion_key = NULL;
    char *metallic_roughness_key = NULL;
    slot->share_asked = share &&
        btbh_gpu_model_orm_share_key(occlusion_view, model_path, &occlusion_key) &&
        btbh_gpu_model_orm_share_key(metallic_roughness_view, model_path, &metallic_roughness_key);
    if (slot->share_asked) {
        slot->share_path = occlusion_key;
        slot->share_second_path = metallic_roughness_key;
    } else {
        free(metallic_roughness_key);
        free(occlusion_key);
    }
    BTBHGPUModelSource occlusion;
    btbh_gpu_model_texture_source(occlusion_view, model_path, true, &occlusion);
    if (occlusion.kind == BTBH_GPU_MODEL_SOURCE_REFUSED) {
        slot->kind = BTBH_GPU_PREPARED_SLOT_REFUSED;
        slot->message = btbh_gpu_model_string_copy(occlusion.message);
        return slot->message != NULL;
    }
    slot->kind = BTBH_GPU_PREPARED_SLOT_ORM;
    if (occlusion.kind != BTBH_GPU_MODEL_SOURCE_NONE) {
        const uint32_t image = btbh_gpu_model_prepared_image(prepared, set, occlusion.path, occlusion.bytes,
            occlusion.size);
        if (image == UINT32_MAX) {
            return false;
        }
        slot->occlusion_image = image + 1u;
        if (btbh_gpu_model_same_image(occlusion_view, metallic_roughness_view, model_path)) {
            slot->metallic_roughness_image = slot->occlusion_image;
            return true;
        }
    }
    BTBHGPUModelSource metallic_roughness;
    btbh_gpu_model_texture_source(metallic_roughness_view, model_path, true, &metallic_roughness);
    if (metallic_roughness.kind == BTBH_GPU_MODEL_SOURCE_REFUSED) {
        slot->metallic_roughness_refusal = metallic_roughness.message;
    } else if (metallic_roughness.kind != BTBH_GPU_MODEL_SOURCE_NONE) {
        const uint32_t image = btbh_gpu_model_prepared_image(prepared, set, metallic_roughness.path,
            metallic_roughness.bytes, metallic_roughness.size);
        if (image == UINT32_MAX) {
            return false;
        }
        slot->metallic_roughness_image = image + 1u;
    }
    return true;
}

/* Every material texture slot in load order (btbh_gpu_model_load_gltf_materials': per material the albedo with PBR
   metallic-roughness, the ORM, the normal, the emission), each image to decode queued once. False without memory. */
static bool btbh_gpu_model_prepare_slots(
    BTBHGPUModelPrepared *prepared,
    const cgltf_data *data,
    const char *model_path,
    bool share,
    BTBHGPUDecodeSet *set
) {
    for (cgltf_size index = 0u; index < data->materials_count; index += 1u) {
        const cgltf_material *source = &data->materials[index];
        const uint32_t material = (uint32_t)index + 1u;
        if (source->has_pbr_metallic_roughness &&
            !btbh_gpu_model_prepare_single(prepared, set, material, BTBH_GPU_PREPARED_FIELD_ALBEDO,
                &source->pbr_metallic_roughness.base_color_texture, model_path,
                SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB, share)) {
            return false;
        }
        if (!btbh_gpu_model_prepare_orm(prepared, set, material, &source->occlusion_texture,
                &source->pbr_metallic_roughness.metallic_roughness_texture, model_path, share)) {
            return false;
        }
        if (!btbh_gpu_model_prepare_single(prepared, set, material, BTBH_GPU_PREPARED_FIELD_NORMAL,
                &source->normal_texture, model_path, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, share)) {
            return false;
        }
        if (!btbh_gpu_model_prepare_single(prepared, set, material, BTBH_GPU_PREPARED_FIELD_EMISSION,
                &source->emissive_texture, model_path, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB, share)) {
            return false;
        }
    }
    return true;
}

/* An ORM slot refused with load_ex's message (and SDL's error to set again, or NULL). False without memory. */
static bool btbh_gpu_model_prepared_refuse(
    BTBHGPUPreparedSlot *slot,
    const char *message,
    const char *error
) {
    slot->kind = BTBH_GPU_PREPARED_SLOT_REFUSED;
    slot->message = btbh_gpu_model_string_copy(message);
    slot->error = btbh_gpu_model_string_copy(error);
    return slot->message != NULL && (error == NULL || slot->error != NULL);
}

/* An ORM source's pixels as btbh_gpu_model_decode_texture_job checks a job's: true with its pixels, or false with the
   slot refused (*ok false without memory). */
static bool btbh_gpu_model_prepared_orm_source(
    const BTBHGPUPreparedImage *image,
    BTBHGPUPreparedSlot *slot,
    bool *ok
) {
    const BTBHGPUDecodeResult *result = &image->result;
    if (image->path != NULL &&
        (!result->read_ok || result->encoded_size == 0u || result->encoded_size > (size_t)INT_MAX)) {
        *ok = btbh_gpu_model_prepared_refuse(slot, "Could not read external glTF texture",
            result->read_error_set ? result->read_error : NULL);
        return false;
    }
    if (image->pixels == NULL) {
        *ok = btbh_gpu_model_prepared_refuse(slot, "Could not decode glTF texture for ORM composition", NULL);
        return false;
    }
    return true;
}

/* An ORM slot's outcome in load_orm_texture's order (its occlusion, its metallic-roughness, the composition), the
   composition shared by every slot with the same pair. False without memory. */
static bool btbh_gpu_model_prepare_orm_outcome(
    BTBHGPUModelPrepared *prepared,
    BTBHGPUPreparedSlot *slot
) {
    bool ok = true;
    const BTBHGPUPreparedImage *occlusion = slot->occlusion_image != 0u
        ? &prepared->images[slot->occlusion_image - 1u]
        : NULL;
    if (occlusion != NULL && !btbh_gpu_model_prepared_orm_source(occlusion, slot, &ok)) {
        return ok;
    }
    if (slot->metallic_roughness_refusal != NULL) {
        return btbh_gpu_model_prepared_refuse(slot, slot->metallic_roughness_refusal, NULL);
    }
    const BTBHGPUPreparedImage *metallic_roughness = slot->metallic_roughness_image != 0u
        ? &prepared->images[slot->metallic_roughness_image - 1u]
        : NULL;
    if (metallic_roughness != NULL && metallic_roughness != occlusion &&
        !btbh_gpu_model_prepared_orm_source(metallic_roughness, slot, &ok)) {
        return ok;
    }
    for (uint32_t index = 0u; index < prepared->orm_count; index += 1u) {
        if (prepared->orms[index].occlusion == slot->occlusion_image &&
            prepared->orms[index].metallic_roughness == slot->metallic_roughness_image) {
            slot->orm = index;
            return true;
        }
    }
    uint8_t *composed = NULL;
    uint32_t composed_width = 0u;
    uint32_t composed_height = 0u;
    const uint64_t compose_since = btbh_gpu_load_clock();
    const bool composed_ok = btbh_gpu_model_compose_orm_rgba8(
        occlusion != NULL ? occlusion->pixels : NULL,
        occlusion != NULL ? occlusion->result.width : 0u,
        occlusion != NULL ? occlusion->result.height : 0u,
        metallic_roughness != NULL ? metallic_roughness->pixels : NULL,
        metallic_roughness != NULL ? metallic_roughness->result.width : 0u,
        metallic_roughness != NULL ? metallic_roughness->result.height : 0u,
        &composed,
        &composed_width,
        &composed_height
    );
    btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_CONVERT, compose_since, (uint64_t)composed_width * composed_height * 4u,
        (uint64_t)composed_width * composed_height);
    if (!composed_ok) {
        return btbh_gpu_model_prepared_refuse(slot, "Could not compose glTF ORM texture", NULL);
    }
    if (prepared->orm_count == prepared->orm_capacity) {
        BTBHGPUPreparedOrm *grown = btbh_gpu_model_grown(prepared->orms, &prepared->orm_capacity, sizeof(*grown));
        if (grown == NULL) {
            free(composed);
            return false;
        }
        prepared->orms = grown;
    }
    BTBHGPUPreparedOrm *orm = &prepared->orms[prepared->orm_count];
    orm->occlusion = slot->occlusion_image;
    orm->metallic_roughness = slot->metallic_roughness_image;
    orm->pixels = composed;
    orm->width = composed_width;
    orm->height = composed_height;
    slot->orm = prepared->orm_count++;
    return true;
}

/* Each image taken from the decode set in queue order (or read and decoded here) and kept, SDL's error of a failed
   read with it; then each ORM slot's outcome; then the pixels only ORMs read freed. False without memory. SDL's error
   is cleared before each image, as a worker clears it before its read (btbh_gpu_decode_head): a read that fails
   without setting one (an empty file, a short read) then keeps none, and the create reports what load_ex's read
   reports on the device thread, never an error the host's thread held from earlier work (since 0.37.0's review 1). */
static bool btbh_gpu_model_prepare_images(
    BTBHGPUModelPrepared *prepared,
    BTBHGPUDecodeSet *set
) {
    for (uint32_t index = 0u; index < prepared->image_count; index += 1u) {
        BTBHGPUPreparedImage *image = &prepared->images[index];
        SDL_ClearError();
        const BTBHGPUDecodeResult *taken = image->path != NULL
            ? btbh_gpu_decode_set_take_file(set, image->path)
            : btbh_gpu_decode_set_take_memory(set, image->memory, image->memory_size);
        if (taken != NULL) {
            image->result = *taken;
            image->result.read_error = NULL;
            image->result.read_error_set = false;
            if (taken->read_error_set) {
                /* (A worker's read error, as load_ex sets it again on its thread.) */
                image->result.read_error = btbh_gpu_model_string_copy(taken->read_error);
                image->result.read_error_set = image->result.read_error != NULL;
            }
            bool read_here = false;
            image->pixels = btbh_gpu_decode_set_keep(set, taken, &read_here);
            const char *error = SDL_GetError();
            if (!image->result.read_ok && read_here && !image->result.read_error_set && error != NULL &&
                error[0] != '\0') {
                /* (This thread's read failed: its SDL error, which load_ex's own read would leave on the device
                   thread, kept for the create to set again.) */
                image->result.read_error = btbh_gpu_model_string_copy(error);
                image->result.read_error_set = image->result.read_error != NULL;
            }
        } else {
            image->pixels = btbh_gpu_decode_here(image->path, image->memory, image->memory_size, &image->result);
        }
        image->result.pixels = image->pixels;
        /* (cgltf's buffers go with the prepare.) */
        image->memory = NULL;
    }
    for (uint32_t index = 0u; index < prepared->slot_count; index += 1u) {
        BTBHGPUPreparedSlot *slot = &prepared->slots[index];
        if (slot->kind == BTBH_GPU_PREPARED_SLOT_ORM && !btbh_gpu_model_prepare_orm_outcome(prepared, slot)) {
            return false;
        }
    }
    for (uint32_t index = 0u; index < prepared->image_count; index += 1u) {
        BTBHGPUPreparedImage *image = &prepared->images[index];
        if (image->single_slots == 0u) {
            btbh_gpu_decode_pixels_free(image->pixels);
            image->pixels = NULL;
            image->result.pixels = NULL;
        }
    }
    return true;
}

void btbh_gpu_model_prepared_destroy(BTBHGPUModelPrepared *prepared) {
    if (prepared == NULL) {
        return;
    }
    if (prepared->primitives != NULL) {
        for (uint32_t index = 0u; index < prepared->primitive_count; index += 1u) {
            BTBHGPUPreparedPrimitive *primitive = &prepared->primitives[index];
            free(primitive->kept.positions);
            free(primitive->kept.indices);
            free(primitive->kept.joint_bounds);
            free(primitive->vertices);
        }
    }
    for (uint32_t index = 0u; index < prepared->slot_count; index += 1u) {
        BTBHGPUPreparedSlot *slot = &prepared->slots[index];
        free(slot->share_path);
        free(slot->share_second_path);
        free(slot->message);
        free(slot->error);
    }
    for (uint32_t index = 0u; index < prepared->image_count; index += 1u) {
        BTBHGPUPreparedImage *image = &prepared->images[index];
        free(image->path);
        free(image->result.read_error);
        btbh_gpu_decode_pixels_free(image->pixels);
    }
    for (uint32_t index = 0u; index < prepared->orm_count; index += 1u) {
        free(prepared->orms[index].pixels);
    }
    free(prepared->orms);
    free(prepared->images);
    free(prepared->slots);
    free(prepared->materials);
    free(prepared->primitives);
    free(prepared->path);
    free(prepared);
}

/* The prepare: load_ex's checks and messages (but its window's), its parse (from the file or the bytes), its counts,
   its materials' factors; with textures every slot's source and each image queued, every primitive unpacked while the
   workers decode, then the images taken and kept and the ORMs composed; the set ended before cgltf_free (its embedded
   jobs point into cgltf's buffers). */
static BTBHGPUModelPrepared *btbh_gpu_model_prepare_body(
    const void *bytes,
    size_t byte_count,
    bool from_memory,
    const char *path,
    uint32_t import_flags,
    BTBHGPUModelReport *report
) {
    memset(report, 0, sizeof(*report));
    if (path == NULL) {
        btbh_gpu_model_refuse(report, "Model path is NULL");
        return NULL;
    }
    if (from_memory && bytes == NULL) {
        btbh_gpu_model_refuse(report, "Model bytes are NULL");
        return NULL;
    }
    if (from_memory && byte_count == 0u) {
        btbh_gpu_model_refuse(report, "Model byte count is 0");
        return NULL;
    }
    /* (As load_ex clears it: a geometry failure that sets no SDL error reports none, not the host thread's earlier
       one; from bytes with the buffers inside, nothing reads a file before the geometry. Since 0.37.0's delta
       review.) */
    SDL_ClearError();

    cgltf_options options = {0};
    options.file.read = btbh_gpu_model_file_read;
    options.file.release = btbh_gpu_model_file_release;
    cgltf_data *data = NULL;
    const cgltf_result result = from_memory
        ? btbh_gpu_model_parse_memory(&options, bytes, byte_count, path, &data)
        : btbh_gpu_model_parse(&options, path, &data);
    if (result != cgltf_result_success || data == NULL) {
        /* (No Assimp fallback: its C API keeps its error in a global without a lock.) */
        cgltf_free(data);
        btbh_gpu_model_error(report, "Could not parse glTF model");
        return NULL;
    }
    if (data->materials_count >= UINT32_MAX) {
        cgltf_free(data);
        btbh_gpu_model_error(report, "glTF material count exceeds GPU limits");
        return NULL;
    }
    const uint32_t primitive_count = btbh_gpu_model_primitive_count(data);
    if (primitive_count == 0u) {
        cgltf_free(data);
        btbh_gpu_model_error(report, "glTF model contains no instantiated triangle meshes");
        return NULL;
    }

    BTBHGPUModelPrepared *prepared = calloc(1, sizeof(*prepared));
    if (prepared != NULL) {
        prepared->path = btbh_gpu_model_string_copy(path);
    }
    if (prepared == NULL || prepared->path == NULL) {
        free(prepared);
        cgltf_free(data);
        btbh_gpu_model_error(report, "Could not allocate GPU model resource");
        return NULL;
    }
    prepared->import_flags = import_flags;
    prepared->primitives = calloc(primitive_count, sizeof(*prepared->primitives));
    if (prepared->primitives == NULL) {
        cgltf_free(data);
        btbh_gpu_model_prepared_destroy(prepared);
        btbh_gpu_model_error(report, "Could not allocate GPU model meshes");
        return NULL;
    }
    prepared->primitive_count = primitive_count;
    prepared->material_count = (uint32_t) data->materials_count + 1u;
    prepared->materials = calloc(prepared->material_count, sizeof(*prepared->materials));
    if (prepared->materials == NULL) {
        cgltf_free(data);
        btbh_gpu_model_prepared_destroy(prepared);
        btbh_gpu_model_error(report, "Could not allocate GPU model materials");
        return NULL;
    }
    for (uint32_t index = 0u; index < prepared->material_count; index += 1u) {
        btbh_gpu_model_material_default(&prepared->materials[index]);
    }
    for (cgltf_size index = 0u; index < data->materials_count; index += 1u) {
        btbh_gpu_model_material_factors(&prepared->materials[index + 1u], &data->materials[index]);
    }

    const bool load_material_textures =
        (import_flags & BTBH_GPU_MODEL_IMPORT_IGNORE_MATERIAL_TEXTURES) == 0u;
    const bool share_external_textures =
        (import_flags & BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES) != 0u;
    BTBHGPUDecodeSet *decode_set = NULL;
    bool valid = true;
    if (load_material_textures && data->materials_count > 0u) {
        /* (Every image the create's slots will read queued, the window's share cache unknown here: one job a
           source.) */
        decode_set = btbh_gpu_decode_set_create();
        const uint64_t queue_since = btbh_gpu_load_clock();
        valid = btbh_gpu_model_prepare_slots(prepared, data, path, share_external_textures, decode_set);
        btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_DECODE_QUEUE, queue_since, 0u, 0u);
        if (!valid) {
            btbh_gpu_model_error(report, "Could not allocate GPU model materials");
        }
    }
    for (uint32_t axis = 0; axis < 3u; axis += 1u) {
        prepared->minimum[axis] = FLT_MAX;
        prepared->maximum[axis] = -FLT_MAX;
    }

    if (valid) {
        const uint64_t geometry_since = btbh_gpu_load_clock();
        uint32_t output_index = 0u;
        for (cgltf_size node_index = 0; valid && node_index < data->nodes_count; node_index += 1) {
            const cgltf_node *node = &data->nodes[node_index];
            const cgltf_mesh *mesh = node->mesh;
            if (mesh == NULL) {
                continue;
            }
            float world_transform[16];
            bool reverse = false;
            const float *vertex_transform = btbh_gpu_model_node_bake(node, world_transform, &reverse);
            for (cgltf_size primitive_index = 0; valid && primitive_index < mesh->primitives_count;
                    primitive_index += 1) {
                const cgltf_primitive *primitive = &mesh->primitives[primitive_index];
                if (!btbh_gpu_model_primitive_drawn(primitive)) {
                    continue;
                }
                BTBHGPUPreparedPrimitive *destination = &prepared->primitives[output_index];
                btbh_gpu_model_primitive_slots(data, node, primitive, &destination->kept);
                uint32_t *indices = NULL;
                uint32_t index_count = 0u;
                BTBHGPUModelUnpacked unpacked;
                memset(&unpacked, 0, sizeof(unpacked));
                valid =
                    btbh_gpu_model_read_indices(primitive, &indices, &index_count) &&
                    btbh_gpu_model_unpack_vertices(prepared->minimum, prepared->maximum, data, mesh, primitive_index,
                        vertex_transform, reverse, &indices, &index_count, &unpacked) &&
                    btbh_gpu_model_keep_vertices(&unpacked, &destination->kept);
                if (valid) {
                    btbh_gpu_model_reverse_indices(indices, index_count, reverse);
                    destination->kept.indices = indices;
                    destination->kept.index_count = indices != NULL ? index_count : 0u;
                    destination->vertices = unpacked.drawn;
                    if (unpacked.drawn == unpacked.vertices) {
                        unpacked.vertices = NULL;
                    }
                    unpacked.drawn = NULL;
                } else {
                    free(indices);
                }
                btbh_gpu_model_unpacked_free(&unpacked);
                output_index += 1u;
            }
        }
        btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_GEOMETRY_DECODE, geometry_since, 0u, 0u);
        if (!valid || output_index != primitive_count) {
            /* (load_ex's message: SDL's error on this thread.) */
            btbh_gpu_model_error(report, SDL_GetError());
            valid = false;
        }
    }
    if (valid && !btbh_gpu_model_prepare_images(prepared, decode_set)) {
        btbh_gpu_model_error(report, "Could not allocate GPU model materials");
        valid = false;
    }
    btbh_gpu_decode_set_destroy(decode_set);
    cgltf_free(data);
    if (!valid) {
        btbh_gpu_model_prepared_destroy(prepared);
        return NULL;
    }

    report->result = BTBH_GPU_OK;
    report->minimum_x = prepared->minimum[0];
    report->minimum_y = prepared->minimum[1];
    report->minimum_z = prepared->minimum[2];
    report->maximum_x = prepared->maximum[0];
    report->maximum_y = prepared->maximum[1];
    report->maximum_z = prepared->maximum[2];
    report->mesh_count = prepared->primitive_count;
    report->material_count = prepared->material_count;
    return prepared;
}

/* (A call of the load log of its own, kept apart: BTBH_GPU_LOAD_CALL_MODEL_PREPARE.) */
BTBHGPUModelPrepared *btbh_gpu_model_prepare(
    const char *path,
    uint32_t import_flags,
    BTBHGPUModelReport *report
) {
    if (report == NULL) {
        return NULL;
    }
    BTBHGPULoadScope load_scope;
    btbh_gpu_load_scope_begin(&load_scope, BTBH_GPU_LOAD_CALL_MODEL_PREPARE, path);
    BTBHGPUModelPrepared *prepared = btbh_gpu_model_prepare_body(NULL, 0u, false, path, import_flags, report);
    btbh_gpu_load_scope_end(&load_scope, prepared != NULL);
    return prepared;
}

BTBHGPUModelPrepared *btbh_gpu_model_prepare_memory(
    const void *bytes,
    size_t byte_count,
    const char *path,
    uint32_t import_flags,
    BTBHGPUModelReport *report
) {
    if (report == NULL) {
        return NULL;
    }
    BTBHGPULoadScope load_scope;
    btbh_gpu_load_scope_begin(&load_scope, BTBH_GPU_LOAD_CALL_MODEL_PREPARE, path);
    BTBHGPUModelPrepared *prepared =
        btbh_gpu_model_prepare_body(bytes, byte_count, true, path, import_flags, report);
    btbh_gpu_load_scope_end(&load_scope, prepared != NULL);
    return prepared;
}

/* One slot's texture at its turn, as load_ex's loop makes it: the share cache asked first, then the recorded refusal,
   else the texture from the kept pixels with load_ex's call (btbh_gpu_window_texture_load_decoded for a single
   texture, _create_rgba8_mipmapped for an ORM), counted and shared as load_ex does. False with the report's message. */
static bool btbh_gpu_model_create_slot(
    BTBHGPUModel *model,
    const BTBHGPUModelPrepared *prepared,
    const BTBHGPUPreparedSlot *slot,
    bool share,
    BTBHGPUModelReport *report
) {
    BTBHGPUWindow *window = model->owner;
    BTBHGPUModelMaterialInfo *material = &model->materials[slot->material];
    BTBHGPUTexture **texture =
        slot->field == BTBH_GPU_PREPARED_FIELD_ALBEDO ? &material->albedo_texture
        : slot->field == BTBH_GPU_PREPARED_FIELD_ORM ? &material->orm_texture
        : slot->field == BTBH_GPU_PREPARED_FIELD_NORMAL ? &material->normal_texture
        : &material->emission_texture;
    const bool orm = slot->field == BTBH_GPU_PREPARED_FIELD_ORM;
    if (slot->share_asked) {
        BTBHGPUModelTextureShare *existing = btbh_gpu_model_texture_share_find(window, slot->share_path,
            slot->share_second_path, slot->format, orm);
        if (existing != NULL) {
            existing->reference_count += 1u;
            *texture = existing->texture;
            btbh_gpu_load_share(BTBH_GPU_LOAD_SHARE_HIT,
                (uint64_t)existing->texture->width * existing->texture->height * 4u);
            return true;
        }
    }
    if (slot->kind == BTBH_GPU_PREPARED_SLOT_REFUSED) {
        if (slot->error != NULL) {
            SDL_SetError("%s", slot->error);
        }
        btbh_gpu_model_error(report, slot->message);
        return false;
    }
    BTBHGPUTextureReport texture_report = {0};
    if (orm) {
        const BTBHGPUPreparedOrm *composed = &prepared->orms[slot->orm];
        *texture = btbh_gpu_window_texture_create_rgba8_mipmapped(
            window,
            composed->pixels,
            composed->width,
            composed->height,
            BTBH_GPU_TEXTURE_FILTER_TRILINEAR,
            BTBH_GPU_TEXTURE_WRAP_REPEAT,
            &texture_report
        );
        if (*texture == NULL) {
            btbh_gpu_model_error(
                report,
                texture_report.message[0] != '\0'
                    ? texture_report.message
                    : "Could not upload composed glTF ORM texture"
            );
            return false;
        }
        btbh_gpu_load_share(
            slot->share_asked ? BTBH_GPU_LOAD_SHARE_MISS : share ? BTBH_GPU_LOAD_SHARE_EMBEDDED
                                                                 : BTBH_GPU_LOAD_SHARE_UNSHARED,
            (uint64_t)composed->width * composed->height * 4u);
    } else {
        const BTBHGPUPreparedImage *image = &prepared->images[slot->image];
        *texture = btbh_gpu_window_texture_load_decoded(
            window,
            &image->result,
            1u,
            BTBH_GPU_TEXTURE_FILTER_TRILINEAR,
            BTBH_GPU_TEXTURE_WRAP_REPEAT,
            slot->format,
            &texture_report
        );
        if (*texture == NULL) {
            btbh_gpu_model_error(
                report,
                texture_report.message[0] != '\0'
                    ? texture_report.message
                    : slot->embedded ? "Could not decode or upload embedded glTF texture"
                                     : "Could not decode or upload external glTF texture"
            );
            return false;
        }
        btbh_gpu_load_share(
            slot->embedded ? BTBH_GPU_LOAD_SHARE_EMBEDDED
            : slot->share_asked ? BTBH_GPU_LOAD_SHARE_MISS : BTBH_GPU_LOAD_SHARE_UNSHARED,
            (uint64_t)(*texture)->width * (*texture)->height * 4u);
    }
    if (slot->share_asked) {
        /* (Copies: the prepared model keeps its keys until the create succeeds. Without memory for them the texture
           stays the model's own, as when load_ex's share can't be allocated.) */
        char *path = btbh_gpu_model_string_copy(slot->share_path);
        char *second_path = btbh_gpu_model_string_copy(slot->share_second_path);
        if ((slot->share_path == NULL || path != NULL) && (slot->share_second_path == NULL || second_path != NULL)) {
            btbh_gpu_model_texture_share_add(window, *texture, path, second_path, slot->format, orm);
        } else {
            free(second_path);
            free(path);
        }
    }
    return true;
}

/* The bytes the create places in the arenas: each primitive's vertices (sizeof(BTBHGPUModelVertex) each) and, when it
   has indices, its indices (4 bytes each), as btbh_gpu_window_model_create_prepared_body uploads them. */
static void btbh_gpu_model_prepared_geometry_sum(
    const BTBHGPUModelPrepared *prepared,
    uint64_t *vertex_bytes,
    uint64_t *index_bytes,
    uint64_t *largest_range_bytes
) {
    uint64_t vertices = 0u;
    uint64_t indices = 0u;
    uint64_t largest = 0u;
    for (uint32_t index = 0u; index < prepared->primitive_count; index += 1u) {
        const BTBHGPUModelPrimitive *kept = &prepared->primitives[index].kept;
        const uint64_t vertex_range = (uint64_t)kept->vertex_count * sizeof(BTBHGPUModelVertex);
        const uint64_t index_range = kept->indices != NULL ? (uint64_t)kept->index_count * sizeof(uint32_t) : 0u;
        vertices += vertex_range;
        indices += index_range;
        largest = SDL_max(largest, SDL_max(vertex_range, index_range));
    }
    *vertex_bytes = vertices;
    *index_bytes = indices;
    *largest_range_bytes = largest;
}

static BTBHGPUModel *btbh_gpu_window_model_create_prepared_body(
    BTBHGPUWindow *window,
    BTBHGPUModelPrepared *prepared,
    BTBHGPUModelReport *report
) {
    memset(report, 0, sizeof(*report));
    const char *refusal =
        window == NULL ? "Window is NULL"
        : prepared == NULL ? "Prepared model is NULL"
        : prepared->spent ? "Prepared model was already created"
        : !window->claimed || window->device == NULL ? "Window is not claimed"
        : window->device->gpu == NULL || window->device->shutdown ? "Window's device is shut down"
        : NULL;
    if (refusal != NULL) {
        btbh_gpu_model_refuse(report, refusal);
        return NULL;
    }
    /* (As load_ex clears it at its start: a slot whose read failed without an SDL error (an empty file) reports the
       device thread's error as load_ex does, which is then none, not one the thread held before the call. Since
       0.37.0's delta review.) */
    SDL_ClearError();
    /* (Since 0.40.0: the arena bytes kept for btbh_gpu_model_prepared_geometry_bytes once the model is spent.) */
    btbh_gpu_model_prepared_geometry_sum(prepared, &prepared->geometry_vertex_bytes, &prepared->geometry_index_bytes,
        &prepared->geometry_largest_range_bytes);
    prepared->geometry_summed = true;

    /* (load_ex's allocations, links and messages.) */
    BTBHGPUModel *model = calloc(1, sizeof(*model));
    if (model == NULL) {
        btbh_gpu_model_error(report, "Could not allocate GPU model resource");
        return NULL;
    }
    btbh_gpu_model_set_debug_name(model, prepared->path);
    model->primitives = calloc(prepared->primitive_count, sizeof(*model->primitives));
    if (model->primitives == NULL) {
        free(model);
        btbh_gpu_model_error(report, "Could not allocate GPU model meshes");
        return NULL;
    }
    model->owner = window;
    model->next = window->model_head;
    if (window->model_head != NULL) {
        window->model_head->previous = model;
    }
    window->model_head = model;
    model->primitive_count = prepared->primitive_count;
    model->material_count = prepared->material_count;
    model->materials = calloc(model->material_count, sizeof(*model->materials));
    if (model->materials == NULL) {
        btbh_gpu_model_error(report, "Could not allocate GPU model materials");
        btbh_gpu_model_destroy(model);
        return NULL;
    }
    memcpy(model->materials, prepared->materials, model->material_count * sizeof(*model->materials));
    const bool share = (prepared->import_flags & BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES) != 0u;
    for (uint32_t index = 0u; index < prepared->slot_count; index += 1u) {
        if (!btbh_gpu_model_create_slot(model, prepared, &prepared->slots[index], share, report)) {
            btbh_gpu_model_destroy(model);
            return NULL;
        }
    }
    for (uint32_t axis = 0; axis < 3u; axis += 1u) {
        model->minimum[axis] = prepared->minimum[axis];
        model->maximum[axis] = prepared->maximum[axis];
    }
    /* Each primitive's vertex range, then its index range, from the borrowed arrays (the model's own pointers stay
       unset until every upload is made, so a failure's destroy frees nothing of the prepared model). */
    for (uint32_t index = 0u; index < prepared->primitive_count; index += 1u) {
        const BTBHGPUPreparedPrimitive *source = &prepared->primitives[index];
        BTBHGPUModelPrimitive *destination = &model->primitives[index];
        destination->skin_index = source->kept.skin_index;
        destination->material_slot = source->kept.material_slot;
        const bool uploaded =
            btbh_gpu_model_upload_vertices(
                model,
                destination,
                source->vertices,
                source->kept.vertex_count * (uint32_t) sizeof(BTBHGPUModelVertex)
            ) &&
            (source->kept.indices == NULL ||
                btbh_gpu_model_upload_indices(
                    model,
                    destination,
                    source->kept.indices,
                    source->kept.index_count * (uint32_t) sizeof(uint32_t)
                ));
        if (!uploaded) {
            btbh_gpu_model_error(report, SDL_GetError());
            btbh_gpu_model_destroy(model);
            return NULL;
        }
    }

    /* Made: the kept arrays move into the model; the drawn vertices and the pixels go; the prepared model is spent. */
    for (uint32_t index = 0u; index < prepared->primitive_count; index += 1u) {
        BTBHGPUPreparedPrimitive *source = &prepared->primitives[index];
        BTBHGPUModelPrimitive *destination = &model->primitives[index];
        destination->positions = source->kept.positions;
        destination->indices = source->kept.indices;
        destination->joint_bounds = source->kept.joint_bounds;
        destination->joint_bound_count = source->kept.joint_bound_count;
        destination->vertex_count = source->kept.vertex_count;
        destination->index_count = source->kept.index_count;
        source->kept.positions = NULL;
        source->kept.indices = NULL;
        source->kept.joint_bounds = NULL;
        free(source->vertices);
        source->vertices = NULL;
    }
    for (uint32_t index = 0u; index < prepared->image_count; index += 1u) {
        btbh_gpu_decode_pixels_free(prepared->images[index].pixels);
        prepared->images[index].pixels = NULL;
        prepared->images[index].result.pixels = NULL;
    }
    for (uint32_t index = 0u; index < prepared->orm_count; index += 1u) {
        free(prepared->orms[index].pixels);
        prepared->orms[index].pixels = NULL;
    }
    prepared->spent = true;

    report->result = BTBH_GPU_OK;
    report->minimum_x = model->minimum[0];
    report->minimum_y = model->minimum[1];
    report->minimum_z = model->minimum[2];
    report->maximum_x = model->maximum[0];
    report->maximum_y = model->maximum[1];
    report->maximum_z = model->maximum[2];
    report->mesh_count = model->primitive_count;
    report->material_count = model->material_count;
    return model;
}

/* (A call of the load log, counted with the models: BTBH_GPU_LOAD_CALL_MODEL_CREATE.) */
BTBHGPUModel *btbh_gpu_window_model_create_prepared(
    BTBHGPUWindow *window,
    BTBHGPUModelPrepared *prepared,
    BTBHGPUModelReport *report
) {
    if (report == NULL) {
        return NULL;
    }
    BTBHGPULoadScope load_scope;
    btbh_gpu_load_scope_begin(&load_scope, BTBH_GPU_LOAD_CALL_MODEL_CREATE, prepared != NULL ? prepared->path : NULL);
    btbh_gpu_load_scope_window(&load_scope, window);
    BTBHGPUModel *model = btbh_gpu_window_model_create_prepared_body(window, prepared, report);
    btbh_gpu_load_scope_end(&load_scope, model != NULL);
    return model;
}

BTBHGPUResult btbh_gpu_model_prepared_geometry_bytes(
    const BTBHGPUModelPrepared *prepared,
    uint64_t *vertex_bytes,
    uint64_t *index_bytes,
    uint64_t *largest_range_bytes
) {
    if (prepared == NULL) {
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    uint64_t vertices = prepared->geometry_vertex_bytes;
    uint64_t indices = prepared->geometry_index_bytes;
    uint64_t largest = prepared->geometry_largest_range_bytes;
    if (!prepared->geometry_summed) {
        btbh_gpu_model_prepared_geometry_sum(prepared, &vertices, &indices, &largest);
    }
    if (vertex_bytes != NULL) {
        *vertex_bytes = vertices;
    }
    if (index_bytes != NULL) {
        *index_bytes = indices;
    }
    if (largest_range_bytes != NULL) {
        *largest_range_bytes = largest;
    }
    return BTBH_GPU_OK;
}

static void btbh_gpu_geometry_arena_fill_stats(
    const BTBHGPUGeometryArena *arena,
    uint32_t *blocks,
    uint64_t *capacity,
    uint64_t *used,
    uint64_t *free_bytes,
    uint64_t *largest_free,
    uint64_t *retired,
    uint64_t *floor_bytes,
    uint64_t *opened,
    uint64_t *released
) {
    *blocks = arena->block_count;
    *capacity = 0u;
    *used = 0u;
    *free_bytes = 0u;
    *largest_free = 0u;
    for (uint32_t index = 0u; index < arena->block_count; index += 1u) {
        const BTBHGPUGeometryBlock *block = arena->blocks[index];
        *capacity += block->capacity;
        *used += block->used_bytes;
        for (uint32_t run = 0u; run < block->run_count; run += 1u) {
            *free_bytes += block->runs[run].size;
            *largest_free = SDL_max(*largest_free, (uint64_t)block->runs[run].size);
        }
    }
    *retired = arena->retired_bytes;
    *floor_bytes = arena->floor_bytes;
    *opened = arena->blocks_opened;
    *released = arena->blocks_released;
}

static SDL_GPUDevice *btbh_gpu_window_live_gpu(const BTBHGPUWindow *window) {
    return window->device != NULL && !window->device->shutdown ? window->device->gpu : NULL;
}

static void btbh_gpu_window_geometry_fill(const BTBHGPUWindow *window, BTBHGPUGeometryStats *stats) {
    SDL_zerop(stats);
    btbh_gpu_geometry_arena_fill_stats(&window->vertex_arena, &stats->vertex_blocks, &stats->vertex_capacity_bytes,
        &stats->vertex_used_bytes, &stats->vertex_free_bytes, &stats->vertex_largest_free_bytes,
        &stats->vertex_retired_bytes, &stats->vertex_floor_bytes, &stats->vertex_blocks_opened,
        &stats->vertex_blocks_released);
    btbh_gpu_geometry_arena_fill_stats(&window->index_arena, &stats->index_blocks, &stats->index_capacity_bytes,
        &stats->index_used_bytes, &stats->index_free_bytes, &stats->index_largest_free_bytes,
        &stats->index_retired_bytes, &stats->index_floor_bytes, &stats->index_blocks_opened,
        &stats->index_blocks_released);
}

BTBHGPUResult btbh_gpu_window_geometry_stats(
    BTBHGPUWindow *window,
    BTBHGPUGeometryStats *stats
) {
    if (window == NULL || stats == NULL) {
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    SDL_GPUDevice *device = btbh_gpu_window_live_gpu(window);
    if (device != NULL) {
        btbh_gpu_geometry_arena_settle(&window->vertex_arena, device);
        btbh_gpu_geometry_arena_settle(&window->index_arena, device);
    }
    btbh_gpu_window_geometry_fill(window, stats);
    return BTBH_GPU_OK;
}

/* Blocks opened until the arena's free room, with what is retired, is at least `bytes`. False when a block can't be
   made. */
static bool btbh_gpu_geometry_arena_open_room(BTBHGPUGeometryArena *arena, SDL_GPUDevice *device, uint64_t bytes) {
    while (btbh_gpu_geometry_arena_free_bytes(arena) + arena->retired_bytes < bytes) {
        if (btbh_gpu_geometry_arena_open(device, arena, arena->block_bytes) == NULL) {
            return false;
        }
    }
    return true;
}

BTBHGPUResult btbh_gpu_window_geometry_reserve(
    BTBHGPUWindow *window,
    uint64_t vertex_bytes,
    uint64_t index_bytes,
    BTBHGPUGeometryStats *stats
) {
    if (window == NULL || !window->claimed || window->device == NULL || window->device->gpu == NULL ||
        window->device->shutdown) {
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    /* (Since 0.40.0's review: past the cap, nothing is done; a negative size cast or a units slip ends here.) */
    if (vertex_bytes > BTBH_GPU_GEOMETRY_RESERVE_MAX_BYTES || index_bytes > BTBH_GPU_GEOMETRY_RESERVE_MAX_BYTES) {
        SDL_SetError("btbh_gpu_window_geometry_reserve: %llu vertex and %llu index bytes asked; an arena takes at most "
            "BTBH_GPU_GEOMETRY_RESERVE_MAX_BYTES (%llu)", (unsigned long long)vertex_bytes,
            (unsigned long long)index_bytes, (unsigned long long)BTBH_GPU_GEOMETRY_RESERVE_MAX_BYTES);
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    SDL_GPUDevice *device = window->device->gpu;
    BTBHGPUGeometryArena *vertices = &window->vertex_arena;
    BTBHGPUGeometryArena *indices = &window->index_arena;
    const uint64_t vertex_floor = vertices->floor_bytes;
    const uint64_t index_floor = indices->floor_bytes;
    btbh_gpu_geometry_arena_settle(vertices, device);
    btbh_gpu_geometry_arena_settle(indices, device);
    vertices->floor_bytes = vertex_bytes;
    indices->floor_bytes = index_bytes;
    const bool made = btbh_gpu_geometry_arena_open_room(vertices, device, vertex_bytes) &&
        btbh_gpu_geometry_arena_open_room(indices, device, index_bytes);
    if (!made) {
        /* (Since 0.40.0's review: a block couldn't be made, so the floors are as before the call, and the trim below
           releases the emptied blocks past them, those this call opened included.) */
        vertices->floor_bytes = vertex_floor;
        indices->floor_bytes = index_floor;
    }
    btbh_gpu_geometry_arena_trim(vertices, device);
    btbh_gpu_geometry_arena_trim(indices, device);
    if (stats != NULL) {
        btbh_gpu_window_geometry_fill(window, stats);
    }
    return made ? BTBH_GPU_OK : BTBH_GPU_DEVICE_FAILURE;
}

int32_t btbh_gpu_model_material_slot(
    const BTBHGPUModel *model,
    uint32_t mesh_index
) {
    if (
        model == NULL ||
        model->primitives == NULL ||
        mesh_index >= model->primitive_count
    ) {
        return -1;
    }
    return model->primitives[mesh_index].material_slot;
}

BTBHGPUResult btbh_gpu_model_material_info(
    const BTBHGPUModel *model,
    uint32_t material_index,
    BTBHGPUModelMaterialInfo *info
) {
    if (
        model == NULL ||
        model->materials == NULL ||
        material_index >= model->material_count ||
        info == NULL
    ) {
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    *info = model->materials[material_index];
    return BTBH_GPU_OK;
}

BTBHGPUResult btbh_gpu_model_mesh_info(
    const BTBHGPUModel *model,
    uint32_t mesh_index,
    BTBHGPUModelMeshInfo *info
) {
    if (
        model == NULL ||
        model->primitives == NULL ||
        mesh_index >= model->primitive_count ||
        info == NULL
    ) {
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    const BTBHGPUModelPrimitive *primitive =
        &model->primitives[mesh_index];
    info->vertex_count = primitive->vertex_count;
    info->index_count = primitive->index_count;
    return BTBH_GPU_OK;
}

BTBHGPUResult btbh_gpu_model_mesh_copy_positions(
    const BTBHGPUModel *model,
    uint32_t mesh_index,
    float *positions,
    uint32_t float_capacity
) {
    if (
        model == NULL ||
        model->primitives == NULL ||
        mesh_index >= model->primitive_count
    ) {
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    const BTBHGPUModelPrimitive *primitive =
        &model->primitives[mesh_index];
    if (
        primitive->positions == NULL ||
        primitive->vertex_count > UINT32_MAX / 3u ||
        positions == NULL ||
        float_capacity < primitive->vertex_count * 3u
    ) {
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    memcpy(
        positions,
        primitive->positions,
        primitive->vertex_count * 3u * sizeof(float)
    );
    return BTBH_GPU_OK;
}

BTBHGPUResult btbh_gpu_model_mesh_copy_indices(
    const BTBHGPUModel *model,
    uint32_t mesh_index,
    uint32_t *indices,
    uint32_t index_capacity
) {
    if (
        model == NULL ||
        model->primitives == NULL ||
        mesh_index >= model->primitive_count
    ) {
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    const BTBHGPUModelPrimitive *primitive =
        &model->primitives[mesh_index];
    if (primitive->index_count == 0u) {
        return index_capacity == 0u
            ? BTBH_GPU_OK
            : BTBH_GPU_INVALID_ARGUMENT;
    }
    if (
        primitive->indices == NULL ||
        indices == NULL ||
        index_capacity < primitive->index_count
    ) {
        return BTBH_GPU_INVALID_ARGUMENT;
    }
    memcpy(
        indices,
        primitive->indices,
        primitive->index_count * sizeof(uint32_t)
    );
    return BTBH_GPU_OK;
}

void btbh_gpu_model_destroy(BTBHGPUModel *model) {
    if (model == NULL) {
        return;
    }
    SDL_GPUDevice *device = NULL;
    if (
        model->owner != NULL &&
        model->owner->device != NULL &&
        !model->owner->device->shutdown
    ) {
        device = model->owner->device->gpu;
    }
    btbh_gpu_model_release_handles(model, device);
    btbh_gpu_model_unlink(model);
    free(model->primitives);
    free(model->materials);
    free(model);
}

void btbh_gpu_window_release_models(BTBHGPUWindow *window) {
    if (window == NULL) {
        return;
    }
    SDL_GPUDevice *device =
        window->device != NULL && !window->device->shutdown
            ? window->device->gpu
            : NULL;
    BTBHGPUModel *model = window->model_head;
    window->model_head = NULL;
    while (model != NULL) {
        BTBHGPUModel *next = model->next;
        btbh_gpu_model_release_handles(model, device);
        model->owner = NULL;
        model->previous = NULL;
        model->next = NULL;
        model = next;
    }
    /* The models' releases freed every shared texture; whatever a share still holds goes now,
       before the window's textures. */
    while (window->model_texture_share_head != NULL) {
        btbh_gpu_model_texture_share_free(window->model_texture_share_head);
    }
}

/* ------------------------------------------------------------ Decoded animation data (since 0.16.0) */

enum {
    BTBH_GPU_ANIMATION_PATH_TRANSLATION = 0,
    BTBH_GPU_ANIMATION_PATH_ROTATION = 1,
    BTBH_GPU_ANIMATION_PATH_SCALE = 2
};

/* A sampler's interpolation as sampling reads it: anything but step and cubic spline is linear. */
enum {
    BTBH_GPU_ANIMATION_LINEAR = 0,
    BTBH_GPU_ANIMATION_STEP = 1,
    BTBH_GPU_ANIMATION_CUBIC_SPLINE = 2
};

/* The accessor maps' "not decoded yet" and "can't be read". */
#define BTBH_GPU_ANIMATION_NOT_DECODED UINT32_MAX
#define BTBH_GPU_ANIMATION_UNREADABLE (UINT32_MAX - 1u)

static SDL_SpinLock btbh_gpu_animation_serial_lock;
static uint64_t btbh_gpu_animation_serial_last;

/* A serial no library or blended pose took before in this process (never 0). */
static uint64_t btbh_gpu_animation_next_serial(void) {
    SDL_LockSpinlock(&btbh_gpu_animation_serial_lock);
    const uint64_t serial = ++btbh_gpu_animation_serial_last;
    SDL_UnlockSpinlock(&btbh_gpu_animation_serial_lock);
    return serial;
}

static void btbh_gpu_animation_library_free_decoded(
    BTBHGPUAnimationLibrary *library
) {
    if (library->clips != NULL) {
        for (cgltf_size index = 0u;
             index < library->data->animations_count;
             index += 1u) {
            free(library->clips[index].tracks);
            free(library->clips[index].time_sets);
        }
    }
    free(library->clips);
    library->clips = NULL;
    for (uint32_t index = 0u; index < library->key_time_count; index += 1u) {
        free(library->key_times[index].times);
    }
    free(library->key_times);
    library->key_times = NULL;
    library->key_time_count = 0u;
    for (uint32_t index = 0u; index < library->value_count; index += 1u) {
        free(library->values[index].values);
    }
    free(library->values);
    library->values = NULL;
    library->value_count = 0u;
    if (library->skins != NULL) {
        for (cgltf_size index = 0u;
             index < library->data->skins_count;
             index += 1u) {
            free(library->skins[index].joint_nodes);
            free(library->skins[index].inverse_binds);
        }
    }
    free(library->skins);
    library->skins = NULL;
    free(library->rest_translations);
    free(library->rest_rotations);
    free(library->rest_scales);
    library->rest_translations = NULL;
    library->rest_rotations = NULL;
    library->rest_scales = NULL;
}

/* Grows `*items` (of `item_size` bytes each) to hold one more than `count`. */
static bool btbh_gpu_animation_reserve(
    void **items,
    uint32_t count,
    uint32_t *capacity,
    size_t item_size
) {
    if (count < *capacity) {
        return true;
    }
    if (*capacity > UINT32_MAX / 2u) {
        return false;
    }
    const uint32_t grown = *capacity == 0u ? 16u : *capacity * 2u;
    if ((size_t)grown > SIZE_MAX / item_size) {
        return false;
    }
    void *items_grown = realloc(*items, (size_t)grown * item_size);
    if (items_grown == NULL) {
        return false;
    }
    *items = items_grown;
    *capacity = grown;
    return true;
}

/* `input`'s key times (it has keys): *index is their library key_times entry, BTBH_GPU_ANIMATION_UNREADABLE when they
   can't be read (cgltf_accessor_read_float fails for the accessor, never for one element: then for every key). A
   channel whose times are the same floats as another's shares its entry, so a sample finds where a time falls once
   for both. False when memory runs out. */
static bool btbh_gpu_animation_decode_key_times(
    BTBHGPUAnimationLibrary *library,
    const cgltf_accessor *input,
    uint32_t *capacity,
    uint32_t *index
) {
    const size_t count = input->count;
    if (count > SIZE_MAX / sizeof(float)) {
        return false;
    }
    float *times = malloc(count * sizeof(float));
    if (times == NULL) {
        return false;
    }
    uint64_t hash = 14695981039346656037ull;
    for (size_t key = 0u; key < count; key += 1u) {
        if (!cgltf_accessor_read_float(input, key, &times[key], 1u)) {
            free(times);
            *index = BTBH_GPU_ANIMATION_UNREADABLE;
            return true;
        }
        uint32_t bits = 0u;
        (void)memcpy(&bits, &times[key], sizeof(bits));
        hash = (hash ^ bits) * 1099511628211ull;
    }
    for (uint32_t existing = 0u;
         existing < library->key_time_count;
         existing += 1u) {
        const BTBHGPUAnimationKeyTimes *other = &library->key_times[existing];
        if (other->hash == hash &&
            other->count == count &&
            memcmp(other->times, times, count * sizeof(float)) == 0) {
            free(times);
            *index = existing;
            return true;
        }
    }
    if (library->key_time_count >= BTBH_GPU_ANIMATION_UNREADABLE ||
        !btbh_gpu_animation_reserve(
            (void **)&library->key_times,
            library->key_time_count,
            capacity,
            sizeof(*library->key_times)
        )) {
        free(times);
        return false;
    }
    BTBHGPUAnimationKeyTimes *entry =
        &library->key_times[library->key_time_count];
    entry->times = times;
    entry->count = count;
    entry->hash = hash;
    library->decoded_bytes += count * sizeof(float);
    *index = library->key_time_count;
    library->key_time_count += 1u;
    return true;
}

/* `output`'s elements read `component_count` floats at a time, as sampling read them, into a library values entry
   (*index); the floats a read doesn't write stay zero. False when memory runs out. */
static bool btbh_gpu_animation_decode_values(
    BTBHGPUAnimationLibrary *library,
    const cgltf_accessor *output,
    uint32_t component_count,
    uint32_t *capacity,
    uint32_t *index
) {
    const size_t count = output->count;
    if (count == 0u ||
        count > SIZE_MAX / (sizeof(float) * component_count) ||
        library->value_count >= BTBH_GPU_ANIMATION_UNREADABLE ||
        !btbh_gpu_animation_reserve(
            (void **)&library->values,
            library->value_count,
            capacity,
            sizeof(*library->values)
        )) {
        return false;
    }
    float *values = calloc(count * component_count, sizeof(float));
    if (values == NULL) {
        return false;
    }
    bool readable = true;
    for (size_t element = 0u; element < count; element += 1u) {
        if (!cgltf_accessor_read_float(
                output,
                element,
                &values[element * component_count],
                component_count
            )) {
            readable = false;
            break;
        }
    }
    if (!readable) {
        free(values);
        values = NULL;
    } else {
        library->decoded_bytes += count * component_count * sizeof(float);
    }
    BTBHGPUAnimationValues *entry = &library->values[library->value_count];
    entry->accessor = output;
    entry->values = values;
    entry->component_count = component_count;
    entry->readable = readable;
    *index = library->value_count;
    library->value_count += 1u;
    return true;
}

/* One clip's tracks (`clip` zeroed). A channel that sampling skips (no target node, a path other than translation,
   rotation and scale) has none. `times_by_accessor` and `values_by_accessor` (two a accessor: three and four
   components) map the accessors decoded so far. False when memory runs out. */
static bool btbh_gpu_animation_decode_clip(
    BTBHGPUAnimationLibrary *library,
    const cgltf_animation *animation,
    BTBHGPUAnimationClip *clip,
    uint32_t *times_by_accessor,
    uint32_t *values_by_accessor,
    uint32_t *key_time_capacity,
    uint32_t *value_capacity
) {
    const cgltf_data *data = library->data;
    clip->valid = true;
    if (animation->channels_count == 0u) {
        return true;
    }
    if (animation->channels_count > UINT32_MAX ||
        animation->channels_count > SIZE_MAX / sizeof(*clip->tracks)) {
        return false;
    }
    clip->tracks = malloc(animation->channels_count * sizeof(*clip->tracks));
    clip->time_sets = malloc(animation->channels_count * sizeof(*clip->time_sets));
    if (clip->tracks == NULL || clip->time_sets == NULL) {
        return false;
    }
    library->decoded_bytes += animation->channels_count *
        (sizeof(*clip->tracks) + sizeof(*clip->time_sets));
    for (cgltf_size channel_index = 0u;
         channel_index < animation->channels_count;
         channel_index += 1u) {
        const cgltf_animation_channel *channel =
            &animation->channels[channel_index];
        if (channel->target_node == NULL) {
            continue;
        }
        const ptrdiff_t node_index = channel->target_node - data->nodes;
        if (node_index < 0 || (cgltf_size)node_index >= data->nodes_count) {
            clip->valid = false;
            return true;
        }
        uint8_t path = 0u;
        uint32_t component_count = 0u;
        switch (channel->target_path) {
            case cgltf_animation_path_type_translation:
                path = BTBH_GPU_ANIMATION_PATH_TRANSLATION;
                component_count = 3u;
                break;
            case cgltf_animation_path_type_rotation:
                path = BTBH_GPU_ANIMATION_PATH_ROTATION;
                component_count = 4u;
                break;
            case cgltf_animation_path_type_scale:
                path = BTBH_GPU_ANIMATION_PATH_SCALE;
                component_count = 3u;
                break;
            case cgltf_animation_path_type_weights:
            case cgltf_animation_path_type_invalid:
            case cgltf_animation_path_type_max_enum:
            default:
                continue;
        }
        const cgltf_animation_sampler *sampler = channel->sampler;
        if (sampler == NULL ||
            sampler->input == NULL ||
            sampler->output == NULL ||
            sampler->input->count == 0u) {
            clip->valid = false;
            return true;
        }
        const uint8_t interpolation =
            sampler->interpolation == cgltf_interpolation_type_step
                ? BTBH_GPU_ANIMATION_STEP
                : sampler->interpolation ==
                        cgltf_interpolation_type_cubic_spline
                    ? BTBH_GPU_ANIMATION_CUBIC_SPLINE
                    : BTBH_GPU_ANIMATION_LINEAR;
        /* Every read stays inside the output: one element a key, three for a cubic spline (cgltf_validate checks it,
           so this only guards the arrays). */
        const size_t elements_per_key =
            interpolation == BTBH_GPU_ANIMATION_CUBIC_SPLINE ? 3u : 1u;
        if (sampler->input->count > SIZE_MAX / elements_per_key ||
            sampler->output->count <
                sampler->input->count * elements_per_key) {
            clip->valid = false;
            return true;
        }

        const size_t input_index = (size_t)(sampler->input - data->accessors);
        uint32_t times = times_by_accessor[input_index];
        if (times == BTBH_GPU_ANIMATION_NOT_DECODED) {
            if (!btbh_gpu_animation_decode_key_times(
                    library,
                    sampler->input,
                    key_time_capacity,
                    &times
                )) {
                return false;
            }
            times_by_accessor[input_index] = times;
        }
        const size_t output_index = (size_t)(sampler->output - data->accessors);
        uint32_t *values_slot =
            &values_by_accessor[output_index * 2u + (component_count == 4u ? 1u : 0u)];
        if (*values_slot == BTBH_GPU_ANIMATION_NOT_DECODED &&
            !btbh_gpu_animation_decode_values(
                library,
                sampler->output,
                component_count,
                value_capacity,
                values_slot
            )) {
            return false;
        }
        if (times == BTBH_GPU_ANIMATION_UNREADABLE ||
            !library->values[*values_slot].readable) {
            clip->valid = false;
            return true;
        }

        uint32_t time_slot = 0u;
        while (time_slot < clip->time_slot_count &&
               clip->time_sets[time_slot] != times) {
            time_slot += 1u;
        }
        if (time_slot == clip->time_slot_count) {
            clip->time_sets[time_slot] = times;
            clip->time_slot_count += 1u;
        }
        BTBHGPUAnimationTrack *track = &clip->tracks[clip->track_count];
        track->values = library->values[*values_slot].values;
        track->node = (size_t)node_index;
        track->time_slot = time_slot;
        track->component_count = (uint8_t)component_count;
        /* An accessor without a buffer view reads as zeros, all component_count of them; otherwise a read writes the
           accessor's own components (fewer than the path's for a narrower output; never more, or it fails). */
        track->written = sampler->output->buffer_view == NULL
            ? (uint8_t)component_count
            : (uint8_t)cgltf_num_components(sampler->output->type);
        track->interpolation = interpolation;
        track->path = path;
        clip->track_count += 1u;
    }
    return true;
}

/* Decodes what sampling reads (`library->data` loaded and validated). Only running out of memory fails: an accessor
   that can't be read marks its clip or skin, whose samples fail as they did. */
static bool btbh_gpu_animation_library_decode(BTBHGPUAnimationLibrary *library) {
    const cgltf_data *data = library->data;
    const size_t node_count = data->nodes_count;
    if (node_count > SIZE_MAX / (sizeof(float) * 4u) ||
        data->accessors_count > SIZE_MAX / (sizeof(uint32_t) * 3u) ||
        data->animations_count > SIZE_MAX / sizeof(*library->clips) ||
        data->skins_count > SIZE_MAX / sizeof(*library->skins)) {
        return false;
    }
    if (node_count > 0u) {
        library->rest_translations = malloc(node_count * 3u * sizeof(float));
        library->rest_rotations = malloc(node_count * 4u * sizeof(float));
        library->rest_scales = malloc(node_count * 3u * sizeof(float));
        if (library->rest_translations == NULL ||
            library->rest_rotations == NULL ||
            library->rest_scales == NULL) {
            return false;
        }
        library->decoded_bytes += node_count * 10u * sizeof(float);
    }
    for (size_t index = 0u; index < node_count; index += 1u) {
        const cgltf_node *node = &data->nodes[index];
        float *translation = &library->rest_translations[index * 3u];
        float *rotation = &library->rest_rotations[index * 4u];
        float *scale = &library->rest_scales[index * 3u];
        (void)memset(translation, 0, sizeof(float) * 3u);
        (void)memset(rotation, 0, sizeof(float) * 4u);
        (void)memset(scale, 0, sizeof(float) * 3u);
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

    if (data->skins_count > 0u) {
        library->skins = calloc(data->skins_count, sizeof(*library->skins));
        if (library->skins == NULL) {
            return false;
        }
        library->decoded_bytes += data->skins_count * sizeof(*library->skins);
    }
    for (cgltf_size skin_index = 0u;
         skin_index < data->skins_count;
         skin_index += 1u) {
        const cgltf_skin *skin = &data->skins[skin_index];
        BTBHGPUAnimationSkin *decoded = &library->skins[skin_index];
        decoded->valid = true;
        const size_t joint_count = skin->joints_count;
        if (joint_count == 0u) {
            continue;
        }
        if (joint_count > SIZE_MAX / (sizeof(float) * 16u)) {
            return false;
        }
        decoded->joint_nodes = malloc(joint_count * sizeof(size_t));
        if (decoded->joint_nodes == NULL) {
            return false;
        }
        library->decoded_bytes += joint_count * sizeof(size_t);
        for (size_t joint = 0u; decoded->valid && joint < joint_count; joint += 1u) {
            const ptrdiff_t node_index = skin->joints[joint] - data->nodes;
            if (node_index < 0 || (cgltf_size)node_index >= node_count) {
                decoded->valid = false;
            } else {
                decoded->joint_nodes[joint] = (size_t)node_index;
            }
        }
        /* Fewer inverse binds than joints (cgltf_validate doesn't check skins): the skin can't be read, rather than
           read past its accessor (0.15.0 read past it when it sampled the skin). */
        if (decoded->valid &&
            skin->inverse_bind_matrices != NULL &&
            skin->inverse_bind_matrices->count < joint_count) {
            decoded->valid = false;
        }
        if (decoded->valid && skin->inverse_bind_matrices != NULL) {
            decoded->inverse_binds = calloc(joint_count * 16u, sizeof(float));
            if (decoded->inverse_binds == NULL) {
                return false;
            }
            library->decoded_bytes += joint_count * 16u * sizeof(float);
            for (size_t joint = 0u; decoded->valid && joint < joint_count; joint += 1u) {
                decoded->valid = cgltf_accessor_read_float(
                    skin->inverse_bind_matrices,
                    joint,
                    &decoded->inverse_binds[joint * 16u],
                    16u
                );
            }
        }
    }

    library->clips = calloc(data->animations_count, sizeof(*library->clips));
    if (library->clips == NULL) {
        return false;
    }
    library->decoded_bytes += data->animations_count * sizeof(*library->clips);
    uint32_t *accessor_maps = NULL;
    if (data->accessors_count > 0u) {
        accessor_maps = malloc(data->accessors_count * 3u * sizeof(uint32_t));
        if (accessor_maps == NULL) {
            return false;
        }
        for (size_t index = 0u; index < data->accessors_count * 3u; index += 1u) {
            accessor_maps[index] = BTBH_GPU_ANIMATION_NOT_DECODED;
        }
    }
    uint32_t key_time_capacity = 0u;
    uint32_t value_capacity = 0u;
    bool decoded = true;
    for (cgltf_size animation_index = 0u;
         decoded && animation_index < data->animations_count;
         animation_index += 1u) {
        BTBHGPUAnimationClip *clip = &library->clips[animation_index];
        decoded = btbh_gpu_animation_decode_clip(
            library,
            &data->animations[animation_index],
            clip,
            accessor_maps,
            accessor_maps + data->accessors_count,
            &key_time_capacity,
            &value_capacity
        );
        if (clip->time_slot_count > library->max_time_slots) {
            library->max_time_slots = clip->time_slot_count;
        }
    }
    free(accessor_maps);
    library->decoded_bytes += (size_t)key_time_capacity * sizeof(*library->key_times) +
        (size_t)value_capacity * sizeof(*library->values);
    return decoded;
}

static BTBHGPUAnimationLibrary *btbh_gpu_animation_library_load_body(
    const char *path,
    BTBHGPUAnimationLibraryReport *report
);

/* (Since 0.27.0 a load call of the load log, BTBH_GPU_LOG_LOADS.) */
BTBHGPUAnimationLibrary *btbh_gpu_animation_library_load(
    const char *path,
    BTBHGPUAnimationLibraryReport *report
) {
    BTBHGPULoadScope load_scope;
    btbh_gpu_load_scope_begin(&load_scope, BTBH_GPU_LOAD_CALL_ANIMATIONS, path);
    BTBHGPUAnimationLibrary *library = btbh_gpu_animation_library_load_body(path, report);
    btbh_gpu_load_scope_end(&load_scope, library != NULL);
    return library;
}

static BTBHGPUAnimationLibrary *btbh_gpu_animation_library_load_body(
    const char *path,
    BTBHGPUAnimationLibraryReport *report
) {
    if (path == NULL || report == NULL) {
        return NULL;
    }
    memset(report, 0, sizeof(*report));
    cgltf_options options = {0};
    options.file.read = btbh_gpu_model_file_read;
    options.file.release = btbh_gpu_model_file_release;
    cgltf_data *data = NULL;
    cgltf_result result = btbh_gpu_model_parse(&options, path, &data);
    if (
        result != cgltf_result_success ||
        data == NULL ||
        data->animations_count == 0 ||
        data->animations_count > UINT32_MAX
    ) {
        cgltf_free(data);
        report->result = BTBH_GPU_DEVICE_FAILURE;
        (void) snprintf(
            report->message,
            sizeof(report->message),
            "%s",
            "Could not load glTF animation clips"
        );
        return NULL;
    }
    BTBHGPUAnimationLibrary *library = calloc(1, sizeof(*library));
    if (library == NULL) {
        cgltf_free(data);
        report->result = BTBH_GPU_DEVICE_FAILURE;
        (void) snprintf(
            report->message,
            sizeof(report->message),
            "%s",
            "Could not allocate animation library"
        );
        return NULL;
    }
    library->data = data;
    library->serial = btbh_gpu_animation_next_serial();
    const uint64_t decode_since = btbh_gpu_load_clock();
    const bool decoded = btbh_gpu_animation_library_decode(library);
    btbh_gpu_load_step(BTBH_GPU_LOAD_STEP_ANIMATION_DECODE, decode_since, 0u, 0u);
    if (!decoded) {
        btbh_gpu_animation_library_free_decoded(library);
        cgltf_free(data);
        free(library);
        report->result = BTBH_GPU_DEVICE_FAILURE;
        (void) snprintf(
            report->message,
            sizeof(report->message),
            "%s",
            "Could not allocate animation library"
        );
        return NULL;
    }
    report->result = BTBH_GPU_OK;
    report->animation_count = (uint32_t) data->animations_count;
    return library;
}

float btbh_gpu_animation_library_duration(
    const BTBHGPUAnimationLibrary *library,
    uint32_t animation_index
) {
    if (
        library == NULL ||
        library->data == NULL ||
        animation_index >= library->data->animations_count
    ) {
        return 0.0f;
    }
    const cgltf_animation *animation =
        &library->data->animations[animation_index];
    float duration = 0.0f;
    for (cgltf_size index = 0; index < animation->samplers_count; ++index) {
        const cgltf_accessor *input = animation->samplers[index].input;
        if (input == NULL || input->count == 0) {
            continue;
        }
        float final_time = 0.0f;
        if (input->has_max) {
            final_time = input->max[0];
        } else if (!cgltf_accessor_read_float(
            input,
            input->count - 1,
            &final_time,
            1
        )) {
            if (input->count > SIZE_MAX / sizeof(cgltf_float)) {
                continue;
            }
            cgltf_float *times = malloc(input->count * sizeof(*times));
            if (times == NULL) {
                continue;
            }
            const cgltf_size unpacked = cgltf_accessor_unpack_floats(
                input,
                times,
                input->count
            );
            if (unpacked == input->count) {
                final_time = times[input->count - 1];
            }
            free(times);
        }
        if (isfinite(final_time) && final_time > duration) {
            duration = final_time;
        }
    }
    return duration;
}

/* Where a time falls among a set of key times (btbh_gpu_animation_find_segment). */
enum {
    /* At or before the first key, or from the last on: that key's value as it is. */
    BTBH_GPU_ANIMATION_SEGMENT_KEY = 0,
    /* Between two keys whose upper doesn't come after its lower: the lower key's value. */
    BTBH_GPU_ANIMATION_SEGMENT_HOLD = 1,
    /* Between two keys: interpolated over `interval` at `amount`. */
    BTBH_GPU_ANIMATION_SEGMENT_BETWEEN = 2
};

typedef struct BTBHGPUAnimationSegment {
    size_t lower;
    size_t upper;
    float interval;
    float amount;
    uint32_t kind;
} BTBHGPUAnimationSegment;

/* Where `time` falls among `keys`, found with the comparisons sampling ran on cgltf's reader: the first and last keys,
   then a binary search for the last key at or before the time. It depends on the times alone, so the channels that
   share them share it. */
static void btbh_gpu_animation_find_segment(
    const BTBHGPUAnimationKeyTimes *keys,
    float time,
    BTBHGPUAnimationSegment *segment
) {
    const float *times = keys->times;
    const size_t key_count = keys->count;
    const float first_time = times[0];
    const float last_time = times[key_count - 1u];
    segment->kind = BTBH_GPU_ANIMATION_SEGMENT_KEY;
    segment->interval = 0.0f;
    segment->amount = 0.0f;
    if (key_count == 1u || time <= first_time) {
        segment->lower = 0u;
        segment->upper = 0u;
        return;
    }
    if (time >= last_time) {
        segment->lower = key_count - 1u;
        segment->upper = key_count - 1u;
        return;
    }
    size_t lower = 0u;
    size_t upper = key_count - 1u;
    while (upper - lower > 1u) {
        const size_t middle = lower + (upper - lower) / 2u;
        if (time < times[middle]) {
            upper = middle;
        } else {
            lower = middle;
        }
    }
    const float lower_time = times[lower];
    const float upper_time = times[upper];
    segment->lower = lower;
    segment->upper = upper;
    if (upper_time <= lower_time) {
        segment->kind = BTBH_GPU_ANIMATION_SEGMENT_HOLD;
        return;
    }
    const float interval = upper_time - lower_time;
    const float amount = (time - lower_time) / interval;
    segment->kind = BTBH_GPU_ANIMATION_SEGMENT_BETWEEN;
    segment->interval = interval;
    segment->amount = amount;
}

/* A track's value at `segment` into `value`, as sampling computed it from cgltf's reader: a key's value writes the
   floats its read wrote (the rest of `value` keeps what it held); a step or a hold the lower key's components; a cubic
   spline the Hermite curve through the lower key's value and out-tangent and the upper's value and in-tangent; a
   rotation the shortest slerp; anything else the linear blend. */
static void btbh_gpu_animation_track_sample(
    const BTBHGPUAnimationTrack *track,
    const BTBHGPUAnimationSegment *segment,
    float *value
) {
    const size_t component_count = track->component_count;
    const bool cubic =
        track->interpolation == BTBH_GPU_ANIMATION_CUBIC_SPLINE;
    /* A key's value: element key (key * 3 + 1 among a cubic spline's in-tangent, value and out-tangent). */
    const size_t elements_per_key = cubic ? 3u : 1u;
    const size_t value_element = cubic ? 1u : 0u;
    const float *lower_value = &track->values[
        (segment->lower * elements_per_key + value_element) * component_count
    ];
    if (segment->kind == BTBH_GPU_ANIMATION_SEGMENT_KEY) {
        (void)memcpy(value, lower_value, track->written * sizeof(float));
        return;
    }
    if (track->interpolation == BTBH_GPU_ANIMATION_STEP ||
        segment->kind == BTBH_GPU_ANIMATION_SEGMENT_HOLD) {
        (void)memcpy(value, lower_value, component_count * sizeof(float));
        return;
    }
    const float *upper_value = &track->values[
        (segment->upper * elements_per_key + value_element) * component_count
    ];
    const float interval = segment->interval;
    const float amount = segment->amount;
    if (cubic) {
        const float *lower_tangent =
            &track->values[(segment->lower * 3u + 2u) * component_count];
        const float *upper_tangent =
            &track->values[(segment->upper * 3u) * component_count];
        const float amount2 = amount * amount;
        const float amount3 = amount2 * amount;
        const float h00 = 2.0f * amount3 - 3.0f * amount2 + 1.0f;
        const float h10 = amount3 - 2.0f * amount2 + amount;
        const float h01 = -2.0f * amount3 + 3.0f * amount2;
        const float h11 = amount3 - amount2;
        for (size_t component = 0u;
             component < component_count;
             component += 1u) {
            value[component] =
                h00 * lower_value[component] +
                h10 * interval * lower_tangent[component] +
                h01 * upper_value[component] +
                h11 * interval * upper_tangent[component];
        }
    } else if (
        track->path == BTBH_GPU_ANIMATION_PATH_ROTATION &&
        component_count == 4u
    ) {
        btbh_gpu_animation_slerp_shortest(
            lower_value,
            upper_value,
            amount,
            value
        );
    } else {
        for (size_t component = 0u;
             component < component_count;
             component += 1u) {
            value[component] =
                lower_value[component] +
                (upper_value[component] - lower_value[component]) *
                    amount;
        }
    }
}

static void btbh_gpu_animation_normalize_quaternion(float rotation[4]) {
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

static void btbh_gpu_animation_matrix_srt_quaternion(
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

void btbh_gpu_animation_slerp_shortest(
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
        btbh_gpu_animation_normalize_quaternion(output);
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

static void btbh_gpu_animation_multiply_matrix(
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

static bool btbh_gpu_animation_world_matrix(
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
            !btbh_gpu_animation_world_matrix(
                data,
                local_matrices,
                world_matrices,
                states,
                (cgltf_size)parent_index
            )
        ) {
            return false;
        }
        btbh_gpu_animation_multiply_matrix(
            &world_matrices[(cgltf_size)parent_index * 16u],
            local,
            world
        );
    }
    states[node_index] = 2u;
    return true;
}

uint32_t btbh_gpu_animation_library_skin_joint_count(
    const BTBHGPUAnimationLibrary *library,
    uint32_t skin_index
) {
    if (
        library == NULL ||
        library->data == NULL ||
        skin_index >= library->data->skins_count ||
        library->data->skins[skin_index].joints_count > UINT32_MAX
    ) {
        return 0u;
    }
    return (uint32_t)library->data->skins[skin_index].joints_count;
}

/* The skeleton queries (since 0.30.0, RFC 0027): the glTF's own nodes and skins, by its indices. */
uint32_t btbh_gpu_animation_library_node_count(
    const BTBHGPUAnimationLibrary *library
) {
    if (
        library == NULL ||
        library->data == NULL ||
        library->data->nodes_count > UINT32_MAX
    ) {
        return 0u;
    }
    return (uint32_t)library->data->nodes_count;
}

const char *btbh_gpu_animation_library_node_name(
    const BTBHGPUAnimationLibrary *library,
    uint32_t node_index
) {
    if (
        library == NULL ||
        library->data == NULL ||
        node_index >= library->data->nodes_count
    ) {
        return NULL;
    }
    return library->data->nodes[node_index].name;
}

/* A node of the library's as an index, or -1 when it isn't one of them (or doesn't fit). */
static int32_t btbh_gpu_animation_library_node_index(
    const BTBHGPUAnimationLibrary *library,
    const cgltf_node *node
) {
    if (node == NULL) {
        return -1;
    }
    const ptrdiff_t index = node - library->data->nodes;
    if (
        index < 0 ||
        (cgltf_size)index >= library->data->nodes_count ||
        index > (ptrdiff_t)INT32_MAX
    ) {
        return -1;
    }
    return (int32_t)index;
}

int32_t btbh_gpu_animation_library_node_parent(
    const BTBHGPUAnimationLibrary *library,
    uint32_t node_index
) {
    if (
        library == NULL ||
        library->data == NULL ||
        node_index >= library->data->nodes_count
    ) {
        return -1;
    }
    return btbh_gpu_animation_library_node_index(
        library,
        library->data->nodes[node_index].parent
    );
}

uint32_t btbh_gpu_animation_library_skin_count(
    const BTBHGPUAnimationLibrary *library
) {
    if (
        library == NULL ||
        library->data == NULL ||
        library->data->skins_count > UINT32_MAX
    ) {
        return 0u;
    }
    return (uint32_t)library->data->skins_count;
}

int32_t btbh_gpu_animation_library_skin_joint_node(
    const BTBHGPUAnimationLibrary *library,
    uint32_t skin_index,
    uint32_t joint_index
) {
    if (
        library == NULL ||
        library->data == NULL ||
        skin_index >= library->data->skins_count ||
        joint_index >= library->data->skins[skin_index].joints_count
    ) {
        return -1;
    }
    return btbh_gpu_animation_library_node_index(
        library,
        library->data->skins[skin_index].joints[joint_index]
    );
}

/* The clip's local transforms at `time` into translations, rotations and scales (3, 4 and 3 floats a node), starting
   from the nodes' rest transforms; animated_nodes marks the nodes a channel set. `segments` has a place for each of
   the clip's time slots. */
static bool btbh_gpu_animation_sample_local_transforms(
    const BTBHGPUAnimationLibrary *library,
    uint32_t animation_index,
    float time,
    float *translations,
    float *rotations,
    float *scales,
    uint8_t *animated_nodes,
    BTBHGPUAnimationSegment *segments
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
    const size_t node_count = library->data->nodes_count;
    if (node_count > 0u) {
        (void)memcpy(
            translations,
            library->rest_translations,
            node_count * 3u * sizeof(float)
        );
        (void)memcpy(
            rotations,
            library->rest_rotations,
            node_count * 4u * sizeof(float)
        );
        (void)memcpy(
            scales,
            library->rest_scales,
            node_count * 3u * sizeof(float)
        );
        (void)memset(animated_nodes, 0, node_count * sizeof(uint8_t));
    }

    const BTBHGPUAnimationClip *clip = &library->clips[animation_index];
    if (!clip->valid) {
        return false;
    }
    for (uint32_t slot = 0u; slot < clip->time_slot_count; slot += 1u) {
        btbh_gpu_animation_find_segment(
            &library->key_times[clip->time_sets[slot]],
            time,
            &segments[slot]
        );
    }
    for (uint32_t index = 0u; index < clip->track_count; index += 1u) {
        const BTBHGPUAnimationTrack *track = &clip->tracks[index];
        float *target =
            track->path == BTBH_GPU_ANIMATION_PATH_ROTATION
                ? &rotations[track->node * 4u]
                : track->path == BTBH_GPU_ANIMATION_PATH_TRANSLATION
                    ? &translations[track->node * 3u]
                    : &scales[track->node * 3u];
        btbh_gpu_animation_track_sample(
            track,
            &segments[track->time_slot],
            target
        );
        animated_nodes[track->node] = 1u;
        if (track->path == BTBH_GPU_ANIMATION_PATH_ROTATION) {
            btbh_gpu_animation_normalize_quaternion(target);
        }
    }
    return true;
}

/* Every node's local and world matrix from the blended local transforms (local_matrices, world_matrices and states have
   room for every node): a node with a matrix that no sample animates keeps its matrix, every other node takes its
   translation, rotation and scale; a node's world matrix is its parent's times its local matrix. False when the
   library has no nodes or a node's parents can't be composed. (Since 0.31.0 the skin palettes and the skeleton
   transform queries both build their matrices here.) */
static bool btbh_gpu_animation_build_world_matrices(
    const BTBHGPUAnimationLibrary *library,
    const float *translations,
    const float *rotations,
    const float *scales,
    const uint8_t *animated_nodes,
    float *local_matrices,
    float *world_matrices,
    uint8_t *states
) {
    const cgltf_data *data = library->data;
    if (
        data->nodes_count == 0u ||
        data->nodes_count > SIZE_MAX / (sizeof(float) * 16u)
    ) {
        return false;
    }
    (void)memset(states, 0, data->nodes_count * sizeof(uint8_t));
    for (cgltf_size index = 0u; index < data->nodes_count; index += 1u) {
        const cgltf_node *node = &data->nodes[index];
        float *local = &local_matrices[index * 16u];
        if (node->has_matrix && animated_nodes[index] == 0u) {
            (void)memcpy(local, node->matrix, sizeof(float) * 16u);
        } else {
            btbh_gpu_animation_matrix_srt_quaternion(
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
        valid = btbh_gpu_animation_world_matrix(
            data,
            local_matrices,
            world_matrices,
            states,
            index
        );
    }
    return valid;
}

/* The skin's palette from the blended local transforms: every node's local and world matrix (local_matrices,
   world_matrices and states have room for every node), then each joint's world matrix times its inverse bind. */
static bool btbh_gpu_animation_build_skin_matrices(
    const BTBHGPUAnimationLibrary *library,
    uint32_t skin_index,
    const float *translations,
    const float *rotations,
    const float *scales,
    const uint8_t *animated_nodes,
    float *local_matrices,
    float *world_matrices,
    uint8_t *states,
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
    bool valid = btbh_gpu_animation_build_world_matrices(
        library,
        translations,
        rotations,
        scales,
        animated_nodes,
        local_matrices,
        world_matrices,
        states
    );

    static const float identity[16] = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    };
    const BTBHGPUAnimationSkin *decoded = &library->skins[skin_index];
    valid = valid && decoded->valid;
    for (cgltf_size joint_index = 0u;
         valid && joint_index < skin->joints_count;
         joint_index += 1u) {
        const size_t node_index = decoded->joint_nodes[joint_index];
        const float *inverse_bind = decoded->inverse_binds != NULL
            ? &decoded->inverse_binds[joint_index * 16u]
            : identity;
        btbh_gpu_animation_multiply_matrix(
            &world_matrices[node_index * 16u],
            inverse_bind,
            &matrices[joint_index * 16u]
        );
    }
    return valid;
}

/* What a blend's local transforms are built into (since 0.31.0): the skin's palette (`matrices` set, room for
   matrix_capacity matrices), or the world matrices of node_count nodes from first_node on (`matrices` NULL: 16 floats a
   node into `world_output`; one node, or every node). Both come from btbh_gpu_animation_build_world_matrices, so a
   joint's palette matrix is its node's world matrix times its inverse bind, to the bit. Either is written only when it
   is made. */
typedef struct BTBHGPUAnimationTarget {
    uint32_t skin_index;
    float *matrices;
    uint32_t matrix_capacity;
    uint32_t first_node;
    uint32_t node_count;
    float *world_output;
} BTBHGPUAnimationTarget;

/* The palette's target, as the palette calls took their arguments before 0.31.0. */
static BTBHGPUAnimationTarget btbh_gpu_animation_palette_target(
    uint32_t skin_index,
    float *matrices,
    uint32_t matrix_capacity
) {
    const BTBHGPUAnimationTarget target = {skin_index, matrices, matrix_capacity, 0u, 0u, NULL};
    return target;
}

static BTBHGPUAnimationTarget btbh_gpu_animation_nodes_target(
    uint32_t first_node,
    uint32_t node_count,
    float *world_output
) {
    const BTBHGPUAnimationTarget target = {0u, NULL, 0u, first_node, node_count, world_output};
    return target;
}

/* A palette's skin is one of the library's (the palette calls' check before 0.31.0); world matrices' nodes are. */
static bool btbh_gpu_animation_target_valid(
    const cgltf_data *data,
    const BTBHGPUAnimationTarget *target
) {
    if (target == NULL) {
        return false;
    }
    return target->matrices != NULL
        ? target->skin_index < data->skins_count
        : target->world_output != NULL &&
            target->node_count > 0u &&
            target->first_node < data->nodes_count &&
            target->node_count <= data->nodes_count - target->first_node;
}

/* The target from the blended local transforms: the skin's palette (btbh_gpu_animation_build_skin_matrices), or every
   node's world matrix and then the target's nodes' copied out. */
static bool btbh_gpu_animation_build_target(
    const BTBHGPUAnimationLibrary *library,
    const BTBHGPUAnimationTarget *target,
    const float *translations,
    const float *rotations,
    const float *scales,
    const uint8_t *animated_nodes,
    float *local_matrices,
    float *world_matrices,
    uint8_t *states
) {
    if (target->matrices != NULL) {
        return btbh_gpu_animation_build_skin_matrices(
            library,
            target->skin_index,
            translations,
            rotations,
            scales,
            animated_nodes,
            local_matrices,
            world_matrices,
            states,
            target->matrices,
            target->matrix_capacity
        );
    }
    if (!btbh_gpu_animation_build_world_matrices(
            library,
            translations,
            rotations,
            scales,
            animated_nodes,
            local_matrices,
            world_matrices,
            states
        )) {
        return false;
    }
    (void)memcpy(
        target->world_output,
        &world_matrices[(size_t)target->first_node * 16u],
        (size_t)target->node_count * 16u * sizeof(float)
    );
    return true;
}

/* The floats a blended sample's scratch holds a node: the blend's translation, rotation and scale and its rotation
   weight, one sample's translation, rotation and scale, and the local and world matrices. */
#define BTBH_GPU_ANIMATION_SCRATCH_FLOATS_PER_NODE (3u + 4u + 3u + 1u + 3u + 4u + 3u + 16u + 16u)

/* The parts a pose's overrides take (BTBHGPUAnimationPose.override_parts). */
#define BTBH_GPU_ANIMATION_OVERRIDE_TRANSLATION 1u
#define BTBH_GPU_ANIMATION_OVERRIDE_ROTATION 2u
#define BTBH_GPU_ANIMATION_OVERRIDE_SCALE 4u

/* Since 0.46.0: the pose's host-set local transforms (btbh_gpu_animation_pose_set_node_overrides) over the blended
   ones: each listed node's parts copied in, and the node marked animated, so a node with a matrix is posed from its
   parts as well. A NULL pose, or one without overrides, changes nothing. */
static void btbh_gpu_animation_pose_apply_overrides(
    const BTBHGPUAnimationPose *pose,
    float *translations,
    float *rotations,
    float *scales,
    uint8_t *animated_nodes
) {
    if (pose == NULL || pose->override_count == 0u) {
        return;
    }
    for (uint32_t index = 0u; index < pose->override_count; index += 1u) {
        const size_t node = pose->override_nodes[index];
        const float *values = &pose->override_values[(size_t)index * 10u];
        if ((pose->override_parts & BTBH_GPU_ANIMATION_OVERRIDE_TRANSLATION) != 0u) {
            (void)memcpy(&translations[node * 3u], values, 3u * sizeof(float));
        }
        if ((pose->override_parts & BTBH_GPU_ANIMATION_OVERRIDE_ROTATION) != 0u) {
            (void)memcpy(&rotations[node * 4u], values + 3u, 4u * sizeof(float));
        }
        if ((pose->override_parts & BTBH_GPU_ANIMATION_OVERRIDE_SCALE) != 0u) {
            (void)memcpy(&scales[node * 3u], values + 7u, 3u * sizeof(float));
        }
        animated_nodes[node] = 1u;
    }
}

/* The samples' blend (each by its weight over theirs: translations and scales summed, the rotation by the running
   shortest slerp) built into the target: a skin's palette, or since 0.31.0 a node's world matrix. Since 0.46.0 with
   the pose's overrides over the blend (pose NULL: a library's sample, none). */
static bool btbh_gpu_animation_library_sample_blended(
    const BTBHGPUAnimationLibrary *library,
    const uint32_t *animation_indices,
    const float *animation_times,
    const float *animation_weights,
    uint32_t sample_count,
    const BTBHGPUAnimationPose *pose,
    const BTBHGPUAnimationTarget *target
) {
    if (
        library == NULL ||
        library->data == NULL ||
        animation_indices == NULL ||
        animation_times == NULL ||
        animation_weights == NULL ||
        sample_count == 0u ||
        !btbh_gpu_animation_target_valid(library->data, target)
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

    /* One block: the clip's segments, then the floats, then three bytes a node (the blend's animated nodes, one
       sample's, the world matrices' states). */
    const size_t node_count = data->nodes_count;
    const size_t node_bytes =
        BTBH_GPU_ANIMATION_SCRATCH_FLOATS_PER_NODE * sizeof(float) + 3u;
    const size_t segment_bytes =
        (size_t)library->max_time_slots * sizeof(BTBHGPUAnimationSegment);
    if (node_count > (SIZE_MAX - segment_bytes) / node_bytes) {
        return false;
    }
    uint8_t *scratch = malloc(segment_bytes + node_count * node_bytes);
    if (scratch == NULL) {
        return false;
    }
    BTBHGPUAnimationSegment *segments = (BTBHGPUAnimationSegment *)scratch;
    float *translations = (float *)(scratch + segment_bytes);
    float *rotations = translations + node_count * 3u;
    float *scales = rotations + node_count * 4u;
    float *rotation_weight_sums = scales + node_count * 3u;
    float *sample_translations = rotation_weight_sums + node_count;
    float *sample_rotations = sample_translations + node_count * 3u;
    float *sample_scales = sample_rotations + node_count * 4u;
    float *local_matrices = sample_scales + node_count * 3u;
    float *world_matrices = local_matrices + node_count * 16u;
    uint8_t *animated_nodes = (uint8_t *)(world_matrices + node_count * 16u);
    uint8_t *sample_animated_nodes = animated_nodes + node_count;
    uint8_t *states = sample_animated_nodes + node_count;
    /* The blend's sums start at zero: translations, rotations, scales and the rotation weights. */
    (void)memset(translations, 0, node_count * 11u * sizeof(float));
    (void)memset(animated_nodes, 0, node_count * sizeof(uint8_t));

    bool valid = true;
    for (uint32_t sample = 0u;
         valid && sample < sample_count;
         sample += 1u) {
        valid = btbh_gpu_animation_sample_local_transforms(
            library,
            animation_indices[sample],
            animation_times[sample],
            sample_translations,
            sample_rotations,
            sample_scales,
            sample_animated_nodes,
            segments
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
                    btbh_gpu_animation_slerp_shortest(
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
        btbh_gpu_animation_pose_apply_overrides(pose, translations, rotations, scales, animated_nodes);
        valid = btbh_gpu_animation_build_target(
            library,
            target,
            translations,
            rotations,
            scales,
            animated_nodes,
            local_matrices,
            world_matrices,
            states
        );
    }
    free(scratch);
    return valid;
}

bool btbh_gpu_animation_library_sample_skin(
    const BTBHGPUAnimationLibrary *library,
    uint32_t animation_index,
    float time,
    uint32_t skin_index,
    float *matrices,
    uint32_t matrix_capacity
) {
    const float weight = 1.0f;
    const BTBHGPUAnimationTarget target =
        btbh_gpu_animation_palette_target(skin_index, matrices, matrix_capacity);
    return btbh_gpu_animation_library_sample_blended(
        library,
        &animation_index,
        &time,
        &weight,
        1u,
        NULL,
        &target
    );
}

/* ------------------------------------------------- Skeleton transforms (since 0.31.0) */

uint8_t btbh_gpu_animation_library_node_rest_transform(
    const BTBHGPUAnimationLibrary *library,
    uint32_t node_index,
    float translation[3],
    float rotation[4],
    float scale[3]
) {
    if (
        library == NULL ||
        library->data == NULL ||
        node_index >= library->data->nodes_count ||
        translation == NULL ||
        rotation == NULL ||
        scale == NULL
    ) {
        return 0u;
    }
    /* The decoded rest arrays the samples start from (btbh_gpu_animation_library_decode). */
    (void)memcpy(translation, &library->rest_translations[(size_t)node_index * 3u], sizeof(float) * 3u);
    (void)memcpy(rotation, &library->rest_rotations[(size_t)node_index * 4u], sizeof(float) * 4u);
    (void)memcpy(scale, &library->rest_scales[(size_t)node_index * 3u], sizeof(float) * 3u);
    return 1u;
}

/* The rest pose built into the target: every node's rest transform, none animated (a node with a matrix keeps it). */
static bool btbh_gpu_animation_library_build_rest(
    const BTBHGPUAnimationLibrary *library,
    const BTBHGPUAnimationTarget *target
) {
    const size_t node_count = library->data->nodes_count;
    const size_t node_bytes = 32u * sizeof(float) + 2u;
    if (node_count == 0u || node_count > SIZE_MAX / node_bytes) {
        return false;
    }
    /* One block: the local and world matrices, then two bytes a node (the animated nodes, all 0; the states). */
    uint8_t *scratch = malloc(node_count * node_bytes);
    if (scratch == NULL) {
        return false;
    }
    float *local_matrices = (float *)scratch;
    float *world_matrices = local_matrices + node_count * 16u;
    uint8_t *animated_nodes = (uint8_t *)(world_matrices + node_count * 16u);
    uint8_t *states = animated_nodes + node_count;
    (void)memset(animated_nodes, 0, node_count * sizeof(uint8_t));
    const bool valid = btbh_gpu_animation_build_target(
        library,
        target,
        library->rest_translations,
        library->rest_rotations,
        library->rest_scales,
        animated_nodes,
        local_matrices,
        world_matrices,
        states
    );
    free(scratch);
    return valid;
}

/* The rest pose (BTBH_GPU_ANIMATION_REST) or the clip at `time` built into the target: the clip as a palette samples it
   (btbh_gpu_animation_library_sample_skin), one sample of weight 1. */
static bool btbh_gpu_animation_library_sample_target(
    const BTBHGPUAnimationLibrary *library,
    uint32_t animation_index,
    float time,
    const BTBHGPUAnimationTarget *target
) {
    if (animation_index == BTBH_GPU_ANIMATION_REST) {
        return btbh_gpu_animation_library_build_rest(library, target);
    }
    const float weight = 1.0f;
    return btbh_gpu_animation_library_sample_blended(
        library,
        &animation_index,
        &time,
        &weight,
        1u,
        NULL,
        target
    );
}

uint8_t btbh_gpu_animation_library_node_world_matrix(
    const BTBHGPUAnimationLibrary *library,
    uint32_t animation_index,
    float time,
    uint32_t node_index,
    float matrix[16]
) {
    if (
        library == NULL ||
        library->data == NULL ||
        node_index >= library->data->nodes_count ||
        matrix == NULL
    ) {
        return 0u;
    }
    const BTBHGPUAnimationTarget target = btbh_gpu_animation_nodes_target(node_index, 1u, matrix);
    return btbh_gpu_animation_library_sample_target(library, animation_index, time, &target) ? 1u : 0u;
}

uint8_t btbh_gpu_animation_library_world_matrices(
    const BTBHGPUAnimationLibrary *library,
    uint32_t animation_index,
    float time,
    float *matrices,
    uint32_t node_count
) {
    if (
        library == NULL ||
        library->data == NULL ||
        matrices == NULL ||
        node_count == 0u ||
        node_count != library->data->nodes_count
    ) {
        return 0u;
    }
    const BTBHGPUAnimationTarget target = btbh_gpu_animation_nodes_target(0u, node_count, matrices);
    return btbh_gpu_animation_library_sample_target(library, animation_index, time, &target) ? 1u : 0u;
}

const char *btbh_gpu_animation_library_animation_name(
    const BTBHGPUAnimationLibrary *library,
    uint32_t animation_index
) {
    if (
        library == NULL ||
        library->data == NULL ||
        animation_index >= library->data->animations_count
    ) {
        return NULL;
    }
    return library->data->animations[animation_index].name;
}

/* ------------------------------------------------- Pose layers (since 0.30.0, RFC 0027) */

/* A layered blend's scratch, one block: the clip's segments, then the floats a node (the base's translation, rotation,
   scale and rotation weight, which become the node's; the layer's the same and its strength there; one sample's
   translation, rotation and scale; the local and world matrices), then three bytes a node (the blend's animated nodes,
   one sample's, the world matrices' states). */
#define BTBH_GPU_ANIMATION_LAYERED_FLOATS_PER_NODE \
    (BTBH_GPU_ANIMATION_SCRATCH_FLOATS_PER_NODE + 3u + 4u + 3u + 1u + 1u)

typedef struct BTBHGPUAnimationLayeredScratch {
    uint8_t *block;
    BTBHGPUAnimationSegment *segments;
    float *translations;
    float *rotations;
    float *scales;
    float *rotation_weight_sums;
    float *layer_translations;
    float *layer_rotations;
    float *layer_scales;
    float *layer_rotation_weight_sums;
    float *strengths;
    float *sample_translations;
    float *sample_rotations;
    float *sample_scales;
    float *local_matrices;
    float *world_matrices;
    uint8_t *animated_nodes;
    uint8_t *sample_animated_nodes;
    uint8_t *states;
} BTBHGPUAnimationLayeredScratch;

static bool btbh_gpu_animation_layered_scratch_create(
    const BTBHGPUAnimationLibrary *library,
    BTBHGPUAnimationLayeredScratch *scratch
) {
    const size_t node_count = library->data->nodes_count;
    const size_t node_bytes =
        BTBH_GPU_ANIMATION_LAYERED_FLOATS_PER_NODE * sizeof(float) + 3u;
    const size_t segment_bytes =
        (size_t)library->max_time_slots * sizeof(BTBHGPUAnimationSegment);
    if (
        node_count == 0u ||
        node_count > SIZE_MAX / (sizeof(float) * 16u) ||
        node_count > (SIZE_MAX - segment_bytes) / node_bytes
    ) {
        return false;
    }
    uint8_t *block = malloc(segment_bytes + node_count * node_bytes);
    if (block == NULL) {
        return false;
    }
    scratch->block = block;
    scratch->segments = (BTBHGPUAnimationSegment *)block;
    scratch->translations = (float *)(block + segment_bytes);
    scratch->rotations = scratch->translations + node_count * 3u;
    scratch->scales = scratch->rotations + node_count * 4u;
    scratch->rotation_weight_sums = scratch->scales + node_count * 3u;
    scratch->layer_translations = scratch->rotation_weight_sums + node_count;
    scratch->layer_rotations = scratch->layer_translations + node_count * 3u;
    scratch->layer_scales = scratch->layer_rotations + node_count * 4u;
    scratch->layer_rotation_weight_sums = scratch->layer_scales + node_count * 3u;
    scratch->strengths = scratch->layer_rotation_weight_sums + node_count;
    scratch->sample_translations = scratch->strengths + node_count;
    scratch->sample_rotations = scratch->sample_translations + node_count * 3u;
    scratch->sample_scales = scratch->sample_rotations + node_count * 4u;
    scratch->local_matrices = scratch->sample_scales + node_count * 3u;
    scratch->world_matrices = scratch->local_matrices + node_count * 16u;
    scratch->animated_nodes = (uint8_t *)(scratch->world_matrices + node_count * 16u);
    scratch->sample_animated_nodes = scratch->animated_nodes + node_count;
    scratch->states = scratch->sample_animated_nodes + node_count;
    /* The sums start at zero: the base's translations, rotations, scales and rotation weights, then the layer's and
       its strengths, contiguous. */
    (void)memset(scratch->translations, 0, node_count * 23u * sizeof(float));
    (void)memset(scratch->animated_nodes, 0, node_count * sizeof(uint8_t));
    return true;
}

/* One sample's local transform at `node` into a blend's sums, with the arithmetic and in the order of
   btbh_gpu_animation_library_sample_blended's: translations and scales summed, the rotation by the running
   shortest slerp. */
static void btbh_gpu_animation_blend_add(
    float *translations,
    float *rotations,
    float *scales,
    float *rotation_weight_sums,
    const float *sample_translations,
    const float *sample_rotations,
    const float *sample_scales,
    size_t node,
    float weight
) {
    for (uint32_t component = 0u; component < 3u; component += 1u) {
        translations[node * 3u + component] +=
            sample_translations[node * 3u + component] * weight;
        scales[node * 3u + component] +=
            sample_scales[node * 3u + component] * weight;
    }
    if (weight > 0.0f) {
        float *rotation = &rotations[node * 4u];
        const float *sample_rotation = &sample_rotations[node * 4u];
        const float previous_weight = rotation_weight_sums[node];
        if (previous_weight <= 0.0f) {
            (void)memcpy(rotation, sample_rotation, sizeof(float) * 4u);
        } else {
            btbh_gpu_animation_slerp_shortest(
                rotation,
                sample_rotation,
                weight / (previous_weight + weight),
                rotation
            );
        }
        rotation_weight_sums[node] = previous_weight + weight;
    }
}

/* The layered blend's local transforms into the scratch's translations, rotations and scales (and its animated nodes:
   the base's samples', and a masked sample's where L is above 0), RFC 0027:
   1. The base: the samples on mask 0, each by its weight over theirs; with none, or their weights summing to 0, every
      sample by its weight over all of them (the whole list, the masks ignored).
   2. The layer: each masked sample s weighs w_s * mask_s[n] at node n, L its sum there; where L is above 0 the layer
      blends them by w_s * mask_s[n] / L, as the base blends.
   3. The node: where L is 0 the base's bits; where L is 1 or more the layer's outright; between, the base moved toward
      the layer by L (translations and scales linearly, the rotation by the shortest slerp).
   A mask id that is 0 or names a cleared mask (NULL) leaves its sample out of the layer. mask_ids NULL: every sample
   on mask 0. Checks the samples as sample_blended does. */
static bool btbh_gpu_animation_blend_layered(
    const BTBHGPUAnimationLibrary *library,
    const uint32_t *animation_indices,
    const float *animation_times,
    const float *animation_weights,
    const uint32_t *mask_ids,
    const float *const *masks,
    uint32_t sample_count,
    BTBHGPUAnimationLayeredScratch *scratch
) {
    const cgltf_data *data = library->data;
    const size_t node_count = data->nodes_count;
    float weight_sum = 0.0f;
    float base_sum = 0.0f;
    for (uint32_t sample = 0u; sample < sample_count; sample += 1u) {
        if (
            animation_indices[sample] >= data->animations_count ||
            !isfinite(animation_times[sample]) ||
            !isfinite(animation_weights[sample]) ||
            animation_weights[sample] < 0.0f ||
            (mask_ids != NULL && mask_ids[sample] >= BTBH_GPU_ANIMATION_POSE_MASK_CAPACITY)
        ) {
            return false;
        }
        weight_sum += animation_weights[sample];
        if (mask_ids == NULL || mask_ids[sample] == 0u) {
            base_sum += animation_weights[sample];
        }
    }
    if (!isfinite(weight_sum) || weight_sum <= 0.0f) {
        return false;
    }
    /* Mask 0's samples are the base when they weigh anything; otherwise the whole list is. */
    const bool own_base = base_sum > 0.0f;
    const float base_divisor = own_base ? base_sum : weight_sum;

    bool layered = false;
    for (uint32_t sample = 0u; mask_ids != NULL && sample < sample_count; sample += 1u) {
        const float *mask = masks[mask_ids[sample]];
        if (mask_ids[sample] == 0u || mask == NULL) {
            continue;
        }
        layered = true;
        const float weight = animation_weights[sample];
        for (size_t node = 0u; node < node_count; node += 1u) {
            scratch->strengths[node] += weight * mask[node];
        }
    }

    for (uint32_t sample = 0u; sample < sample_count; sample += 1u) {
        if (!btbh_gpu_animation_sample_local_transforms(
                library,
                animation_indices[sample],
                animation_times[sample],
                scratch->sample_translations,
                scratch->sample_rotations,
                scratch->sample_scales,
                scratch->sample_animated_nodes,
                scratch->segments
            )) {
            return false;
        }
        const uint32_t mask_id = mask_ids != NULL ? mask_ids[sample] : 0u;
        if (!own_base || mask_id == 0u) {
            const float weight = animation_weights[sample] / base_divisor;
            for (size_t node = 0u; node < node_count; node += 1u) {
                btbh_gpu_animation_blend_add(
                    scratch->translations,
                    scratch->rotations,
                    scratch->scales,
                    scratch->rotation_weight_sums,
                    scratch->sample_translations,
                    scratch->sample_rotations,
                    scratch->sample_scales,
                    node,
                    weight
                );
            }
        }
        const float *mask = mask_id != 0u ? masks[mask_id] : NULL;
        if (mask != NULL) {
            for (size_t node = 0u; node < node_count; node += 1u) {
                const float strength = scratch->strengths[node];
                if (strength > 0.0f) {
                    btbh_gpu_animation_blend_add(
                        scratch->layer_translations,
                        scratch->layer_rotations,
                        scratch->layer_scales,
                        scratch->layer_rotation_weight_sums,
                        scratch->sample_translations,
                        scratch->sample_rotations,
                        scratch->sample_scales,
                        node,
                        animation_weights[sample] * mask[node] / strength
                    );
                }
            }
        }
        /* The animated-node marks: a base sample's at every node; a masked sample's only where the layer blends it (L
           above 0), so a node the layer doesn't reach is the base's, its mark included. (A mark only matters at a node
           with a matrix that a clip animates.) */
        const bool in_base = !own_base || mask_id == 0u;
        for (size_t node = 0u; node < node_count; node += 1u) {
            if (in_base || (mask != NULL && scratch->strengths[node] > 0.0f)) {
                scratch->animated_nodes[node] |= scratch->sample_animated_nodes[node];
            }
        }
    }

    for (size_t node = 0u; layered && node < node_count; node += 1u) {
        const float strength = scratch->strengths[node];
        if (!(strength > 0.0f) || !(scratch->layer_rotation_weight_sums[node] > 0.0f)) {
            continue;
        }
        float *translation = &scratch->translations[node * 3u];
        float *rotation = &scratch->rotations[node * 4u];
        float *scale = &scratch->scales[node * 3u];
        const float *layer_translation = &scratch->layer_translations[node * 3u];
        const float *layer_rotation = &scratch->layer_rotations[node * 4u];
        const float *layer_scale = &scratch->layer_scales[node * 3u];
        if (strength >= 1.0f) {
            (void)memcpy(translation, layer_translation, sizeof(float) * 3u);
            (void)memcpy(rotation, layer_rotation, sizeof(float) * 4u);
            (void)memcpy(scale, layer_scale, sizeof(float) * 3u);
            continue;
        }
        for (uint32_t component = 0u; component < 3u; component += 1u) {
            translation[component] =
                translation[component] + (layer_translation[component] - translation[component]) * strength;
            scale[component] = scale[component] + (layer_scale[component] - scale[component]) * strength;
        }
        btbh_gpu_animation_slerp_shortest(rotation, layer_rotation, strength, rotation);
    }
    return true;
}

/* A pose with a masked sample (and more than one sample): its layered blend built into the target, the skin's palette
   or (since 0.31.0) a node's world matrix. */
static bool btbh_gpu_animation_pose_sample_layered(
    const BTBHGPUAnimationPose *pose,
    const BTBHGPUAnimationTarget *target
) {
    const BTBHGPUAnimationLibrary *library = pose->library;
    if (
        library == NULL ||
        library->data == NULL ||
        pose->animation_indices == NULL ||
        pose->animation_times == NULL ||
        pose->animation_weights == NULL ||
        pose->sample_count == 0u ||
        !btbh_gpu_animation_target_valid(library->data, target)
    ) {
        return false;
    }
    BTBHGPUAnimationLayeredScratch scratch;
    if (!btbh_gpu_animation_layered_scratch_create(library, &scratch)) {
        return false;
    }
    bool valid = btbh_gpu_animation_blend_layered(
        library,
        pose->animation_indices,
        pose->animation_times,
        pose->animation_weights,
        pose->mask_ids,
        (const float *const *)pose->masks,
        pose->sample_count,
        &scratch
    );
    if (valid) {
        btbh_gpu_animation_pose_apply_overrides(
            pose,
            scratch.translations,
            scratch.rotations,
            scratch.scales,
            scratch.animated_nodes
        );
        valid = btbh_gpu_animation_build_target(
            library,
            target,
            scratch.translations,
            scratch.rotations,
            scratch.scales,
            scratch.animated_nodes,
            scratch.local_matrices,
            scratch.world_matrices,
            scratch.states
        );
    }
    free(scratch.block);
    return valid;
}

/* Public since 0.31.0 (btbh_gpu.h): the same function and behaviour, its result a uint8_t (it was a bool). */
uint8_t btbh_gpu_animation_pose_sample_local_transforms(
    const BTBHGPUAnimationPose *pose,
    float *translations,
    float *rotations,
    float *scales,
    uint32_t node_count
) {
    if (
        pose == NULL ||
        pose->library == NULL ||
        pose->library->data == NULL ||
        pose->animation_indices == NULL ||
        pose->sample_count == 0u ||
        translations == NULL ||
        rotations == NULL ||
        scales == NULL ||
        node_count != pose->library->data->nodes_count
    ) {
        return 0u;
    }
    BTBHGPUAnimationLayeredScratch scratch;
    if (!btbh_gpu_animation_layered_scratch_create(pose->library, &scratch)) {
        return 0u;
    }
    /* As sample_skin poses it: one sample whatever its mask. */
    const bool valid = btbh_gpu_animation_blend_layered(
        pose->library,
        pose->animation_indices,
        pose->animation_times,
        pose->animation_weights,
        pose->sample_count > 1u ? pose->mask_ids : NULL,
        (const float *const *)pose->masks,
        pose->sample_count,
        &scratch
    );
    if (valid) {
        btbh_gpu_animation_pose_apply_overrides(
            pose,
            scratch.translations,
            scratch.rotations,
            scratch.scales,
            scratch.animated_nodes
        );
        (void)memcpy(translations, scratch.translations, (size_t)node_count * 3u * sizeof(float));
        (void)memcpy(rotations, scratch.rotations, (size_t)node_count * 4u * sizeof(float));
        (void)memcpy(scales, scratch.scales, (size_t)node_count * 3u * sizeof(float));
    }
    free(scratch.block);
    return valid ? 1u : 0u;
}

BTBHGPUAnimationPose *btbh_gpu_animation_pose_create(
    const BTBHGPUAnimationLibrary *library
) {
    if (library == NULL || library->data == NULL) {
        return NULL;
    }
    BTBHGPUAnimationPose *pose = calloc(1, sizeof(*pose));
    if (pose != NULL) {
        pose->library = library;
    }
    return pose;
}

/* True when the pose's current samples name the mask. */
static bool btbh_gpu_animation_pose_names_mask(
    const BTBHGPUAnimationPose *pose,
    uint32_t mask_id
) {
    for (uint32_t index = 0u; pose->mask_ids != NULL && index < pose->sample_count; index += 1u) {
        if (pose->mask_ids[index] == mask_id) {
            return true;
        }
    }
    return false;
}

uint8_t btbh_gpu_animation_pose_set_mask(
    BTBHGPUAnimationPose *pose,
    uint32_t mask_id,
    const float *node_weights,
    uint32_t node_count
) {
    if (
        pose == NULL ||
        pose->library == NULL ||
        pose->library->data == NULL ||
        mask_id == 0u ||
        mask_id >= BTBH_GPU_ANIMATION_POSE_MASK_CAPACITY
    ) {
        return 0u;
    }
    if (node_weights == NULL) {
        /* Cleared: a sample that still names it leaves the layer until the samples are set again. */
        if (pose->masks[mask_id] != NULL) {
            if (btbh_gpu_animation_pose_names_mask(pose, mask_id)) {
                pose->serial = btbh_gpu_animation_next_serial();
            }
            free(pose->masks[mask_id]);
            pose->masks[mask_id] = NULL;
        }
        return 1u;
    }
    if (
        node_count == 0u ||
        node_count != pose->library->data->nodes_count
    ) {
        return 0u;
    }
    for (uint32_t node = 0u; node < node_count; node += 1u) {
        if (!isfinite(node_weights[node]) || node_weights[node] < 0.0f || node_weights[node] > 1.0f) {
            return 0u;
        }
    }
    const size_t bytes = (size_t)node_count * sizeof(float);
    if (pose->masks[mask_id] != NULL && memcmp(pose->masks[mask_id], node_weights, bytes) == 0) {
        return 1u;
    }
    float *mask = malloc(bytes);
    if (mask == NULL) {
        return 0u;
    }
    (void)memcpy(mask, node_weights, bytes);
    /* The palettes kept under the serial were sampled with the mask's old bits. */
    if (btbh_gpu_animation_pose_names_mask(pose, mask_id)) {
        pose->serial = btbh_gpu_animation_next_serial();
    }
    free(pose->masks[mask_id]);
    pose->masks[mask_id] = mask;
    return 1u;
}

uint8_t btbh_gpu_animation_pose_set_samples(
    BTBHGPUAnimationPose *pose,
    const uint32_t *animation_indices,
    const float *animation_times,
    const float *animation_weights,
    uint32_t sample_count
) {
    return btbh_gpu_animation_pose_set_layered_samples(
        pose,
        animation_indices,
        animation_times,
        animation_weights,
        NULL,
        sample_count
    );
}

uint8_t btbh_gpu_animation_pose_set_layered_samples(
    BTBHGPUAnimationPose *pose,
    const uint32_t *animation_indices,
    const float *animation_times,
    const float *animation_weights,
    const uint32_t *mask_ids,
    uint32_t sample_count
) {
    if (
        pose == NULL ||
        pose->library == NULL ||
        animation_indices == NULL ||
        animation_times == NULL ||
        animation_weights == NULL ||
        sample_count == 0u ||
        (size_t)sample_count > SIZE_MAX / sizeof(float)
    ) {
        return 0u;
    }
    /* Each id a mask the pose has (or 0). Every id 0 keeps no ids: the pose blends as set_samples's. */
    bool masked = false;
    for (uint32_t index = 0u; mask_ids != NULL && index < sample_count; index += 1u) {
        const uint32_t mask_id = mask_ids[index];
        if (
            mask_id >= BTBH_GPU_ANIMATION_POSE_MASK_CAPACITY ||
            (mask_id != 0u && pose->masks[mask_id] == NULL)
        ) {
            return 0u;
        }
        masked = masked || mask_id != 0u;
    }
    uint32_t *indices = malloc(
        (size_t)sample_count * sizeof(*indices)
    );
    float *times = malloc((size_t)sample_count * sizeof(*times));
    float *weights = malloc((size_t)sample_count * sizeof(*weights));
    uint32_t *ids = masked ? malloc((size_t)sample_count * sizeof(*ids)) : NULL;
    if (indices == NULL || times == NULL || weights == NULL || (masked && ids == NULL)) {
        free(ids);
        free(weights);
        free(times);
        free(indices);
        return 0u;
    }
    if (ids != NULL) {
        (void)memcpy(ids, mask_ids, (size_t)sample_count * sizeof(*ids));
    }
    float weight_sum = 0.0f;
    bool valid = true;
    for (uint32_t index = 0u; index < sample_count; index += 1u) {
        if (
            animation_indices[index] >=
                pose->library->data->animations_count ||
            !isfinite(animation_times[index]) ||
            !isfinite(animation_weights[index]) ||
            animation_weights[index] < 0.0f
        ) {
            valid = false;
            break;
        }
        indices[index] = animation_indices[index];
        times[index] = animation_times[index];
        weights[index] = animation_weights[index];
        weight_sum += animation_weights[index];
    }
    if (!valid || !isfinite(weight_sum) || weight_sum <= 0.0f) {
        free(ids);
        free(weights);
        free(times);
        free(indices);
        return 0u;
    }
    /* The samples' bits and mask ids, as before: the palettes kept under the pose's serial still hold. (A mask's
       change moves the serial itself, btbh_gpu_animation_pose_set_mask.) */
    const bool unchanged =
        pose->serial != 0u &&
        pose->sample_count == sample_count &&
        memcmp(pose->animation_indices, indices, (size_t)sample_count * sizeof(*indices)) == 0 &&
        memcmp(pose->animation_times, times, (size_t)sample_count * sizeof(*times)) == 0 &&
        memcmp(pose->animation_weights, weights, (size_t)sample_count * sizeof(*weights)) == 0 &&
        (pose->mask_ids == NULL) == (ids == NULL) &&
        (ids == NULL || memcmp(pose->mask_ids, ids, (size_t)sample_count * sizeof(*ids)) == 0);
    if (!unchanged) {
        pose->serial = btbh_gpu_animation_next_serial();
    }
    free(pose->mask_ids);
    free(pose->animation_weights);
    free(pose->animation_times);
    free(pose->animation_indices);
    pose->animation_indices = indices;
    pose->animation_times = times;
    pose->animation_weights = weights;
    pose->mask_ids = ids;
    pose->sample_count = sample_count;
    return 1u;
}

/* Since 0.46.0 (btbh_gpu.h): the host's local transforms on the pose's nodes, kept until the next call. */
uint8_t btbh_gpu_animation_pose_set_node_overrides(
    BTBHGPUAnimationPose *pose,
    const uint32_t *node_indices,
    const float *translations,
    const float *rotations,
    const float *scales,
    uint32_t node_count
) {
    if (pose == NULL || pose->library == NULL || pose->library->data == NULL) {
        return 0u;
    }
    if (node_indices == NULL || node_count == 0u) {
        /* Cleared: the palettes kept under the serial were sampled with the overrides. */
        if (pose->override_count != 0u) {
            pose->serial = btbh_gpu_animation_next_serial();
        }
        free(pose->override_values);
        free(pose->override_nodes);
        pose->override_values = NULL;
        pose->override_nodes = NULL;
        pose->override_count = 0u;
        pose->override_parts = 0u;
        return 1u;
    }
    const size_t library_nodes = pose->library->data->nodes_count;
    if ((size_t)node_count > library_nodes || (translations == NULL && rotations == NULL && scales == NULL)) {
        return 0u;
    }
    const uint8_t parts = (uint8_t)(
        (translations != NULL ? BTBH_GPU_ANIMATION_OVERRIDE_TRANSLATION : 0u) |
        (rotations != NULL ? BTBH_GPU_ANIMATION_OVERRIDE_ROTATION : 0u) |
        (scales != NULL ? BTBH_GPU_ANIMATION_OVERRIDE_SCALE : 0u));
    uint32_t *nodes = malloc((size_t)node_count * sizeof(*nodes));
    float *values = malloc((size_t)node_count * 10u * sizeof(*values));
    uint8_t *seen = calloc(library_nodes, sizeof(*seen));
    bool valid = nodes != NULL && values != NULL && seen != NULL;
    for (uint32_t index = 0u; valid && index < node_count; index += 1u) {
        const uint32_t node = node_indices[index];
        if ((size_t)node >= library_nodes || seen[node] != 0u) {
            valid = false;
            break;
        }
        seen[node] = 1u;
        nodes[index] = node;
        float *value = &values[(size_t)index * 10u];
        /* The parts not taken hold 0 (never read), so two calls with the same parts compare by their bits. */
        for (uint32_t component = 0u; component < 10u; component += 1u) {
            value[component] = 0.0f;
        }
        for (uint32_t component = 0u; translations != NULL && component < 3u; component += 1u) {
            value[component] = translations[(size_t)index * 3u + component];
        }
        for (uint32_t component = 0u; rotations != NULL && component < 4u; component += 1u) {
            value[3u + component] = rotations[(size_t)index * 4u + component];
        }
        for (uint32_t component = 0u; scales != NULL && component < 3u; component += 1u) {
            value[7u + component] = scales[(size_t)index * 3u + component];
        }
        for (uint32_t component = 0u; component < 10u; component += 1u) {
            if (!isfinite(value[component])) {
                valid = false;
            }
        }
        if (valid && rotations != NULL) {
            float *rotation = value + 3u;
            const float length_squared = rotation[0] * rotation[0] + rotation[1] * rotation[1] +
                rotation[2] * rotation[2] + rotation[3] * rotation[3];
            /* (A length of ~0 has no direction: refused, not the identity the clips' sampling falls back to.) */
            if (!isfinite(length_squared) || length_squared < 1e-12f) {
                valid = false;
            } else {
                /* As a clip's sampled key: so a rotation a channel holds overrides to the channel's bits. */
                btbh_gpu_animation_normalize_quaternion(rotation);
            }
        }
    }
    free(seen);
    if (!valid) {
        free(values);
        free(nodes);
        return 0u;
    }
    const bool unchanged =
        pose->override_count == node_count &&
        pose->override_parts == parts &&
        memcmp(pose->override_nodes, nodes, (size_t)node_count * sizeof(*nodes)) == 0 &&
        memcmp(pose->override_values, values, (size_t)node_count * 10u * sizeof(*values)) == 0;
    if (!unchanged) {
        pose->serial = btbh_gpu_animation_next_serial();
    }
    free(pose->override_values);
    free(pose->override_nodes);
    pose->override_nodes = nodes;
    pose->override_values = values;
    pose->override_count = node_count;
    pose->override_parts = parts;
    return 1u;
}

/* The pose built into the target, as a scene samples it: a palette, or (since 0.31.0) a node's world matrix. */
static bool btbh_gpu_animation_pose_sample_target(
    const BTBHGPUAnimationPose *pose,
    const BTBHGPUAnimationTarget *target
) {
    if (pose == NULL) {
        return false;
    }
    /* A masked sample in a blend: the layers. Otherwise (and one sample, whatever its mask) the blend as before
       0.30.0, the same code. */
    if (pose->mask_ids != NULL && pose->sample_count > 1u) {
        return btbh_gpu_animation_pose_sample_layered(pose, target);
    }
    return btbh_gpu_animation_library_sample_blended(
        pose->library,
        pose->animation_indices,
        pose->animation_times,
        pose->animation_weights,
        pose->sample_count,
        pose,
        target
    );
}

/* Public since 0.31.0 (btbh_gpu.h): the same function and behaviour, its result a uint8_t (it was a bool). */
uint8_t btbh_gpu_animation_pose_sample_skin(
    const BTBHGPUAnimationPose *pose,
    uint32_t skin_index,
    float *matrices,
    uint32_t matrix_capacity
) {
    const BTBHGPUAnimationTarget target =
        btbh_gpu_animation_palette_target(skin_index, matrices, matrix_capacity);
    return btbh_gpu_animation_pose_sample_target(pose, &target) ? 1u : 0u;
}

uint8_t btbh_gpu_animation_pose_node_world_matrix(
    const BTBHGPUAnimationPose *pose,
    uint32_t node_index,
    float matrix[16]
) {
    if (
        pose == NULL ||
        pose->library == NULL ||
        pose->library->data == NULL ||
        node_index >= pose->library->data->nodes_count ||
        matrix == NULL
    ) {
        return 0u;
    }
    const BTBHGPUAnimationTarget target = btbh_gpu_animation_nodes_target(node_index, 1u, matrix);
    return btbh_gpu_animation_pose_sample_target(pose, &target) ? 1u : 0u;
}

uint8_t btbh_gpu_animation_pose_world_matrices(
    const BTBHGPUAnimationPose *pose,
    float *matrices,
    uint32_t node_count
) {
    if (
        pose == NULL ||
        pose->library == NULL ||
        pose->library->data == NULL ||
        matrices == NULL ||
        node_count == 0u ||
        node_count != pose->library->data->nodes_count
    ) {
        return 0u;
    }
    const BTBHGPUAnimationTarget target = btbh_gpu_animation_nodes_target(0u, node_count, matrices);
    return btbh_gpu_animation_pose_sample_target(pose, &target) ? 1u : 0u;
}

uint32_t btbh_gpu_animation_pose_skin_joint_count(
    const BTBHGPUAnimationPose *pose,
    uint32_t skin_index
) {
    return pose != NULL
        ? btbh_gpu_animation_library_skin_joint_count(
            pose->library,
            skin_index
        )
        : 0u;
}

void btbh_gpu_animation_pose_destroy(
    BTBHGPUAnimationPose *pose
) {
    if (pose == NULL) {
        return;
    }
    for (uint32_t mask_id = 0u; mask_id < BTBH_GPU_ANIMATION_POSE_MASK_CAPACITY; mask_id += 1u) {
        free(pose->masks[mask_id]);
    }
    free(pose->override_values);
    free(pose->override_nodes);
    free(pose->mask_ids);
    free(pose->animation_weights);
    free(pose->animation_times);
    free(pose->animation_indices);
    free(pose);
}

void btbh_gpu_animation_library_destroy(
    BTBHGPUAnimationLibrary *library
) {
    if (library == NULL) {
        return;
    }
    btbh_gpu_animation_library_free_decoded(library);
    cgltf_free(library->data);
    free(library);
}

size_t btbh_gpu_animation_library_decoded_bytes(
    const BTBHGPUAnimationLibrary *library
) {
    return library != NULL ? library->decoded_bytes : 0u;
}

bool btbh_gpu_animation_library_sample_channel(
    const BTBHGPUAnimationLibrary *library,
    uint32_t animation_index,
    uint32_t channel_index,
    float time,
    float value[4]
) {
    if (library == NULL ||
        library->data == NULL ||
        animation_index >= library->data->animations_count ||
        !isfinite(time) ||
        value == NULL) {
        return false;
    }
    const cgltf_animation *animation =
        &library->data->animations[animation_index];
    const BTBHGPUAnimationClip *clip = &library->clips[animation_index];
    if (channel_index >= animation->channels_count || !clip->valid) {
        return false;
    }
    /* Its track: the sampled channels before it are the tracks before it. */
    uint32_t track_index = 0u;
    for (uint32_t index = 0u; index <= channel_index; index += 1u) {
        const cgltf_animation_channel *channel = &animation->channels[index];
        const bool sampled =
            channel->target_node != NULL &&
            (channel->target_path == cgltf_animation_path_type_translation ||
             channel->target_path == cgltf_animation_path_type_rotation ||
             channel->target_path == cgltf_animation_path_type_scale);
        if (index == channel_index) {
            if (!sampled) {
                return false;
            }
            break;
        }
        track_index += sampled ? 1u : 0u;
    }
    if (track_index >= clip->track_count) {
        return false;
    }
    const BTBHGPUAnimationTrack *track = &clip->tracks[track_index];
    BTBHGPUAnimationSegment segment;
    btbh_gpu_animation_find_segment(
        &library->key_times[clip->time_sets[track->time_slot]],
        time,
        &segment
    );
    btbh_gpu_animation_track_sample(track, &segment, value);
    return true;
}

/* ------------------------------------------------- Palettes kept across presents (since 0.16.0) */

static uint32_t btbh_gpu_animation_float_bits(float value) {
    uint32_t bits = 0u;
    (void)memcpy(&bits, &value, sizeof(bits));
    return bits;
}

bool btbh_gpu_bone_palette_key(
    const BTBHGPUAnimationLibrary *library,
    const BTBHGPUAnimationPose *pose,
    uint32_t animation_index,
    float animation_time,
    uint32_t skin_index,
    uint32_t joint_count,
    BTBHGPUBonePaletteKey *key
) {
    if (key == NULL) {
        return false;
    }
    (void)memset(key, 0, sizeof(*key));
    if (pose != NULL) {
        if (pose->library == NULL || pose->sample_count == 0u) {
            return false;
        }
        if (pose->sample_count == 1u && pose->override_count == 0u) {
            /* One sample's weight over itself is 1: the palette is the library's at that clip and time. (Since
               0.46.0 a pose with overrides is kept under its own serial, whatever its samples.) */
            key->serial = pose->library->serial;
            key->animation_index = pose->animation_indices[0];
            key->time_bits = btbh_gpu_animation_float_bits(pose->animation_times[0]);
        } else {
            key->serial = pose->serial;
            key->animation_index = UINT32_MAX;
        }
    } else {
        if (library == NULL) {
            return false;
        }
        key->serial = library->serial;
        key->animation_index = animation_index;
        key->time_bits = btbh_gpu_animation_float_bits(animation_time);
    }
    key->skin_index = skin_index;
    key->joint_count = joint_count;
    return true;
}

typedef struct BTBHGPUBonePaletteEntry {
    BTBHGPUBonePaletteKey key;
    /* key.joint_count matrices (a block is always its palette's size). */
    float *matrices;
    uint32_t hash;
    /* The cache's use (the window's frame) that last stored or found it; 0 for an empty slot. */
    uint64_t last_use;
} BTBHGPUBonePaletteEntry;

/* An evicted palette's block, kept for the next palette of its size (a skin always comes back at its joint count). */
typedef struct BTBHGPUBonePaletteSpare {
    float *matrices;
    uint32_t joint_count;
} BTBHGPUBonePaletteSpare;

/* The most spare blocks kept, and how far down the spares a store looks for one of its size. */
#define BTBH_GPU_BONE_PALETTE_SPARE_LIMIT 256u
#define BTBH_GPU_BONE_PALETTE_SPARE_SEARCH 32u
/* The spares a use keeps however few palettes the last one stored. */
#define BTBH_GPU_BONE_PALETTE_SPARE_MINIMUM 16u

struct BTBHGPUBonePaletteCache {
    /* Open addressing with linear probing, a power of two of slots (0 before the first palette), at most half full. */
    BTBHGPUBonePaletteEntry *slots;
    uint32_t slot_count;
    uint32_t entry_count;
    /* The uses so far, from 1: the window's frames, and a use every BTBH_GPU_BONE_PALETTE_SCENES_PER_USE scenes
       rendered without one (btbh_gpu_bone_palette_cache_begin). */
    uint64_t use;
    /* The scenes begun in this use. */
    uint32_t scenes_this_use;
    /* The use in which a palette found no room beside that use's own: nothing more is kept until the next use. */
    uint64_t full_use;
    /* The matrices every block holds, the entries' and the spares': never more than BTBH_GPU_BONE_PALETTE_BUDGET. */
    size_t held_matrices;
    /* The matrices the entries' palettes hold. */
    size_t matrix_count;
    /* The palettes stored in this use and in the last: the spares the next use keeps (its likely turnover). */
    uint32_t stored_this_use;
    uint32_t stored_last_use;
    BTBHGPUBonePaletteSpare *spares;
    uint32_t spare_count;
    uint32_t spare_capacity;
};

static uint32_t btbh_gpu_bone_palette_hash(const BTBHGPUBonePaletteKey *key) {
    uint64_t hash = key->serial * 0x9e3779b97f4a7c15ull;
    hash ^= ((uint64_t)key->animation_index << 32u) | key->time_bits;
    hash *= 0xbf58476d1ce4e5b9ull;
    hash ^= ((uint64_t)key->skin_index << 32u) | key->joint_count;
    hash *= 0x94d049bb133111ebull;
    hash ^= hash >> 31u;
    return (uint32_t)hash ^ (uint32_t)(hash >> 32u);
}

static bool btbh_gpu_bone_palette_key_equal(
    const BTBHGPUBonePaletteKey *a,
    const BTBHGPUBonePaletteKey *b
) {
    return a->serial == b->serial &&
        a->animation_index == b->animation_index &&
        a->time_bits == b->time_bits &&
        a->skin_index == b->skin_index &&
        a->joint_count == b->joint_count;
}

/* Frees spare `index` (the top one takes its place). */
static void btbh_gpu_bone_palette_cache_free_spare(
    BTBHGPUBonePaletteCache *cache,
    uint32_t index
) {
    free(cache->spares[index].matrices);
    cache->held_matrices -= cache->spares[index].joint_count;
    cache->spare_count -= 1u;
    cache->spares[index] = cache->spares[cache->spare_count];
}

/* Keeps an evicted palette's block as a spare, or frees it past BTBH_GPU_BONE_PALETTE_SPARE_LIMIT. */
static void btbh_gpu_bone_palette_cache_keep_spare(
    BTBHGPUBonePaletteCache *cache,
    float *matrices,
    uint32_t joint_count
) {
    if (cache->spare_count == cache->spare_capacity &&
        cache->spare_capacity < BTBH_GPU_BONE_PALETTE_SPARE_LIMIT) {
        const uint32_t capacity = cache->spare_capacity == 0u ? 16u : cache->spare_capacity * 2u;
        BTBHGPUBonePaletteSpare *spares = realloc(cache->spares, capacity * sizeof(*spares));
        if (spares != NULL) {
            cache->spares = spares;
            cache->spare_capacity = capacity;
        }
    }
    if (cache->spare_count < cache->spare_capacity) {
        cache->spares[cache->spare_count].matrices = matrices;
        cache->spares[cache->spare_count].joint_count = joint_count;
        cache->spare_count += 1u;
    } else {
        free(matrices);
        cache->held_matrices -= joint_count;
    }
}

/* A spare block of exactly `joint_count` matrices from the top BTBH_GPU_BONE_PALETTE_SPARE_SEARCH spares, or NULL. */
static float *btbh_gpu_bone_palette_cache_take_spare(
    BTBHGPUBonePaletteCache *cache,
    uint32_t joint_count
) {
    const uint32_t lowest = cache->spare_count > BTBH_GPU_BONE_PALETTE_SPARE_SEARCH
        ? cache->spare_count - BTBH_GPU_BONE_PALETTE_SPARE_SEARCH
        : 0u;
    for (uint32_t index = cache->spare_count; index > lowest; index -= 1u) {
        BTBHGPUBonePaletteSpare *spare = &cache->spares[index - 1u];
        if (spare->joint_count == joint_count) {
            float *matrices = spare->matrices;
            cache->spare_count -= 1u;
            *spare = cache->spares[cache->spare_count];
            return matrices;
        }
    }
    return NULL;
}

/* Empties slot `index`, keeping its block as a spare, and shifts the entries probed past it back (no tombstones). */
static void btbh_gpu_bone_palette_cache_remove(
    BTBHGPUBonePaletteCache *cache,
    uint32_t index
) {
    BTBHGPUBonePaletteEntry *entry = &cache->slots[index];
    cache->matrix_count -= entry->key.joint_count;
    cache->entry_count -= 1u;
    btbh_gpu_bone_palette_cache_keep_spare(cache, entry->matrices, entry->key.joint_count);
    const uint32_t mask = cache->slot_count - 1u;
    uint32_t hole = index;
    uint32_t next = (hole + 1u) & mask;
    while (cache->slots[next].last_use != 0u) {
        const uint32_t home = cache->slots[next].hash & mask;
        /* It may fill the hole when the hole lies between its home slot and where it sits. */
        if (((next - home) & mask) >= ((next - hole) & mask)) {
            cache->slots[hole] = cache->slots[next];
            hole = next;
        }
        next = (next + 1u) & mask;
    }
    (void)memset(&cache->slots[hole], 0, sizeof(cache->slots[hole]));
}

/* Drops every palette last used before `oldest_kept_use`. */
static void btbh_gpu_bone_palette_cache_evict_before(
    BTBHGPUBonePaletteCache *cache,
    uint64_t oldest_kept_use
) {
    uint32_t index = 0u;
    while (cache->entry_count > 0u && index < cache->slot_count) {
        const BTBHGPUBonePaletteEntry *entry = &cache->slots[index];
        if (entry->last_use != 0u && entry->last_use < oldest_kept_use) {
            /* An entry shifted back into this slot is looked at next. */
            btbh_gpu_bone_palette_cache_remove(cache, index);
        } else {
            index += 1u;
        }
    }
}

BTBHGPUBonePaletteCache *btbh_gpu_bone_palette_cache_begin(
    BTBHGPUBonePaletteCache **slot,
    bool frame,
    bool skinned
) {
    if (slot == NULL || (*slot == NULL && !skinned)) {
        return NULL;
    }
    if (*slot == NULL) {
        *slot = calloc(1, sizeof(**slot));
        if (*slot == NULL) {
            return NULL;
        }
        (*slot)->use = 1u;
    }
    BTBHGPUBonePaletteCache *cache = *slot;
    if (frame || cache->scenes_this_use >= BTBH_GPU_BONE_PALETTE_SCENES_PER_USE) {
        cache->use += 1u;
        cache->scenes_this_use = 0u;
        if (cache->use > BTBH_GPU_BONE_PALETTE_MAX_AGE) {
            btbh_gpu_bone_palette_cache_evict_before(
                cache,
                cache->use - BTBH_GPU_BONE_PALETTE_MAX_AGE
            );
        }
        /* The spares this use is likely to take: as many as the last use stored. */
        cache->stored_last_use = cache->stored_this_use;
        cache->stored_this_use = 0u;
        const uint32_t keep = cache->stored_last_use > BTBH_GPU_BONE_PALETTE_SPARE_MINIMUM
            ? cache->stored_last_use
            : BTBH_GPU_BONE_PALETTE_SPARE_MINIMUM;
        while (cache->spare_count > keep) {
            btbh_gpu_bone_palette_cache_free_spare(cache, 0u);
        }
    }
    if (!frame) {
        cache->scenes_this_use += 1u;
    }
    if (!skinned) {
        /* A frame, or a scene without skins, only ages the palettes; once every one is gone, so is the cache. */
        if (cache->entry_count == 0u) {
            btbh_gpu_bone_palette_cache_destroy(cache);
            *slot = NULL;
        }
        return NULL;
    }
    return cache;
}

const float *btbh_gpu_bone_palette_cache_find(
    BTBHGPUBonePaletteCache *cache,
    const BTBHGPUBonePaletteKey *key
) {
    if (cache == NULL || key == NULL || cache->entry_count == 0u) {
        return NULL;
    }
    const uint32_t hash = btbh_gpu_bone_palette_hash(key);
    const uint32_t mask = cache->slot_count - 1u;
    for (uint32_t index = hash & mask;
         cache->slots[index].last_use != 0u;
         index = (index + 1u) & mask) {
        BTBHGPUBonePaletteEntry *entry = &cache->slots[index];
        if (entry->hash == hash &&
            btbh_gpu_bone_palette_key_equal(&entry->key, key)) {
            entry->last_use = cache->use;
            return entry->matrices;
        }
    }
    return NULL;
}

/* Doubles the slots (at least 64), placing every entry anew. */
static bool btbh_gpu_bone_palette_cache_grow(BTBHGPUBonePaletteCache *cache) {
    const uint32_t slot_count = cache->slot_count == 0u ? 64u : cache->slot_count * 2u;
    if (slot_count == 0u || (size_t)slot_count > SIZE_MAX / sizeof(BTBHGPUBonePaletteEntry)) {
        return false;
    }
    BTBHGPUBonePaletteEntry *slots = calloc(slot_count, sizeof(*slots));
    if (slots == NULL) {
        return false;
    }
    const uint32_t mask = slot_count - 1u;
    for (uint32_t index = 0u; index < cache->slot_count; index += 1u) {
        const BTBHGPUBonePaletteEntry *entry = &cache->slots[index];
        if (entry->last_use == 0u) {
            continue;
        }
        uint32_t target = entry->hash & mask;
        while (slots[target].last_use != 0u) {
            target = (target + 1u) & mask;
        }
        slots[target] = *entry;
    }
    free(cache->slots);
    cache->slots = slots;
    cache->slot_count = slot_count;
    return true;
}

/* Places a copy of `matrices` under `key` in `block` (key->joint_count matrices, counted in held_matrices already),
   used in this use. The key isn't kept yet, and the slots have room. */
static void btbh_gpu_bone_palette_cache_insert(
    BTBHGPUBonePaletteCache *cache,
    const BTBHGPUBonePaletteKey *key,
    float *block,
    const float *matrices
) {
    const uint32_t joint_count = key->joint_count;
    (void)memcpy(block, matrices, (size_t)joint_count * 16u * sizeof(float));
    const uint32_t hash = btbh_gpu_bone_palette_hash(key);
    const uint32_t mask = cache->slot_count - 1u;
    uint32_t index = hash & mask;
    while (cache->slots[index].last_use != 0u) {
        index = (index + 1u) & mask;
    }
    BTBHGPUBonePaletteEntry *entry = &cache->slots[index];
    entry->key = *key;
    entry->matrices = block;
    entry->hash = hash;
    entry->last_use = cache->use;
    cache->entry_count += 1u;
    cache->matrix_count += joint_count;
    cache->stored_this_use += 1u;
}

void btbh_gpu_bone_palette_cache_store(
    BTBHGPUBonePaletteCache *cache,
    const BTBHGPUBonePaletteKey *key,
    const float *matrices
) {
    if (cache == NULL ||
        key == NULL ||
        matrices == NULL ||
        key->joint_count == 0u ||
        key->joint_count > BTBH_GPU_BONE_PALETTE_BUDGET ||
        cache->full_use == cache->use ||
        btbh_gpu_bone_palette_cache_find(cache, key) != NULL) {
        return;
    }
    if (((size_t)cache->entry_count + 1u) * 2u > cache->slot_count &&
        !btbh_gpu_bone_palette_cache_grow(cache)) {
        return;
    }
    const uint32_t joint_count = key->joint_count;
    /* A spare of its size, else a new block within the budget: the spares go first, then the palettes unused the
       longest (their blocks become spares, which may fit). This use's palettes stay: when only they are left, this
       one isn't kept, and neither is any other until the next use. */
    float *block = btbh_gpu_bone_palette_cache_take_spare(cache, joint_count);
    while (block == NULL &&
           cache->held_matrices + joint_count > BTBH_GPU_BONE_PALETTE_BUDGET) {
        if (cache->spare_count > 0u) {
            btbh_gpu_bone_palette_cache_free_spare(cache, 0u);
            continue;
        }
        uint64_t oldest = UINT64_MAX;
        for (uint32_t index = 0u; index < cache->slot_count; index += 1u) {
            const uint64_t last_use = cache->slots[index].last_use;
            if (last_use != 0u && last_use < oldest) {
                oldest = last_use;
            }
        }
        if (oldest >= cache->use) {
            cache->full_use = cache->use;
            return;
        }
        btbh_gpu_bone_palette_cache_evict_before(cache, oldest + 1u);
        block = btbh_gpu_bone_palette_cache_take_spare(cache, joint_count);
    }
    if (block == NULL) {
        block = malloc((size_t)joint_count * 16u * sizeof(float));
        if (block == NULL) {
            return;
        }
        cache->held_matrices += joint_count;
    }
    btbh_gpu_bone_palette_cache_insert(cache, key, block, matrices);
}

bool btbh_gpu_bone_palette_cache_store_if_room(
    BTBHGPUBonePaletteCache *cache,
    const BTBHGPUBonePaletteKey *key,
    const float *matrices
) {
    if (cache == NULL ||
        key == NULL ||
        matrices == NULL ||
        key->joint_count == 0u ||
        key->joint_count > BTBH_GPU_BONE_PALETTE_BUDGET ||
        cache->full_use == cache->use ||
        btbh_gpu_bone_palette_cache_find(cache, key) != NULL) {
        return false;
    }
    if (((size_t)cache->entry_count + 1u) * 2u > cache->slot_count &&
        !btbh_gpu_bone_palette_cache_grow(cache)) {
        return false;
    }
    const uint32_t joint_count = key->joint_count;
    /* A spare of its size, else a new block within what the budget has left: no spare is freed, no palette evicted,
       and full_use stays as it is. */
    float *block = btbh_gpu_bone_palette_cache_take_spare(cache, joint_count);
    if (block == NULL) {
        if (cache->held_matrices + joint_count > BTBH_GPU_BONE_PALETTE_BUDGET) {
            return false;
        }
        block = malloc((size_t)joint_count * 16u * sizeof(float));
        if (block == NULL) {
            return false;
        }
        cache->held_matrices += joint_count;
    }
    btbh_gpu_bone_palette_cache_insert(cache, key, block, matrices);
    return true;
}

void btbh_gpu_bone_palette_cache_read(
    const BTBHGPUBonePaletteCache *cache,
    uint32_t *palette_count,
    size_t *matrix_count,
    size_t *block_matrix_count,
    size_t *bytes
) {
    uint32_t palettes = 0u;
    size_t matrices = 0u;
    size_t blocks = 0u;
    size_t total = 0u;
    if (cache != NULL) {
        palettes = cache->entry_count;
        matrices = cache->matrix_count;
        blocks = cache->held_matrices;
        total = sizeof(*cache) +
            (size_t)cache->slot_count * sizeof(*cache->slots) +
            (size_t)cache->spare_capacity * sizeof(*cache->spares) +
            cache->held_matrices * 16u * sizeof(float);
    }
    if (palette_count != NULL) {
        *palette_count = palettes;
    }
    if (matrix_count != NULL) {
        *matrix_count = matrices;
    }
    if (block_matrix_count != NULL) {
        *block_matrix_count = blocks;
    }
    if (bytes != NULL) {
        *bytes = total;
    }
}

void btbh_gpu_bone_palette_cache_destroy(BTBHGPUBonePaletteCache *cache) {
    if (cache == NULL) {
        return;
    }
    for (uint32_t index = 0u; index < cache->slot_count; index += 1u) {
        if (cache->slots[index].last_use != 0u) {
            free(cache->slots[index].matrices);
        }
    }
    for (uint32_t spare = 0u; spare < cache->spare_count; spare += 1u) {
        free(cache->spares[spare].matrices);
    }
    free(cache->spares);
    free(cache->slots);
    free(cache);
}

/* Public since 0.42.0 (btbh_gpu.h): a pose's palette as btbh_gpu_scene_prepare_bones finds or samples it for a batch of
   the pose, in the window's kept palettes. It begins no use (only a scene or a frame does) and makes no cache: a find
   marks the palette used in the cache's current use, as the scene's does. A miss keeps its palette only where there is
   room (btbh_gpu_bone_palette_cache_store_if_room, since the 0.42.0 review): a read that runs between a frame's finish
   and the next frame's scene must not evict the palettes that scene is about to copy, nor stop its stores. */
uint32_t btbh_gpu_window_animation_pose_kept_palette(
    BTBHGPUWindow *window,
    const BTBHGPUAnimationPose *pose,
    uint32_t skin_index,
    float *matrices,
    uint32_t matrix_capacity,
    uint8_t *sampled
) {
    if (window == NULL || pose == NULL || matrices == NULL) {
        return 0u;
    }
    /* The scene's joint count and key for the pose (its batch's library, clip and time are unread). */
    const uint32_t joint_count = btbh_gpu_animation_pose_skin_joint_count(pose, skin_index);
    BTBHGPUBonePaletteKey key;
    if (joint_count == 0u ||
        matrix_capacity < joint_count ||
        !btbh_gpu_bone_palette_key(NULL, pose, 0u, 0.0f, skin_index, joint_count, &key)) {
        return 0u;
    }
    const float *kept = btbh_gpu_bone_palette_cache_find(window->bone_palette_cache, &key);
    if (kept != NULL) {
        (void)memcpy(matrices, kept, (size_t)joint_count * 16u * sizeof(float));
        if (sampled != NULL) {
            *sampled = 0u;
        }
        return joint_count;
    }
    if (btbh_gpu_animation_pose_sample_skin(pose, skin_index, matrices, joint_count) == 0u) {
        return 0u;
    }
    (void)btbh_gpu_bone_palette_cache_store_if_room(window->bone_palette_cache, &key, matrices);
    if (sampled != NULL) {
        *sampled = 1u;
    }
    return joint_count;
}
