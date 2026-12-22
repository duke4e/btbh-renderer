# Local release check for the renderer on Windows: builds the C core, every production shader (SPIR-V, MSL)
# and the native tests with the vendored SDL_shadercross, runs the tests (the device, window, scene-target,
# scene target view, scene views, model-texture-share, font, SDF terrain, world detail, scene prewarm, scene flags, scene runs, RC tops, height lift,
# mesh queue, lit particle, lazy creation, HDR, distortion, distortion lift, cover, volumes, volume anchor, volume churn, volume shares, SSR half, depth prepass, shadow PCF, lean, lean look, lean detail bake, surface lost, upload batch, TAAU, soft fade, FX card, glTF winding, height fade, mid tier, model prepare, geometry reuse, load reserves, water flow, cel look and effect volume smoke tests (and the scene prewarm smoke again with BTBH_SMOKE_BENCH=inflight-copies, its _frame_copies test) need a GPU and a display, which this machine has; those whose
# scenes have same-material runs run again with BTBH_GPU_SCENE_RUNS=verify, the *_runs_verify tests, and the upload
# batch smoke again with BTBH_GPU_UPLOAD_BATCH=0, its _off test) and compiles the
# public headers on their own. The build also links the C core without assimp (btbh_gpu_no_assimp_link, since 0.33.0;
# alone: cmake --build <dir> --target btbh_gpu_no_assimp_link).
#
#   powershell -ExecutionPolicy Bypass -File tools/check.ps1 [-BuildDir <dir>] [-SkipGpuTests]
#
# Needs CMake, Ninja and Visual Studio 2022 (C++ workload). A cold build compiles DXC and takes a while;
# later runs are incremental. Submodules must be initialised (git submodule update --init --recursive).

param(
    [string]$BuildDir = (Join-Path $env:LOCALAPPDATA "btbh-renderer-check"),
    [switch]$SkipGpuTests
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw "Visual Studio with the C++ tools not found" }
$vcvars = Join-Path $vs "VC\Auxiliary\Build\vcvars64.bat"

function Invoke-Msvc([string]$command) {
    cmd /c "`"$vcvars`" >nul && $command"
    if ($LASTEXITCODE -ne 0) { throw "failed ($LASTEXITCODE): $command" }
}

Write-Host "== configure and build ($BuildDir)"
Invoke-Msvc ("cmake -S `"$root`" -B `"$BuildDir`" -G Ninja -DCMAKE_BUILD_TYPE=Release " +
    "-DR3D_ASSIMP_VENDORED=ON -DBTBH_BUILD_GPU_SPIKE=ON -DBTBH_BUILD_GPU_NATIVE_TESTS=ON " +
    "-DBTBH_BUILD_GPU_PACKAGE_RUNTIME=ON")
Invoke-Msvc "cmake --build `"$BuildDir`" --parallel"

Write-Host "== shader artifacts"
$out = Join-Path $BuildDir "generated\btbh_gpu\shaders"
$names = Select-String -Path (Join-Path $root "CMakeLists.txt") -Pattern '"(production_[a-z0-9_]+\.(vert|frag|comp))\|' -AllMatches |
    ForEach-Object { $_.Matches } | ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique
$missing = @()
foreach ($name in $names) {
    foreach ($extension in "spv", "msl") {
        if (-not (Test-Path (Join-Path $out "$name.$extension"))) { $missing += "$name.$extension" }
    }
}
if ($missing) { throw "missing shader artifacts: $($missing -join ', ')" }
Write-Host "$($names.Count) shaders: SPIR-V and MSL present"

Write-Host "== native tests"
$exclude = if ($SkipGpuTests) { "-E `"btbh_gpu_device_smoke|btbh_gpu_window_smoke|btbh_gpu_scene_target_smoke|btbh_gpu_model_texture_share_smoke|btbh_gpu_texture_mips_smoke|btbh_gpu_scene_target_view_smoke|btbh_gpu_scene_views_smoke|btbh_gpu_font_smoke|btbh_gpu_sdf_terrain_smoke|btbh_gpu_world_detail_smoke|btbh_gpu_scene_prewarm_smoke|btbh_gpu_scene_flags_smoke|btbh_gpu_scene_runs_smoke|btbh_gpu_rc_tops_smoke|btbh_gpu_height_lift_smoke|btbh_gpu_mesh_queue_smoke|btbh_gpu_lit_particle_smoke|btbh_gpu_lazy_creation_smoke|btbh_gpu_hdr_smoke|btbh_gpu_scene_distortion_smoke|btbh_gpu_distortion_lift_smoke|btbh_gpu_scene_cover_smoke|btbh_gpu_volumes_smoke|btbh_gpu_volume_anchor_smoke|btbh_gpu_volume_churn_smoke|btbh_gpu_volume_shares_smoke|btbh_gpu_scene_ssr_half_smoke|btbh_gpu_scene_prepass_smoke|btbh_gpu_scene_shadow_pcf_smoke|btbh_gpu_scene_lean_smoke|btbh_gpu_scene_lean_look_smoke|btbh_gpu_lean_detail_bake_smoke|btbh_gpu_surface_lost_smoke|btbh_gpu_upload_batch_smoke|btbh_gpu_scene_taau_smoke|btbh_gpu_decode_pool_smoke|btbh_gpu_pipeline_cache_smoke|btbh_gpu_scene_soft_fade_smoke|btbh_gpu_scene_fx_card_smoke|btbh_gpu_gltf_winding_smoke|btbh_gpu_height_fade_smoke|btbh_gpu_scene_mid_tier_smoke|btbh_gpu_model_prepare_smoke|btbh_gpu_geometry_reuse_smoke|btbh_gpu_load_reserves_smoke|btbh_gpu_scene_frame_copies_smoke|btbh_gpu_water_flow_smoke|btbh_gpu_scene_cel_look_smoke|btbh_gpu_effect_volume_smoke|btbh_gpu_fsr3_motion_smoke`"" } else { "" }
Invoke-Msvc "ctest --test-dir `"$BuildDir`" --output-on-failure $exclude"

Write-Host "== public headers on their own (C11, C++17, /W4 /WX)"
$headerDir = Join-Path $BuildDir "header-check"
New-Item -ItemType Directory -Force $headerDir | Out-Null
$source = "#include <btbh_gpu/btbh_gpu.h>`n#include <btbh_gpu/btbh_gpu_resources.h>`n#include <btbh_gpu/btbh_gpu_sdf_terrain.h>`nint main(void){return 0;}`n"
Set-Content -Path (Join-Path $headerDir "check.c") -Value $source -NoNewline
Set-Content -Path (Join-Path $headerDir "check.cpp") -Value $source -NoNewline
$include = Join-Path $root "include"
Invoke-Msvc "cd /d `"$headerDir`" && cl /nologo /W4 /WX /std:c11 /I`"$include`" /c check.c && cl /nologo /W4 /WX /std:c++17 /EHsc /I`"$include`" /c check.cpp"

Write-Host "== all checks passed"
