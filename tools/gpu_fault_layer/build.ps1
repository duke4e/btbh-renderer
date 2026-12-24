# Builds the layer into <OutDir>: the DLL and its manifest. No CMake: one C file and SDL's copy of Vulkan's headers.
param([Parameter(Mandatory = $true)][string]$OutDir)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'no Visual C++ found' }
$headers = "$root\external\SDL\src\video\khronos"
if (-not (Test-Path "$headers\vulkan\vulkan.h")) { throw "no Vulkan headers in $headers (init the SDL submodule)" }
New-Item -ItemType Directory -Force $OutDir | Out-Null
$out = (Resolve-Path $OutDir).Path
$cl = "cl /nologo /std:c11 /O2 /W4 /WX /LD /I `"$headers`" `"$PSScriptRoot\gpu_fault_layer.c`" /Fo`"$out\gpu_fault_layer.obj`" /Fe`"$out\VkLayer_btbh_gpu_fault.dll`" /link /IMPLIB:`"$out\gpu_fault_layer.lib`""
$cmd = "$out\build.cmd"
"@call `"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul`r`n@$cl" | Set-Content -Encoding ascii $cmd
cmd /c $cmd
if ($LASTEXITCODE -ne 0) { throw 'the layer did not build' }
Remove-Item $cmd, "$out\gpu_fault_layer.obj", "$out\gpu_fault_layer.lib", "$out\gpu_fault_layer.exp" -ErrorAction SilentlyContinue
Copy-Item "$PSScriptRoot\VkLayer_btbh_gpu_fault.json" $out
"built $out\VkLayer_btbh_gpu_fault.dll"
