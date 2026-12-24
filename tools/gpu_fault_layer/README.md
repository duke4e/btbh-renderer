# GPU fault layer

Says what the GPU was doing when a game lost its device (`VK_ERROR_DEVICE_LOST`). It is a Vulkan layer that a process
loads by environment variables: the game needs no rebuild, nothing is installed or registered, and other processes don't
see it. Windows, Vulkan. The report's best parts need an NVIDIA driver.

## Build

    pwsh tools/gpu_fault_layer/build.ps1 -OutDir <folder>

One C file and SDL's copy of Vulkan's headers (the `external/SDL` submodule), Visual C++. The folder gets the DLL and its
manifest; keep them together.

## Run a game under it

PowerShell, in the shell that starts the game only:

    $env:VK_LAYER_PATH = '<folder>'
    $env:VK_INSTANCE_LAYERS = 'VK_LAYER_BTBH_gpu_fault'
    $env:BTBH_GPU_FAULT_DIR = '<where the report goes>'
    $env:BTBH_GPU_FAULT_SHADERS = '<the game''s compiled shader folder, *.spv>'

The start prints `VK_LAYER_BTBH_gpu_fault: watching (fault info yes, address ranges yes, checkpoints yes, ...)` on
stderr. No such line: the layer isn't loaded. A lost device writes `gpu_fault_<pid>.txt` (and `.txt.bin`, the driver's
own data) once, at the first Vulkan call that returns the loss.

| Variable | |
|---|---|
| `BTBH_GPU_FAULT_ROBUST=1` | Turns `robustBufferAccess` on: the hardware catches reads past a buffer's end. A crash that goes away with it points to an index out of range; one that stays, to memory that was freed or never bound. |
| `BTBH_GPU_FAULT_CHECKPOINTS=0` | No mark before each draw. Cheaper; the report then lists the last draws recorded, not the ones in flight. |
| `BTBH_GPU_FAULT_TEST=<n>` | Writes a report after submit n with nothing lost, to check the setup. |

## Read the report

1. **Fault info**: the address, and whether it was a read, a write or an instruction. The driver may give none.
2. **Under each address**: the memory that lay there, the buffer or image it held, and whether that was already
   destroyed (`DESTROYED at submit n`), then the nearest living resources. A few bytes past a buffer's end is an index out
   of range; inside a destroyed one is a lifetime bug.
3. **Checkpoints and draws**: what each stage reached last, then the draws from two before to two after, with their
   shaders, arguments, vertex, index and storage buffers and textures.

Shaders are named by comparing their SPIR-V with the files of `BTBH_GPU_FAULT_SHADERS`; without a match the report prints
a hash.
