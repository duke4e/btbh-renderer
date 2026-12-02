"""pipeline_cache_file.py (since 0.27.0): reads and edits the renderer's Vulkan pipeline cache files
(BTBHGPUDeviceOptions.pipeline_cache_path, btbh_gpu.h), for checks on a device (adb pull, edit, adb push).

    python3 tools/pipeline_cache_file.py info <file>
        The header: format, the renderer's version, the driver's data's size and hash (and whether they hold), the
        driver's VkPipelineCacheHeaderVersionOne (size, version, vendorID, deviceID, pipelineCacheUUID).
    python3 tools/pipeline_cache_file.py driver-update <file> <out>
        A copy with one pipelineCacheUUID byte changed and the hash made again: what a driver update looks like to the
        renderer. Its next load says "rejected (another driver's: the pipelineCacheUUID differs (a driver update))".
    python3 tools/pipeline_cache_file.py renderer-version <file> <out> <major.minor.patch>
        A copy that says another renderer version wrote it (outside the hash): "rejected (written by renderer ...)".

The file: "BTBHVKPC", the format's version (2), the header's size (48), the renderer's major, minor and patch, 0, the
driver's data's size (64-bit) and its hash (64-bit), all little-endian; then the driver's data (vkGetPipelineCacheData),
whose first 32 bytes are the driver's own header in the device's byte order (little-endian on every host it runs on).
The hash is btbh_gpu_pipeline_cache_hash (btbh_gpu_pipeline_cache.c): FNV-1a's offset basis xor the size, then each
64-bit little-endian word (and a last partial word, zero-padded, always) xored in, times FNV's 64-bit prime, an
xorshift by 32 after each full word, then splitmix64's finaliser. Standard library only."""
import struct
import sys

HEADER = 48
MASK = (1 << 64) - 1
PRIME = 1099511628211


def file_hash(data: bytes) -> int:
    value = (14695981039346656037 ^ len(data)) & MASK
    whole = len(data) // 8 * 8
    for at in range(0, whole, 8):
        value = ((value ^ int.from_bytes(data[at:at + 8], "little")) * PRIME) & MASK
        value ^= value >> 32
    value = ((value ^ int.from_bytes(data[whole:], "little")) * PRIME) & MASK
    value ^= value >> 30
    value = (value * 0xBF58476D1CE4E5B9) & MASK
    value ^= value >> 27
    value = (value * 0x94D049BB133111EB) & MASK
    value ^= value >> 31
    return value


def read(path: str) -> bytearray:
    with open(path, "rb") as handle:
        data = bytearray(handle.read())
    if len(data) < HEADER or data[:8] != b"BTBHVKPC":
        sys.exit(f"{path}: not a pipeline cache file of the renderer's ({len(data)} bytes)")
    return data


def write(path: str, data: bytearray) -> None:
    with open(path, "wb") as handle:
        handle.write(data)


def rehash(data: bytearray) -> None:
    struct.pack_into("<Q", data, 40, file_hash(bytes(data[HEADER:])))


def info(path: str) -> int:
    data = read(path)
    fmt, header_size, major, minor, patch, reserved, size, stored = struct.unpack_from("<IIIIIIQQ", data, 8)
    payload = bytes(data[HEADER:])
    print(f"{path}: {len(data)} bytes; format {fmt}, header {header_size} bytes, renderer {major}.{minor}.{patch}"
          f"{'' if reserved == 0 else f', reserved {reserved}'}")
    print(f"  the driver's data: {size} bytes (the file has {len(payload)}: "
          f"{'as the header says' if size == len(payload) else 'NOT as the header says'}), hash {stored:016x} "
          f"({'holds' if file_hash(payload) == stored else 'does NOT hold: ' + format(file_hash(payload), '016x')})")
    if len(payload) >= 32:
        vk_size, vk_version, vendor, device = struct.unpack_from("<IIII", payload, 0)
        print(f"  the driver's header: {vk_size} bytes, version {vk_version}, vendorID 0x{vendor:x}, "
              f"deviceID 0x{device:x}, pipelineCacheUUID {payload[16:32].hex()}")
    ok = fmt == 2 and header_size == HEADER and size == len(payload) and file_hash(payload) == stored
    return 0 if ok else 1


def main(argv: list) -> int:
    if len(argv) >= 2 and argv[0] == "info":
        return info(argv[1])
    if len(argv) == 3 and argv[0] == "driver-update":
        data = read(argv[1])
        if len(data) < HEADER + 32:
            sys.exit(f"{argv[1]}: no driver's header to change")
        data[HEADER + 16] ^= 0x01
        rehash(data)
        write(argv[2], data)
        print(f"{argv[2]}: pipelineCacheUUID[0] changed, hash made again")
        return 0
    if len(argv) == 4 and argv[0] == "renderer-version":
        data = read(argv[1])
        major, minor, patch = (int(part) for part in argv[3].split("."))
        struct.pack_into("<III", data, 16, major, minor, patch)
        write(argv[2], data)
        print(f"{argv[2]}: says renderer {major}.{minor}.{patch} wrote it")
        return 0
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
