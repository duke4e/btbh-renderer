/* VK_LAYER_BTBH_gpu_fault: what the GPU was doing when it lost the device (VK_ERROR_DEVICE_LOST).

   A Vulkan layer that a game loads by environment variables, with no rebuild (README.md). It asks the driver for the
   faulting address (VK_EXT_device_fault), keeps which memory lay where (VK_EXT_device_address_binding_report) and which
   buffers and images it held, living and destroyed, and marks every draw and dispatch (VK_NV_device_diagnostic_
   checkpoints), so that the report names the draws in flight, their shaders and what they read.
   Windows only; made for the SDL GPU renderer, so it follows the calls SDL makes. */
#define WIN32_LEAN_AND_MEAN
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define VK_NO_PROTOTYPES
#include "vulkan/vulkan.h"
#include "vulkan/vk_layer.h"

#define LAYER_NAME "VK_LAYER_BTBH_gpu_fault"
#pragma comment(linker, "/EXPORT:vkNegotiateLoaderLayerInterfaceVersion")

/* ---- handles to records ---- */

typedef struct Node {
    uint64_t key;
    void *value;
    struct Node *next;
} Node;

typedef struct {
    Node *buckets[1u << 14];
} Map;

static uint32_t map_bucket(uint64_t key) {
    key ^= key >> 33;
    key *= 0xff51afd7ed558ccdull;
    key ^= key >> 33;
    return (uint32_t)(key & ((1u << 14) - 1u));
}

static void *map_get(const Map *map, uint64_t key) {
    for (Node *node = map->buckets[map_bucket(key)]; node != NULL; node = node->next) {
        if (node->key == key) {
            return node->value;
        }
    }
    return NULL;
}

static void map_set(Map *map, uint64_t key, void *value) {
    Node **bucket = &map->buckets[map_bucket(key)];
    for (Node *node = *bucket; node != NULL; node = node->next) {
        if (node->key == key) {
            node->value = value;
            return;
        }
    }
    Node *node = malloc(sizeof(Node));
    if (node != NULL) {
        node->key = key;
        node->value = value;
        node->next = *bucket;
        *bucket = node;
    }
}

static void *map_take(Map *map, uint64_t key) {
    for (Node **link = &map->buckets[map_bucket(key)]; *link != NULL; link = &(*link)->next) {
        if ((*link)->key == key) {
            Node *node = *link;
            void *value = node->value;
            *link = node->next;
            free(node);
            return value;
        }
    }
    return NULL;
}

/* ---- what is kept ---- */

#define ALIVE UINT64_MAX

/* A buffer or an image. Kept after its destruction (`destroyed`, a submit's number): the last RESOURCE_KEEP of them. */
typedef struct {
    uint64_t handle, memory, offset, size, requirement;
    uint64_t created, destroyed;
    uint32_t usage, width, height, depth, layers, levels;
    int format;
    bool image, swapchain;
} Resource;

/* A range of GPU addresses the driver reported (most name a VkDeviceMemory, which SDL cuts into resources). */
typedef struct {
    uint64_t object, base, size, bound, unbound;
    int type;
} Range;

typedef struct {
    uint64_t module, hash;
    size_t size;
} Shader;

typedef struct {
    uint64_t handle;
    bool compute;
    uint32_t stage_count;
    Shader stages[2];
    uint32_t strides[8], stride_count;
} Pipeline;

typedef struct {
    uint32_t binding, element;
    int type;
    uint64_t object, offset, range; /* a VkBuffer, or the VkImage behind the view */
} Binding;

typedef struct {
    uint32_t count;
    Binding bindings[48];
} Set;

typedef struct {
    Pipeline *graphics, *compute;
    uint64_t sets[2][4]; /* graphics, compute */
    uint64_t vertex[8], vertex_offset[8], index, index_offset;
    uint32_t index_size;
} Commands;

typedef struct {
    uint64_t number, command_buffer, submit;
    const Pipeline *pipeline;
    const char *kind;
    int64_t arguments[5];
    uint64_t sets[4], vertex[8], vertex_offset[8], index, index_offset;
    uint32_t index_size;
} Draw;

#define RESOURCE_KEEP (1u << 16)
#define RANGE_KEEP (1u << 15)
#define DRAW_KEEP (1u << 17)

typedef struct {
    void *key;
    VkDevice handle;
    VkPhysicalDevice physical;
    PFN_vkGetDeviceProcAddr next;
    bool fault, addresses, checkpoints;
    VkQueue queue;
#define DEVICE_CALLS(X) \
    X(DestroyDevice) X(GetDeviceQueue) X(QueueSubmit) X(QueuePresentKHR) X(DeviceWaitIdle) X(QueueWaitIdle) \
    X(GetFenceStatus) X(WaitForFences) X(AcquireNextImageKHR) X(CreateBuffer) X(DestroyBuffer) \
    X(GetBufferMemoryRequirements) X(BindBufferMemory) X(CreateImage) X(DestroyImage) X(GetImageMemoryRequirements) \
    X(BindImageMemory) X(CreateImageView) X(DestroyImageView) X(CreateShaderModule) X(DestroyShaderModule) \
    X(CreateGraphicsPipelines) X(CreateComputePipelines) X(UpdateDescriptorSets) X(CmdBindPipeline) \
    X(CmdBindDescriptorSets) X(CmdBindVertexBuffers) X(CmdBindIndexBuffer) X(CmdDraw) X(CmdDrawIndexed) \
    X(CmdDrawIndirect) X(CmdDrawIndexedIndirect) X(CmdDispatch) X(CmdDispatchIndirect) X(BeginCommandBuffer)
#define DECLARE(name) PFN_vk##name name;
    DEVICE_CALLS(DECLARE)
#undef DECLARE
    PFN_vkGetDeviceFaultInfoEXT GetDeviceFaultInfoEXT;
    PFN_vkCmdSetCheckpointNV CmdSetCheckpointNV;
    PFN_vkGetQueueCheckpointDataNV GetQueueCheckpointDataNV;
} Device;

typedef struct {
    void *key;
    VkInstance handle;
    PFN_vkGetInstanceProcAddr next;
    VkDebugUtilsMessengerEXT messenger;
} Instance;

static SRWLOCK lock = SRWLOCK_INIT;
static Instance instances[16];
static Device devices[16];
static Map resources, ranges, shaders, pipelines, sets, commands, views;
static Resource *resource_ring;
static Range *range_ring;
static Draw *draw_ring;
static uint64_t resource_count, range_count, draw_count, submit_count, present_count;
static volatile LONG reported;

static void *key_of(const void *handle) {
    return *(void *const *)handle;
}

static Device *device_of(const void *handle) {
    void *key = key_of(handle);
    for (uint32_t index = 0u; index < 16u; ++index) {
        if (devices[index].key == key) {
            return &devices[index];
        }
    }
    return &devices[0];
}

static Instance *instance_of(const void *handle) {
    void *key = key_of(handle);
    for (uint32_t index = 0u; index < 16u; ++index) {
        if (instances[index].key == key) {
            return &instances[index];
        }
    }
    return &instances[0];
}

static uint32_t setting(const char *name, uint32_t fallback) {
    const char *text = getenv(name);
    return text != NULL && text[0] != '\0' ? (uint32_t)strtoul(text, NULL, 10) : fallback;
}

/* ---- the report ---- */

static FILE *report_file;

static void say(const char *format, ...) {
    va_list arguments;
    va_start(arguments, format);
    if (report_file != NULL) {
        va_list copy;
        va_copy(copy, arguments);
        vfprintf(report_file, format, copy);
        va_end(copy);
        fflush(report_file);
    }
    va_end(arguments);
}

static uint64_t hash_bytes(const void *data, size_t size) {
    const uint8_t *bytes = data;
    uint64_t hash = 0xcbf29ce484222325ull;
    for (size_t index = 0u; index < size; ++index) {
        hash = (hash ^ bytes[index]) * 0x100000001b3ull;
    }
    return hash;
}

/* The compiled shader files of BTBH_GPU_FAULT_SHADERS, by hash (read at the report only). */
typedef struct {
    uint64_t hash;
    char name[96];
} ShaderFile;

static ShaderFile shader_files[1024];
static uint32_t shader_file_count;

static void read_shader_files(void) {
    const char *directory = getenv("BTBH_GPU_FAULT_SHADERS");
    char path[1024];
    WIN32_FIND_DATAA found;
    if (directory == NULL) {
        return;
    }
    snprintf(path, sizeof(path), "%s\\*.spv", directory);
    HANDLE search = FindFirstFileA(path, &found);
    if (search == INVALID_HANDLE_VALUE) {
        return;
    }
    do {
        snprintf(path, sizeof(path), "%s\\%s", directory, found.cFileName);
        FILE *file = fopen(path, "rb");
        void *data = malloc(found.nFileSizeLow + 1u);
        if (file != NULL && data != NULL && shader_file_count < 1024u) {
            const size_t size = fread(data, 1u, found.nFileSizeLow, file);
            ShaderFile *entry = &shader_files[shader_file_count++];
            entry->hash = hash_bytes(data, size);
            snprintf(entry->name, sizeof(entry->name), "%s", found.cFileName);
        }
        free(data);
        if (file != NULL) {
            fclose(file);
        }
    } while (FindNextFileA(search, &found));
    FindClose(search);
}

static void say_shader(const Shader *shader) {
    for (uint32_t index = 0u; index < shader_file_count; ++index) {
        if (shader_files[index].hash == shader->hash) {
            say(" %s", shader_files[index].name);
            return;
        }
    }
    say(" shader %016llx (%zu bytes)", (unsigned long long)shader->hash, shader->size);
}

/* Where a resource lies: in the newest range of its VkDeviceMemory, at its offset. (NVIDIA's driver reports an image's
   own range at its memory's start, so that one is only used when the memory's isn't known. 0: neither is.) */
static uint64_t address_of(const Resource *resource) {
    const Range *range = resource->memory != 0u ? map_get(&ranges, resource->memory) : NULL;
    if (range != NULL) {
        return range->base + resource->offset;
    }
    range = map_get(&ranges, resource->handle);
    return range != NULL ? range->base : 0u;
}

static void say_resource(const Resource *resource) {
    const uint64_t address = address_of(resource);
    if (resource->image) {
        say("image %llx %ux%ux%u, %u layers, %u levels, format %d, usage %x", (unsigned long long)resource->handle,
            resource->width, resource->height, resource->depth, resource->layers, resource->levels, resource->format,
            resource->usage);
    } else {
        say("buffer %llx of %llu bytes, usage %x", (unsigned long long)resource->handle,
            (unsigned long long)resource->size, resource->usage);
    }
    if (address != 0u) {
        say(", at %llx..%llx", (unsigned long long)address, (unsigned long long)(address + resource->requirement));
    }
    say(", made at submit %llu", (unsigned long long)resource->created);
    if (resource->destroyed != ALIVE) {
        say(", DESTROYED at submit %llu", (unsigned long long)resource->destroyed);
    }
    say("\n");
}

static void say_object(const char *what, uint64_t object, uint64_t offset, uint64_t range) {
    const Resource *resource = map_get(&resources, object);
    say("      %s", what);
    if (offset != 0u || (range != 0u && range != VK_WHOLE_SIZE)) {
        say(" (from %llu, %lld bytes)", (unsigned long long)offset, (long long)range);
    }
    say(": ");
    if (resource == NULL) {
        say("unknown object %llx\n", (unsigned long long)object);
    } else {
        say_resource(resource);
    }
}

static void say_draw(const Draw *draw, bool details) {
    say("  #%llu %s", (unsigned long long)draw->number, draw->kind);
    for (uint32_t index = 0u; index < 5u; ++index) {
        say(" %lld", (long long)draw->arguments[index]);
    }
    say(", recorded at submit %llu in %llx:", (unsigned long long)draw->submit,
        (unsigned long long)draw->command_buffer);
    if (draw->pipeline != NULL) {
        for (uint32_t stage = 0u; stage < draw->pipeline->stage_count; ++stage) {
            say_shader(&draw->pipeline->stages[stage]);
        }
    }
    say("\n");
    if (!details) {
        return;
    }
    if (draw->index != 0u && strstr(draw->kind, "indexed") != NULL) {
        say("      index size %u\n", draw->index_size);
        say_object("index buffer", draw->index, draw->index_offset, 0u);
    }
    for (uint32_t slot = 0u; slot < 8u; ++slot) {
        if (draw->vertex[slot] != 0u && draw->pipeline != NULL && slot < draw->pipeline->stride_count) {
            char name[48];
            snprintf(name, sizeof(name), "vertex buffer %u, stride %u", slot, draw->pipeline->strides[slot]);
            say_object(name, draw->vertex[slot], draw->vertex_offset[slot], 0u);
        }
    }
    for (uint32_t index = 0u; index < 4u; ++index) {
        const Set *set = draw->sets[index] != 0u ? map_get(&sets, draw->sets[index]) : NULL;
        for (uint32_t entry = 0u; set != NULL && entry < set->count; ++entry) {
            const Binding *binding = &set->bindings[entry];
            char name[48];
            snprintf(name, sizeof(name), "set %u binding %u, type %d", index, binding->binding, binding->type);
            say_object(name, binding->object, binding->offset, binding->range);
        }
    }
}

/* What lay at an address, and what lies nearest below and above it. */
static void say_address(uint64_t address) {
    const uint64_t kept_ranges = range_count < RANGE_KEEP ? range_count : RANGE_KEEP;
    const uint64_t kept_resources = resource_count < RESOURCE_KEEP ? resource_count : RESOURCE_KEEP;
    const Resource *below = NULL, *above = NULL;
    bool inside = false;
    for (uint64_t index = 0u; index < kept_ranges; ++index) {
        const Range *range = &range_ring[index];
        /* (An image's own range starts at its memory's start: see address_of.) */
        if (range->type != VK_OBJECT_TYPE_IMAGE &&
            address >= range->base && address < range->base + range->size) {
            say("    in a range the driver bound: object %llx (type %d), %llx, %llu bytes, bound at submit %llu, ",
                (unsigned long long)range->object, range->type, (unsigned long long)range->base,
                (unsigned long long)range->size, (unsigned long long)range->bound);
            if (range->unbound == ALIVE) {
                say("still bound\n");
            } else {
                say("UNBOUND at submit %llu\n", (unsigned long long)range->unbound);
            }
            for (uint64_t entry = 0u; entry < kept_resources; ++entry) {
                const Resource *resource = &resource_ring[entry];
                if (resource->memory == range->object &&
                    address - range->base >= resource->offset &&
                    address - range->base < resource->offset + resource->requirement) {
                    say("      held ");
                    say_resource(resource);
                    inside = true;
                }
            }
        }
    }
    for (uint64_t entry = 0u; entry < kept_resources; ++entry) {
        const Resource *resource = &resource_ring[entry];
        const uint64_t base = resource->destroyed == ALIVE ? address_of(resource) : 0u;
        if (base == 0u) {
            continue;
        }
        if (base <= address && (below == NULL || base > address_of(below))) {
            below = resource;
        }
        if (base > address && (above == NULL || base < address_of(above))) {
            above = resource;
        }
    }
    if (!inside) {
        say("    in no resource this layer knows\n");
    }
    if (below != NULL) {
        say("    nearest living below, %llu bytes past its end: ",
            (unsigned long long)(address > address_of(below) + below->requirement ?
                address - address_of(below) - below->requirement : 0u));
        say_resource(below);
    }
    if (above != NULL) {
        say("    nearest living above, %llu bytes before it: ", (unsigned long long)(address_of(above) - address));
        say_resource(above);
    }
}

static const char *const address_types[] = {"none", "invalid read", "invalid write", "invalid execute",
    "instruction pointer (unknown)", "instruction pointer (invalid)", "instruction pointer (fault)"};

/* Once a process. `test`: no device is lost, so the driver isn't asked (BTBH_GPU_FAULT_TEST). */
static void report(Device *device, const char *call, bool test) {
    if (InterlockedCompareExchange(&reported, 1, 0) != 0) {
        return;
    }
    char path[1024];
    const char *directory = getenv("BTBH_GPU_FAULT_DIR");
    snprintf(path, sizeof(path), "%s\\gpu_fault_%lu.txt", directory != NULL ? directory : ".",
        (unsigned long)GetCurrentProcessId());
    AcquireSRWLockExclusive(&lock);
    report_file = fopen(path, "w");
    read_shader_files();
    say("%s: %s, %s\n", LAYER_NAME, test ? "a TEST report, nothing was lost" : "VK_ERROR_DEVICE_LOST", call);
    say("submits %llu, presents %llu, draws and dispatches %llu; resources made %llu, address ranges %llu\n",
        (unsigned long long)submit_count, (unsigned long long)present_count, (unsigned long long)draw_count,
        (unsigned long long)resource_count, (unsigned long long)range_count);
    say("driver: fault info %s, address ranges %s, checkpoints %s\n\n", device->fault ? "yes" : "no",
        device->addresses ? "yes" : "no", device->checkpoints ? "yes" : "no");

    if (!test && device->fault) {
        VkDeviceFaultCountsEXT counts = {VK_STRUCTURE_TYPE_DEVICE_FAULT_COUNTS_EXT};
        VkDeviceFaultInfoEXT info = {VK_STRUCTURE_TYPE_DEVICE_FAULT_INFO_EXT};
        VkResult result = device->GetDeviceFaultInfoEXT(device->handle, &counts, NULL);
        say("fault info: result %d, %u addresses, %u vendor codes, %llu bytes of vendor data\n", result,
            counts.addressInfoCount, counts.vendorInfoCount, (unsigned long long)counts.vendorBinarySize);
        info.pAddressInfos = calloc(counts.addressInfoCount + 1u, sizeof(*info.pAddressInfos));
        info.pVendorInfos = calloc(counts.vendorInfoCount + 1u, sizeof(*info.pVendorInfos));
        info.pVendorBinaryData = calloc((size_t)counts.vendorBinarySize + 1u, 1u);
        result = device->GetDeviceFaultInfoEXT(device->handle, &counts, &info);
        say("  result %d: %s\n", result, info.description);
        for (uint32_t index = 0u; index < counts.vendorInfoCount; ++index) {
            say("  vendor: %s, code %llx, data %llx\n", info.pVendorInfos[index].description,
                (unsigned long long)info.pVendorInfos[index].vendorFaultCode,
                (unsigned long long)info.pVendorInfos[index].vendorFaultData);
        }
        for (uint32_t index = 0u; index < counts.addressInfoCount; ++index) {
            const VkDeviceFaultAddressInfoEXT *address = &info.pAddressInfos[index];
            say("  %s at %llx (precision %llu)\n",
                (uint32_t)address->addressType < 7u ? address_types[address->addressType] : "?",
                (unsigned long long)address->reportedAddress, (unsigned long long)address->addressPrecision);
            say_address(address->reportedAddress);
        }
        if (counts.vendorBinarySize > 0u) {
            char binary[1040];
            snprintf(binary, sizeof(binary), "%s.bin", path);
            FILE *file = fopen(binary, "wb");
            if (file != NULL) {
                fwrite(info.pVendorBinaryData, 1u, (size_t)counts.vendorBinarySize, file);
                fclose(file);
            }
        }
    }

    uint64_t first = draw_count > 8u ? draw_count - 8u : 0u, last = draw_count;
    if (!test && device->checkpoints && device->queue != VK_NULL_HANDLE) {
        VkCheckpointDataNV data[64];
        uint32_t count = 64u;
        for (uint32_t index = 0u; index < 64u; ++index) {
            data[index] = (VkCheckpointDataNV){VK_STRUCTURE_TYPE_CHECKPOINT_DATA_NV};
        }
        device->GetQueueCheckpointDataNV(device->queue, &count, data);
        say("\ncheckpoints: %u (what each stage reached last)\n", count);
        uint64_t low = UINT64_MAX, high = 0u;
        for (uint32_t index = 0u; index < count; ++index) {
            const uint64_t number = (uint64_t)(uintptr_t)data[index].pCheckpointMarker;
            say("  stage %x: #%llu\n", data[index].stage, (unsigned long long)number);
            low = number != 0u && number < low ? number : low;
            high = number > high ? number : high;
        }
        if (high != 0u) {
            first = low > 2u ? low - 2u : 0u;
            last = high + 2u < draw_count ? high + 2u : draw_count;
        }
    }
    if (last - first > 400u) {
        say("(%llu draws between them: the last 400)\n", (unsigned long long)(last - first));
        first = last - 400u;
    }
    say("\ndraws #%llu to #%llu, with what they read:\n", (unsigned long long)first + 1u, (unsigned long long)last);
    for (uint64_t number = first; number < last; ++number) {
        if (draw_count - number <= DRAW_KEEP) {
            say_draw(&draw_ring[number % DRAW_KEEP], true);
        }
    }

    say("\nresources destroyed in the last 12 submits:\n");
    const uint64_t kept = resource_count < RESOURCE_KEEP ? resource_count : RESOURCE_KEEP;
    for (uint64_t index = 0u; index < kept; ++index) {
        const Resource *resource = &resource_ring[index];
        if (resource->destroyed != ALIVE && resource->destroyed + 12u >= submit_count) {
            say("  ");
            say_resource(resource);
        }
    }
    if (test) {
        /* The address test: a living buffer's and a destroyed one's, as the driver would name them. */
        for (int alive = 1; alive >= 0; --alive) {
            for (uint64_t index = kept; index-- > 0u;) {
                const Resource *resource = &resource_ring[index];
                if ((resource->destroyed == ALIVE) == (alive != 0) && !resource->image && address_of(resource) != 0u) {
                    say("\ntest address, inside %s buffer %llx: %llx\n", alive ? "living" : "destroyed",
                        (unsigned long long)resource->handle, (unsigned long long)address_of(resource) + 16u);
                    say_address(address_of(resource) + 16u);
                    break;
                }
            }
        }
    }
    say("\nend of report\n");
    if (report_file != NULL) {
        fclose(report_file);
        report_file = NULL;
    }
    ReleaseSRWLockExclusive(&lock);
    fprintf(stderr, "%s: %s; the report is in %s\n", LAYER_NAME, test ? "test" : "the device was lost", path);
    fflush(stderr);
}

static VkResult watch(Device *device, VkResult result, const char *call) {
    if (result == VK_ERROR_DEVICE_LOST) {
        report(device, call, false);
    }
    return result;
}

/* ---- memory ---- */

static VKAPI_ATTR VkBool32 VKAPI_CALL on_message(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
    VkDebugUtilsMessageTypeFlagsEXT types, const VkDebugUtilsMessengerCallbackDataEXT *data, void *user) {
    (void)severity;
    (void)user;
    if ((types & VK_DEBUG_UTILS_MESSAGE_TYPE_DEVICE_ADDRESS_BINDING_BIT_EXT) == 0u) {
        return VK_FALSE;
    }
    const VkDeviceAddressBindingCallbackDataEXT *binding = NULL;
    for (const VkBaseInStructure *next = data->pNext; next != NULL; next = next->pNext) {
        if (next->sType == VK_STRUCTURE_TYPE_DEVICE_ADDRESS_BINDING_CALLBACK_DATA_EXT) {
            binding = (const VkDeviceAddressBindingCallbackDataEXT *)next;
        }
    }
    if (binding == NULL || data->objectCount == 0u) {
        return VK_FALSE;
    }
    const uint64_t object = data->pObjects[0].objectHandle;
    AcquireSRWLockExclusive(&lock);
    if (binding->bindingType == VK_DEVICE_ADDRESS_BINDING_TYPE_BIND_EXT) {
        Range *range = &range_ring[range_count++ % RANGE_KEEP];
        *range = (Range){object, binding->baseAddress, binding->size, submit_count, ALIVE,
            (int)data->pObjects[0].objectType};
        map_set(&ranges, object, range);
    } else {
        Range *range = map_take(&ranges, object);
        if (range != NULL) {
            range->unbound = submit_count;
        }
    }
    ReleaseSRWLockExclusive(&lock);
    return VK_FALSE;
}

static void add_resource(Resource resource) {
    AcquireSRWLockExclusive(&lock);
    Resource *slot = &resource_ring[resource_count++ % RESOURCE_KEEP];
    /* (A living resource older than the last 65,536 made leaves its slot: its handle would name another one.) */
    if (slot->handle != 0u && map_get(&resources, slot->handle) == slot) {
        map_take(&resources, slot->handle);
    }
    resource.created = submit_count;
    resource.destroyed = ALIVE;
    *slot = resource;
    map_set(&resources, resource.handle, slot);
    ReleaseSRWLockExclusive(&lock);
}

static void bind_resource(uint64_t handle, uint64_t memory, uint64_t offset, uint64_t requirement) {
    AcquireSRWLockExclusive(&lock);
    Resource *resource = map_get(&resources, handle);
    if (resource != NULL) {
        resource->memory = memory;
        resource->offset = offset;
        resource->requirement = requirement;
    }
    ReleaseSRWLockExclusive(&lock);
}

/* (The record stays reachable by its handle until the handle is used again: a draw that names it must find it.) */
static void end_resource(uint64_t handle) {
    AcquireSRWLockExclusive(&lock);
    Resource *resource = map_get(&resources, handle);
    if (resource != NULL) {
        resource->destroyed = submit_count;
    }
    ReleaseSRWLockExclusive(&lock);
}

static VKAPI_ATTR VkResult VKAPI_CALL layer_CreateBuffer(VkDevice handle, const VkBufferCreateInfo *info,
    const VkAllocationCallbacks *allocator, VkBuffer *buffer) {
    const VkResult result = device_of(handle)->CreateBuffer(handle, info, allocator, buffer);
    if (result == VK_SUCCESS) {
        add_resource((Resource){.handle = (uint64_t)*buffer, .size = info->size, .usage = info->usage});
    }
    return result;
}

static VKAPI_ATTR void VKAPI_CALL layer_DestroyBuffer(VkDevice handle, VkBuffer buffer,
    const VkAllocationCallbacks *allocator) {
    end_resource((uint64_t)buffer);
    device_of(handle)->DestroyBuffer(handle, buffer, allocator);
}

static VKAPI_ATTR VkResult VKAPI_CALL layer_BindBufferMemory(VkDevice handle, VkBuffer buffer, VkDeviceMemory memory,
    VkDeviceSize offset) {
    Device *device = device_of(handle);
    VkMemoryRequirements requirements;
    device->GetBufferMemoryRequirements(handle, buffer, &requirements);
    bind_resource((uint64_t)buffer, (uint64_t)memory, offset, requirements.size);
    return device->BindBufferMemory(handle, buffer, memory, offset);
}

static VKAPI_ATTR VkResult VKAPI_CALL layer_CreateImage(VkDevice handle, const VkImageCreateInfo *info,
    const VkAllocationCallbacks *allocator, VkImage *image) {
    const VkResult result = device_of(handle)->CreateImage(handle, info, allocator, image);
    if (result == VK_SUCCESS) {
        add_resource((Resource){.handle = (uint64_t)*image, .image = true, .usage = info->usage,
            .width = info->extent.width, .height = info->extent.height, .depth = info->extent.depth,
            .layers = info->arrayLayers, .levels = info->mipLevels, .format = (int)info->format});
    }
    return result;
}

static VKAPI_ATTR void VKAPI_CALL layer_DestroyImage(VkDevice handle, VkImage image,
    const VkAllocationCallbacks *allocator) {
    end_resource((uint64_t)image);
    device_of(handle)->DestroyImage(handle, image, allocator);
}

static VKAPI_ATTR VkResult VKAPI_CALL layer_BindImageMemory(VkDevice handle, VkImage image, VkDeviceMemory memory,
    VkDeviceSize offset) {
    Device *device = device_of(handle);
    VkMemoryRequirements requirements;
    device->GetImageMemoryRequirements(handle, image, &requirements);
    bind_resource((uint64_t)image, (uint64_t)memory, offset, requirements.size);
    return device->BindImageMemory(handle, image, memory, offset);
}

static VKAPI_ATTR VkResult VKAPI_CALL layer_CreateImageView(VkDevice handle, const VkImageViewCreateInfo *info,
    const VkAllocationCallbacks *allocator, VkImageView *view) {
    const VkResult result = device_of(handle)->CreateImageView(handle, info, allocator, view);
    if (result == VK_SUCCESS) {
        AcquireSRWLockExclusive(&lock);
        map_set(&views, (uint64_t)*view, (void *)(uintptr_t)(uint64_t)info->image);
        ReleaseSRWLockExclusive(&lock);
    }
    return result;
}

static VKAPI_ATTR void VKAPI_CALL layer_DestroyImageView(VkDevice handle, VkImageView view,
    const VkAllocationCallbacks *allocator) {
    AcquireSRWLockExclusive(&lock);
    map_take(&views, (uint64_t)view);
    ReleaseSRWLockExclusive(&lock);
    device_of(handle)->DestroyImageView(handle, view, allocator);
}

/* ---- pipelines and descriptors ---- */

static VKAPI_ATTR VkResult VKAPI_CALL layer_CreateShaderModule(VkDevice handle, const VkShaderModuleCreateInfo *info,
    const VkAllocationCallbacks *allocator, VkShaderModule *module) {
    const VkResult result = device_of(handle)->CreateShaderModule(handle, info, allocator, module);
    Shader *shader = result == VK_SUCCESS ? malloc(sizeof(Shader)) : NULL;
    if (shader != NULL) {
        *shader = (Shader){(uint64_t)*module, hash_bytes(info->pCode, info->codeSize), info->codeSize};
        AcquireSRWLockExclusive(&lock);
        map_set(&shaders, shader->module, shader);
        ReleaseSRWLockExclusive(&lock);
    }
    return result;
}

static VKAPI_ATTR void VKAPI_CALL layer_DestroyShaderModule(VkDevice handle, VkShaderModule module,
    const VkAllocationCallbacks *allocator) {
    AcquireSRWLockExclusive(&lock);
    free(map_take(&shaders, (uint64_t)module));
    ReleaseSRWLockExclusive(&lock);
    device_of(handle)->DestroyShaderModule(handle, module, allocator);
}

/* (Pipelines' records are never freed: a kept draw may name one that is gone. A few hundred bytes each.) */
static void add_pipeline(uint64_t handle, bool compute, uint32_t stage_count,
    const VkPipelineShaderStageCreateInfo *stages, const VkPipelineVertexInputStateCreateInfo *input) {
    Pipeline *pipeline = handle != 0u ? calloc(1u, sizeof(Pipeline)) : NULL;
    if (pipeline == NULL) {
        return;
    }
    pipeline->handle = handle;
    pipeline->compute = compute;
    AcquireSRWLockExclusive(&lock);
    for (uint32_t index = 0u; index < stage_count && index < 2u; ++index) {
        const Shader *shader = map_get(&shaders, (uint64_t)stages[index].module);
        if (shader != NULL) {
            pipeline->stages[pipeline->stage_count++] = *shader;
        }
    }
    for (uint32_t index = 0u; input != NULL && index < input->vertexBindingDescriptionCount; ++index) {
        const VkVertexInputBindingDescription *binding = &input->pVertexBindingDescriptions[index];
        if (binding->binding < 8u) {
            pipeline->strides[binding->binding] = binding->stride;
            if (pipeline->stride_count <= binding->binding) {
                pipeline->stride_count = binding->binding + 1u;
            }
        }
    }
    map_set(&pipelines, handle, pipeline);
    ReleaseSRWLockExclusive(&lock);
}

static VKAPI_ATTR VkResult VKAPI_CALL layer_CreateGraphicsPipelines(VkDevice handle, VkPipelineCache cache,
    uint32_t count, const VkGraphicsPipelineCreateInfo *infos, const VkAllocationCallbacks *allocator,
    VkPipeline *created) {
    const VkResult result =
        device_of(handle)->CreateGraphicsPipelines(handle, cache, count, infos, allocator, created);
    for (uint32_t index = 0u; result == VK_SUCCESS && index < count; ++index) {
        add_pipeline((uint64_t)created[index], false, infos[index].stageCount, infos[index].pStages,
            infos[index].pVertexInputState);
    }
    return result;
}

static VKAPI_ATTR VkResult VKAPI_CALL layer_CreateComputePipelines(VkDevice handle, VkPipelineCache cache,
    uint32_t count, const VkComputePipelineCreateInfo *infos, const VkAllocationCallbacks *allocator,
    VkPipeline *created) {
    const VkResult result = device_of(handle)->CreateComputePipelines(handle, cache, count, infos, allocator, created);
    for (uint32_t index = 0u; result == VK_SUCCESS && index < count; ++index) {
        add_pipeline((uint64_t)created[index], true, 1u, &infos[index].stage, NULL);
    }
    return result;
}

static VKAPI_ATTR void VKAPI_CALL layer_UpdateDescriptorSets(VkDevice handle, uint32_t write_count,
    const VkWriteDescriptorSet *writes, uint32_t copy_count, const VkCopyDescriptorSet *copies) {
    AcquireSRWLockExclusive(&lock);
    for (uint32_t index = 0u; index < write_count; ++index) {
        const VkWriteDescriptorSet *write = &writes[index];
        Set *set = map_get(&sets, (uint64_t)write->dstSet);
        if (set == NULL) {
            set = calloc(1u, sizeof(Set));
            if (set == NULL) {
                continue;
            }
            map_set(&sets, (uint64_t)write->dstSet, set);
        }
        for (uint32_t element = 0u; element < write->descriptorCount; ++element) {
            Binding binding = {write->dstBinding, write->dstArrayElement + element, (int)write->descriptorType};
            if (write->pBufferInfo != NULL && write->descriptorType >= VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER &&
                write->descriptorType <= VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC) {
                binding.object = (uint64_t)write->pBufferInfo[element].buffer;
                binding.offset = write->pBufferInfo[element].offset;
                binding.range = write->pBufferInfo[element].range;
            } else if (write->pImageInfo != NULL) {
                binding.object = (uint64_t)(uintptr_t)map_get(&views,
                    (uint64_t)write->pImageInfo[element].imageView);
            }
            uint32_t slot = 0u;
            while (slot < set->count && (set->bindings[slot].binding != binding.binding ||
                                         set->bindings[slot].element != binding.element)) {
                ++slot;
            }
            if (slot < 48u) {
                set->bindings[slot] = binding;
                set->count = slot == set->count ? slot + 1u : set->count;
            }
        }
    }
    ReleaseSRWLockExclusive(&lock);
    device_of(handle)->UpdateDescriptorSets(handle, write_count, writes, copy_count, copies);
}

/* ---- commands ---- */

/* (A command buffer is recorded by one thread at a time, so its state needs the lock only to be found.) */
static Commands *commands_of(VkCommandBuffer buffer) {
    const uint64_t key = (uint64_t)(uintptr_t)buffer;
    AcquireSRWLockShared(&lock);
    Commands *state = map_get(&commands, key);
    ReleaseSRWLockShared(&lock);
    if (state == NULL) {
        state = calloc(1u, sizeof(Commands));
        AcquireSRWLockExclusive(&lock);
        map_set(&commands, key, state);
        ReleaseSRWLockExclusive(&lock);
    }
    return state;
}

static void mark(Device *device, VkCommandBuffer buffer, const char *kind, bool compute, int64_t a, int64_t b,
    int64_t c, int64_t d, int64_t e) {
    const Commands *state = commands_of(buffer);
    AcquireSRWLockExclusive(&lock);
    Draw *draw = &draw_ring[draw_count % DRAW_KEEP];
    const uint64_t number = ++draw_count;
    *draw = (Draw){.number = number, .command_buffer = (uint64_t)(uintptr_t)buffer, .submit = submit_count,
        .pipeline = compute ? state->compute : state->graphics, .kind = kind, .arguments = {a, b, c, d, e}};
    memcpy(draw->sets, state->sets[compute ? 1 : 0], sizeof(draw->sets));
    if (!compute) {
        memcpy(draw->vertex, state->vertex, sizeof(draw->vertex));
        memcpy(draw->vertex_offset, state->vertex_offset, sizeof(draw->vertex_offset));
        draw->index = state->index;
        draw->index_offset = state->index_offset;
        draw->index_size = state->index_size;
    }
    ReleaseSRWLockExclusive(&lock);
    if (device->checkpoints) {
        device->CmdSetCheckpointNV(buffer, (const void *)(uintptr_t)number);
    }
}

static VKAPI_ATTR VkResult VKAPI_CALL layer_BeginCommandBuffer(VkCommandBuffer buffer,
    const VkCommandBufferBeginInfo *info) {
    memset(commands_of(buffer), 0, sizeof(Commands));
    return device_of(buffer)->BeginCommandBuffer(buffer, info);
}

static VKAPI_ATTR void VKAPI_CALL layer_CmdBindPipeline(VkCommandBuffer buffer, VkPipelineBindPoint point,
    VkPipeline pipeline) {
    Commands *state = commands_of(buffer);
    AcquireSRWLockShared(&lock);
    Pipeline *record = map_get(&pipelines, (uint64_t)pipeline);
    ReleaseSRWLockShared(&lock);
    if (point == VK_PIPELINE_BIND_POINT_COMPUTE) {
        state->compute = record;
    } else {
        state->graphics = record;
    }
    device_of(buffer)->CmdBindPipeline(buffer, point, pipeline);
}

static VKAPI_ATTR void VKAPI_CALL layer_CmdBindDescriptorSets(VkCommandBuffer buffer, VkPipelineBindPoint point,
    VkPipelineLayout layout, uint32_t first, uint32_t count, const VkDescriptorSet *bound, uint32_t offset_count,
    const uint32_t *offsets) {
    Commands *state = commands_of(buffer);
    for (uint32_t index = 0u; index < count && first + index < 4u; ++index) {
        state->sets[point == VK_PIPELINE_BIND_POINT_COMPUTE ? 1 : 0][first + index] = (uint64_t)bound[index];
    }
    device_of(buffer)->CmdBindDescriptorSets(buffer, point, layout, first, count, bound, offset_count, offsets);
}

static VKAPI_ATTR void VKAPI_CALL layer_CmdBindVertexBuffers(VkCommandBuffer buffer, uint32_t first, uint32_t count,
    const VkBuffer *buffers, const VkDeviceSize *offsets) {
    Commands *state = commands_of(buffer);
    for (uint32_t index = 0u; index < count && first + index < 8u; ++index) {
        state->vertex[first + index] = (uint64_t)buffers[index];
        state->vertex_offset[first + index] = offsets[index];
    }
    device_of(buffer)->CmdBindVertexBuffers(buffer, first, count, buffers, offsets);
}

static VKAPI_ATTR void VKAPI_CALL layer_CmdBindIndexBuffer(VkCommandBuffer buffer, VkBuffer index, VkDeviceSize offset,
    VkIndexType type) {
    Commands *state = commands_of(buffer);
    state->index = (uint64_t)index;
    state->index_offset = offset;
    state->index_size = type == VK_INDEX_TYPE_UINT16 ? 2u : 4u;
    device_of(buffer)->CmdBindIndexBuffer(buffer, index, offset, type);
}

static VKAPI_ATTR void VKAPI_CALL layer_CmdDraw(VkCommandBuffer buffer, uint32_t vertices, uint32_t instance_count,
    uint32_t first_vertex, uint32_t first_instance) {
    Device *device = device_of(buffer);
    mark(device, buffer, "draw (vertices, instances, first vertex, first instance)", false, vertices, instance_count,
        first_vertex, first_instance, 0);
    device->CmdDraw(buffer, vertices, instance_count, first_vertex, first_instance);
}

static VKAPI_ATTR void VKAPI_CALL layer_CmdDrawIndexed(VkCommandBuffer buffer, uint32_t indices,
    uint32_t instance_count, uint32_t first_index, int32_t vertex_offset, uint32_t first_instance) {
    Device *device = device_of(buffer);
    mark(device, buffer, "indexed draw (indices, instances, first index, vertex offset, first instance)", false,
        indices, instance_count, first_index, vertex_offset, first_instance);
    device->CmdDrawIndexed(buffer, indices, instance_count, first_index, vertex_offset, first_instance);
}

static VKAPI_ATTR void VKAPI_CALL layer_CmdDrawIndirect(VkCommandBuffer buffer, VkBuffer arguments,
    VkDeviceSize offset, uint32_t count, uint32_t stride) {
    Device *device = device_of(buffer);
    mark(device, buffer, "indirect draw (buffer, offset, count, stride)", false, (int64_t)(uint64_t)arguments,
        (int64_t)offset, count, stride, 0);
    device->CmdDrawIndirect(buffer, arguments, offset, count, stride);
}

static VKAPI_ATTR void VKAPI_CALL layer_CmdDrawIndexedIndirect(VkCommandBuffer buffer, VkBuffer arguments,
    VkDeviceSize offset, uint32_t count, uint32_t stride) {
    Device *device = device_of(buffer);
    mark(device, buffer, "indirect indexed draw (buffer, offset, count, stride)", false, (int64_t)(uint64_t)arguments,
        (int64_t)offset, count, stride, 0);
    device->CmdDrawIndexedIndirect(buffer, arguments, offset, count, stride);
}

static VKAPI_ATTR void VKAPI_CALL layer_CmdDispatch(VkCommandBuffer buffer, uint32_t x, uint32_t y, uint32_t z) {
    Device *device = device_of(buffer);
    mark(device, buffer, "dispatch (groups)", true, x, y, z, 0, 0);
    device->CmdDispatch(buffer, x, y, z);
}

static VKAPI_ATTR void VKAPI_CALL layer_CmdDispatchIndirect(VkCommandBuffer buffer, VkBuffer arguments,
    VkDeviceSize offset) {
    Device *device = device_of(buffer);
    mark(device, buffer, "indirect dispatch (buffer, offset)", true, (int64_t)(uint64_t)arguments, (int64_t)offset, 0,
        0, 0);
    device->CmdDispatchIndirect(buffer, arguments, offset);
}

/* ---- where a lost device shows ---- */

static VKAPI_ATTR void VKAPI_CALL layer_GetDeviceQueue(VkDevice handle, uint32_t family, uint32_t index,
    VkQueue *queue) {
    Device *device = device_of(handle);
    device->GetDeviceQueue(handle, family, index, queue);
    device->queue = *queue;
}

static VKAPI_ATTR VkResult VKAPI_CALL layer_QueueSubmit(VkQueue queue, uint32_t count, const VkSubmitInfo *infos,
    VkFence fence) {
    Device *device = device_of(queue);
    const VkResult result = device->QueueSubmit(queue, count, infos, fence);
    AcquireSRWLockExclusive(&lock);
    const uint64_t number = ++submit_count;
    ReleaseSRWLockExclusive(&lock);
    const uint32_t test = setting("BTBH_GPU_FAULT_TEST", 0u);
    if (test != 0u && number == test) {
        report(device, "BTBH_GPU_FAULT_TEST", true);
    }
    return watch(device, result, "vkQueueSubmit");
}

static VKAPI_ATTR VkResult VKAPI_CALL layer_QueuePresentKHR(VkQueue queue, const VkPresentInfoKHR *info) {
    Device *device = device_of(queue);
    AcquireSRWLockExclusive(&lock);
    ++present_count;
    ReleaseSRWLockExclusive(&lock);
    return watch(device, device->QueuePresentKHR(queue, info), "vkQueuePresentKHR");
}

static VKAPI_ATTR VkResult VKAPI_CALL layer_DeviceWaitIdle(VkDevice handle) {
    Device *device = device_of(handle);
    return watch(device, device->DeviceWaitIdle(handle), "vkDeviceWaitIdle");
}

static VKAPI_ATTR VkResult VKAPI_CALL layer_QueueWaitIdle(VkQueue queue) {
    Device *device = device_of(queue);
    return watch(device, device->QueueWaitIdle(queue), "vkQueueWaitIdle");
}

static VKAPI_ATTR VkResult VKAPI_CALL layer_GetFenceStatus(VkDevice handle, VkFence fence) {
    Device *device = device_of(handle);
    return watch(device, device->GetFenceStatus(handle, fence), "vkGetFenceStatus");
}

static VKAPI_ATTR VkResult VKAPI_CALL layer_WaitForFences(VkDevice handle, uint32_t count, const VkFence *fences,
    VkBool32 all, uint64_t timeout) {
    Device *device = device_of(handle);
    return watch(device, device->WaitForFences(handle, count, fences, all, timeout), "vkWaitForFences");
}

static VKAPI_ATTR VkResult VKAPI_CALL layer_AcquireNextImageKHR(VkDevice handle, VkSwapchainKHR swapchain,
    uint64_t timeout, VkSemaphore semaphore, VkFence fence, uint32_t *index) {
    Device *device = device_of(handle);
    return watch(device, device->AcquireNextImageKHR(handle, swapchain, timeout, semaphore, fence, index),
        "vkAcquireNextImageKHR");
}

/* ---- the instance and the device ---- */

static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL layer_GetInstanceProcAddr(VkInstance instance, const char *name);
static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL layer_GetDeviceProcAddr(VkDevice device, const char *name);

static VKAPI_ATTR VkResult VKAPI_CALL layer_CreateInstance(const VkInstanceCreateInfo *info,
    const VkAllocationCallbacks *allocator, VkInstance *created) {
    VkLayerInstanceCreateInfo *link = (VkLayerInstanceCreateInfo *)info->pNext;
    while (link != NULL && !(link->sType == VK_STRUCTURE_TYPE_LOADER_INSTANCE_CREATE_INFO &&
                             link->function == VK_LAYER_LINK_INFO)) {
        link = (VkLayerInstanceCreateInfo *)link->pNext;
    }
    if (link == NULL) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    const PFN_vkGetInstanceProcAddr next = link->u.pLayerInfo->pfnNextGetInstanceProcAddr;
    link->u.pLayerInfo = link->u.pLayerInfo->pNext;
    const VkResult result =
        ((PFN_vkCreateInstance)next(VK_NULL_HANDLE, "vkCreateInstance"))(info, allocator, created);
    if (result != VK_SUCCESS) {
        return result;
    }
    AcquireSRWLockExclusive(&lock);
    if (draw_ring == NULL) {
        resource_ring = calloc(RESOURCE_KEEP, sizeof(Resource));
        range_ring = calloc(RANGE_KEEP, sizeof(Range));
        draw_ring = calloc(DRAW_KEEP, sizeof(Draw));
    }
    Instance *instance = NULL;
    for (uint32_t index = 0u; index < 16u && instance == NULL; ++index) {
        instance = instances[index].key == NULL ? &instances[index] : NULL;
    }
    if (instance != NULL) {
        *instance = (Instance){key_of(*created), *created, next};
    }
    ReleaseSRWLockExclusive(&lock);
    if (instance == NULL || resource_ring == NULL || range_ring == NULL || draw_ring == NULL) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    /* (Needs VK_EXT_debug_utils on the instance: SDL asks for it whenever the loader has it.) */
    const PFN_vkCreateDebugUtilsMessengerEXT create =
        (PFN_vkCreateDebugUtilsMessengerEXT)next(*created, "vkCreateDebugUtilsMessengerEXT");
    if (create != NULL) {
        const VkDebugUtilsMessengerCreateInfoEXT messenger = {
            .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT,
            .messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT |
                VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT,
            .messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_DEVICE_ADDRESS_BINDING_BIT_EXT,
            .pfnUserCallback = on_message};
        if (create(*created, &messenger, NULL, &instance->messenger) != VK_SUCCESS) {
            instance->messenger = VK_NULL_HANDLE;
        }
    }
    return VK_SUCCESS;
}

static VKAPI_ATTR void VKAPI_CALL layer_DestroyInstance(VkInstance handle, const VkAllocationCallbacks *allocator) {
    if (handle == VK_NULL_HANDLE) {
        return;
    }
    Instance *instance = instance_of(handle);
    const Instance copy = *instance;
    if (copy.messenger != VK_NULL_HANDLE) {
        ((PFN_vkDestroyDebugUtilsMessengerEXT)copy.next(handle, "vkDestroyDebugUtilsMessengerEXT"))(
            handle, copy.messenger, NULL);
    }
    memset(instance, 0, sizeof(*instance));
    ((PFN_vkDestroyInstance)copy.next(handle, "vkDestroyInstance"))(handle, allocator);
}

static bool has_extension(const VkExtensionProperties *list, uint32_t count, const char *name) {
    for (uint32_t index = 0u; index < count; ++index) {
        if (strcmp(list[index].extensionName, name) == 0) {
            return true;
        }
    }
    return false;
}

static VKAPI_ATTR VkResult VKAPI_CALL layer_CreateDevice(VkPhysicalDevice physical, const VkDeviceCreateInfo *info,
    const VkAllocationCallbacks *allocator, VkDevice *created) {
    VkLayerDeviceCreateInfo *link = (VkLayerDeviceCreateInfo *)info->pNext;
    while (link != NULL && !(link->sType == VK_STRUCTURE_TYPE_LOADER_DEVICE_CREATE_INFO &&
                             link->function == VK_LAYER_LINK_INFO)) {
        link = (VkLayerDeviceCreateInfo *)link->pNext;
    }
    if (link == NULL) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    const Instance *instance = instance_of(physical);
    const PFN_vkGetInstanceProcAddr next_instance = link->u.pLayerInfo->pfnNextGetInstanceProcAddr;
    const PFN_vkGetDeviceProcAddr next = link->u.pLayerInfo->pfnNextGetDeviceProcAddr;
    link->u.pLayerInfo = link->u.pLayerInfo->pNext;

    uint32_t available_count = 0u;
    const PFN_vkEnumerateDeviceExtensionProperties enumerate =
        (PFN_vkEnumerateDeviceExtensionProperties)instance->next(instance->handle,
            "vkEnumerateDeviceExtensionProperties");
    enumerate(physical, NULL, &available_count, NULL);
    VkExtensionProperties *available = calloc(available_count + 1u, sizeof(*available));
    const char **names = calloc(info->enabledExtensionCount + 3u, sizeof(*names));
    if (available == NULL || names == NULL) {
        free(available);
        free((void *)names);
        return VK_ERROR_OUT_OF_HOST_MEMORY;
    }
    enumerate(physical, NULL, &available_count, available);
    VkDeviceCreateInfo changed = *info;
    memcpy((void *)names, info->ppEnabledExtensionNames, info->enabledExtensionCount * sizeof(*names));
    changed.ppEnabledExtensionNames = names;

    VkPhysicalDeviceFaultFeaturesEXT fault = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FAULT_FEATURES_EXT};
    VkPhysicalDeviceAddressBindingReportFeaturesEXT addresses = {
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ADDRESS_BINDING_REPORT_FEATURES_EXT};
    const bool with_fault = has_extension(available, available_count, VK_EXT_DEVICE_FAULT_EXTENSION_NAME);
    const bool with_addresses = instance->messenger != VK_NULL_HANDLE &&
        has_extension(available, available_count, VK_EXT_DEVICE_ADDRESS_BINDING_REPORT_EXTENSION_NAME);
    const bool with_checkpoints = setting("BTBH_GPU_FAULT_CHECKPOINTS", 1u) != 0u &&
        has_extension(available, available_count, VK_NV_DEVICE_DIAGNOSTIC_CHECKPOINTS_EXTENSION_NAME);
    if (with_fault) {
        names[changed.enabledExtensionCount++] = VK_EXT_DEVICE_FAULT_EXTENSION_NAME;
        fault.deviceFault = VK_TRUE;
        fault.deviceFaultVendorBinary = VK_TRUE;
        fault.pNext = (void *)changed.pNext;
        changed.pNext = &fault;
    }
    if (with_addresses) {
        names[changed.enabledExtensionCount++] = VK_EXT_DEVICE_ADDRESS_BINDING_REPORT_EXTENSION_NAME;
        addresses.reportAddressBinding = VK_TRUE;
        addresses.pNext = (void *)changed.pNext;
        changed.pNext = &addresses;
    }
    if (with_checkpoints) {
        names[changed.enabledExtensionCount++] = VK_NV_DEVICE_DIAGNOSTIC_CHECKPOINTS_EXTENSION_NAME;
    }
    /* BTBH_GPU_FAULT_ROBUST=1: reads and writes past a buffer's end are caught by the hardware instead of faulting. */
    VkPhysicalDeviceFeatures features = {0};
    bool robust = setting("BTBH_GPU_FAULT_ROBUST", 0u) != 0u;
    if (robust) {
        VkPhysicalDeviceFeatures2 *features2 = NULL;
        for (VkBaseOutStructure *entry = (VkBaseOutStructure *)changed.pNext; entry != NULL; entry = entry->pNext) {
            if (entry->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2) {
                features2 = (VkPhysicalDeviceFeatures2 *)entry;
            }
        }
        if (features2 != NULL) {
            features2->features.robustBufferAccess = VK_TRUE;
        } else {
            features = info->pEnabledFeatures != NULL ? *info->pEnabledFeatures : features;
            features.robustBufferAccess = VK_TRUE;
            changed.pEnabledFeatures = &features;
        }
    }
    const VkResult result = ((PFN_vkCreateDevice)next_instance(instance->handle, "vkCreateDevice"))(
        physical, &changed, allocator, created);
    free(available);
    free((void *)names);
    if (result != VK_SUCCESS) {
        return result;
    }
    AcquireSRWLockExclusive(&lock);
    Device *device = NULL;
    for (uint32_t index = 0u; index < 16u && device == NULL; ++index) {
        device = devices[index].key == NULL ? &devices[index] : NULL;
    }
    if (device != NULL) {
        *device = (Device){key_of(*created), *created, physical, next, with_fault, with_addresses, with_checkpoints};
#define LOAD(name) device->name = (PFN_vk##name)next(*created, "vk" #name);
        DEVICE_CALLS(LOAD)
#undef LOAD
        device->GetDeviceFaultInfoEXT = (PFN_vkGetDeviceFaultInfoEXT)next(*created, "vkGetDeviceFaultInfoEXT");
        device->CmdSetCheckpointNV = (PFN_vkCmdSetCheckpointNV)next(*created, "vkCmdSetCheckpointNV");
        device->GetQueueCheckpointDataNV =
            (PFN_vkGetQueueCheckpointDataNV)next(*created, "vkGetQueueCheckpointDataNV");
        device->fault = device->fault && device->GetDeviceFaultInfoEXT != NULL;
        device->checkpoints = device->checkpoints && device->CmdSetCheckpointNV != NULL &&
            device->GetQueueCheckpointDataNV != NULL;
    }
    ReleaseSRWLockExclusive(&lock);
    if (device == NULL) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    fprintf(stderr, "%s: watching (fault info %s, address ranges %s, checkpoints %s, robust buffers %s)\n", LAYER_NAME,
        device->fault ? "yes" : "no", device->addresses ? "yes" : "no", device->checkpoints ? "yes" : "no",
        robust ? "yes" : "no");
    return VK_SUCCESS;
}

static VKAPI_ATTR void VKAPI_CALL layer_DestroyDevice(VkDevice handle, const VkAllocationCallbacks *allocator) {
    if (handle == VK_NULL_HANDLE) {
        return;
    }
    Device *device = device_of(handle);
    const PFN_vkDestroyDevice destroy = device->DestroyDevice;
    destroy(handle, allocator);
    AcquireSRWLockExclusive(&lock);
    memset(device, 0, sizeof(*device));
    ReleaseSRWLockExclusive(&lock);
}

typedef struct {
    const char *name;
    PFN_vkVoidFunction function;
} Entry;

#define ENTRY(name) {"vk" #name, (PFN_vkVoidFunction)layer_##name},
static const Entry instance_entries[] = {
    ENTRY(CreateInstance) ENTRY(DestroyInstance) ENTRY(CreateDevice) ENTRY(GetInstanceProcAddr)};
static const Entry device_entries[] = {
    ENTRY(GetDeviceProcAddr) ENTRY(DestroyDevice) ENTRY(GetDeviceQueue) ENTRY(QueueSubmit) ENTRY(QueuePresentKHR)
    ENTRY(DeviceWaitIdle) ENTRY(QueueWaitIdle) ENTRY(GetFenceStatus) ENTRY(WaitForFences) ENTRY(AcquireNextImageKHR)
    ENTRY(CreateBuffer) ENTRY(DestroyBuffer) ENTRY(BindBufferMemory) ENTRY(CreateImage) ENTRY(DestroyImage)
    ENTRY(BindImageMemory) ENTRY(CreateImageView) ENTRY(DestroyImageView) ENTRY(CreateShaderModule)
    ENTRY(DestroyShaderModule) ENTRY(CreateGraphicsPipelines) ENTRY(CreateComputePipelines)
    ENTRY(UpdateDescriptorSets) ENTRY(BeginCommandBuffer) ENTRY(CmdBindPipeline) ENTRY(CmdBindDescriptorSets)
    ENTRY(CmdBindVertexBuffers) ENTRY(CmdBindIndexBuffer) ENTRY(CmdDraw) ENTRY(CmdDrawIndexed) ENTRY(CmdDrawIndirect)
    ENTRY(CmdDrawIndexedIndirect) ENTRY(CmdDispatch) ENTRY(CmdDispatchIndirect)};

static PFN_vkVoidFunction find_entry(const Entry *entries, size_t count, const char *name) {
    for (size_t index = 0u; index < count; ++index) {
        if (strcmp(entries[index].name, name) == 0) {
            return entries[index].function;
        }
    }
    return NULL;
}

static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL layer_GetDeviceProcAddr(VkDevice device, const char *name) {
    const PFN_vkVoidFunction own =
        find_entry(device_entries, sizeof(device_entries) / sizeof(device_entries[0]), name);
    if (device == VK_NULL_HANDLE) {
        return own;
    }
    /* (An extension's call that the device doesn't have stays missing.) */
    const PFN_vkVoidFunction next = device_of(device)->next(device, name);
    return own != NULL && next != NULL ? own : next;
}

static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL layer_GetInstanceProcAddr(VkInstance instance, const char *name) {
    PFN_vkVoidFunction own =
        find_entry(instance_entries, sizeof(instance_entries) / sizeof(instance_entries[0]), name);
    if (own == NULL) {
        own = find_entry(device_entries, sizeof(device_entries) / sizeof(device_entries[0]), name);
    }
    if (own != NULL || instance == VK_NULL_HANDLE) {
        return own;
    }
    return instance_of(instance)->next(instance, name);
}

VKAPI_ATTR VkResult VKAPI_CALL vkNegotiateLoaderLayerInterfaceVersion(VkNegotiateLayerInterface *version) {
    if (version->loaderLayerInterfaceVersion > 2u) {
        version->loaderLayerInterfaceVersion = 2u;
    }
    version->pfnGetInstanceProcAddr = layer_GetInstanceProcAddr;
    version->pfnGetDeviceProcAddr = layer_GetDeviceProcAddr;
    version->pfnGetPhysicalDeviceProcAddr = NULL;
    return VK_SUCCESS;
}
