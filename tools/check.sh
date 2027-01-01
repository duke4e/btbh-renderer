#!/bin/sh
# Local release check for the renderer on macOS (and Linux): builds the C core, every production shader
# (SPIR-V, MSL, and metallib on macOS) and the native tests with the vendored SDL_shadercross, runs the tests
# and compiles the public headers on their own. The build also links the C core without assimp
# (btbh_gpu_no_assimp_link, since 0.33.0; alone: cmake --build <dir> --target btbh_gpu_no_assimp_link).
#
#   tools/check.sh [build-dir]        SKIP_GPU_TESTS=1 skips the device, window, scene-target, scene target view, scene views, model-texture-share, font, SDF terrain, world detail, scene prewarm, scene flags, scene runs, RC tops, height lift, mesh queue, lit particle, lazy creation, HDR, distortion, distortion lift, cover, volumes, volume anchor, volume churn, volume shares, SSR half, depth prepass, shadow PCF, lean, lean look, lean detail bake, surface lost, upload batch, TAAU, decode pool, pipeline cache, soft fade, FX card, glTF winding, height fade, mid tier, model prepare, geometry reuse, water flow and cel look smoke tests (and the *_runs_verify runs of those with same-material runs, and the upload batch smoke's _off run)
#
# Needs CMake and a C/C++ compiler (Xcode's command line tools on macOS); uses Ninja when it is installed. A cold build compiles DXC
# and takes a while; later runs are incremental. Submodules must be initialised
# (git submodule update --init --recursive).
set -eu

root=$(cd "$(dirname "$0")/.." && pwd)
build=${1:-"${TMPDIR:-/tmp}/btbh-renderer-check"}

generator="Unix Makefiles"
if command -v ninja >/dev/null 2>&1; then generator=Ninja; fi
# BTBH_CHECK_JOBS: the build's parallel jobs, for a machine someone else uses too; all cores without it.
jobs=${BTBH_CHECK_JOBS:-$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)}

# macOS only (since 0.21.0): one deployment target for the C, C++ and Objective-C the build compiles and links, 11.0,
# because SDL_shadercross sets 11.0 in its own directory: SDL3-static (the vendored libSDL3.a), assimp, the core and
# the tests took the compiler's default, a newer macOS, and linking the one into the other printed about 200 "built for
# newer macOS version than being linked" notes. SDL's and assimp's CMake (both pulled in with add_subdirectory) take
# CMAKE_OSX_DEPLOYMENT_TARGET as given. 11.0 only quiets the linker; it isn't the runtime floor, which is macOS 12: the
# metallib step (xcrun metal -std=macos-metal2.4, which doesn't read the variable) needs MSL 2.4. Raising this to 12.0
# would bring the mismatch back against SDL_shadercross's hard-coded 11.0. Linux gets no such flag.
deployment=""
if [ "$(uname)" = "Darwin" ]; then deployment="-DCMAKE_OSX_DEPLOYMENT_TARGET=11.0"; fi

echo "== configure and build ($build, $generator)"
# ($deployment unquoted: nothing on Linux, one argument on macOS.)
cmake -S "$root" -B "$build" -G "$generator" -DCMAKE_BUILD_TYPE=Release \
    -DR3D_ASSIMP_VENDORED=ON -DBTBH_BUILD_GPU_SPIKE=ON -DBTBH_BUILD_GPU_NATIVE_TESTS=ON \
    -DBTBH_BUILD_GPU_PACKAGE_RUNTIME=ON $deployment
cmake --build "$build" --parallel "$jobs"

echo "== shader artifacts"
out="$build/generated/btbh_gpu/shaders"
names=$(grep -oE '"production_[a-z0-9_]+\.(vert|frag|comp)\|' "$root/CMakeLists.txt" | tr -d '"|' | sort -u)
missing=0
count=0
for name in $names; do
    count=$((count + 1))
    for extension in spv msl; do
        [ -f "$out/$name.$extension" ] || { echo "missing $name.$extension"; missing=1; }
    done
    if [ "$(uname)" = "Darwin" ]; then
        case "$name" in
            # Not built for Metal yet (CMakeLists.txt); the phone TAAU runs as LINEAR there.
            production_taau_resolve_mask.frag|production_taau_resolve_boxes.frag|production_taau_silhouette.frag) ;;
            # Not built for Metal yet (CMakeLists.txt); FSR 3 falls back to FSR 1 there.
            production_fsr3_accumulate.comp|production_fsr3_luma_instability.comp|production_fsr3_luma_pyramid.comp|            production_fsr3_prepare_inputs.comp|production_fsr3_prepare_reactivity.comp|production_fsr3_shading_change_pyramid.comp) ;;
            *) [ -f "$out/$name.metallib" ] || { echo "missing $name.metallib"; missing=1; } ;;
        esac
    fi
done
[ "$missing" -eq 0 ] || exit 1
echo "$count shaders present"

echo "== native tests"
if [ "${SKIP_GPU_TESTS:-0}" = "1" ]; then
    ctest --test-dir "$build" --output-on-failure -E "btbh_gpu_device_smoke|btbh_gpu_window_smoke|btbh_gpu_scene_target_smoke|btbh_gpu_model_texture_share_smoke|btbh_gpu_texture_mips_smoke|btbh_gpu_scene_target_view_smoke|btbh_gpu_scene_views_smoke|btbh_gpu_font_smoke|btbh_gpu_sdf_terrain_smoke|btbh_gpu_world_detail_smoke|btbh_gpu_scene_prewarm_smoke|btbh_gpu_scene_flags_smoke|btbh_gpu_scene_runs_smoke|btbh_gpu_rc_tops_smoke|btbh_gpu_height_lift_smoke|btbh_gpu_mesh_queue_smoke|btbh_gpu_lit_particle_smoke|btbh_gpu_lazy_creation_smoke|btbh_gpu_hdr_smoke|btbh_gpu_scene_distortion_smoke|btbh_gpu_distortion_lift_smoke|btbh_gpu_scene_cover_smoke|btbh_gpu_volumes_smoke|btbh_gpu_volume_anchor_smoke|btbh_gpu_volume_churn_smoke|btbh_gpu_volume_shares_smoke|btbh_gpu_scene_ssr_half_smoke|btbh_gpu_scene_prepass_smoke|btbh_gpu_scene_shadow_pcf_smoke|btbh_gpu_scene_lean_smoke|btbh_gpu_scene_lean_look_smoke|btbh_gpu_lean_detail_bake_smoke|btbh_gpu_surface_lost_smoke|btbh_gpu_upload_batch_smoke|btbh_gpu_scene_taau_smoke|btbh_gpu_decode_pool_smoke|btbh_gpu_pipeline_cache_smoke|btbh_gpu_scene_soft_fade_smoke|btbh_gpu_scene_fx_card_smoke|btbh_gpu_gltf_winding_smoke|btbh_gpu_height_fade_smoke|btbh_gpu_scene_mid_tier_smoke|btbh_gpu_model_prepare_smoke|btbh_gpu_geometry_reuse_smoke|btbh_gpu_water_flow_smoke|btbh_gpu_scene_cel_look_smoke|btbh_gpu_effect_volume_smoke|btbh_gpu_rc_media_smoke"
else
    ctest --test-dir "$build" --output-on-failure
fi

echo "== public headers on their own (C11, C++17, -Werror)"
check="$build/header-check"
mkdir -p "$check"
printf '#include <btbh_gpu/btbh_gpu.h>\n#include <btbh_gpu/btbh_gpu_resources.h>\n#include <btbh_gpu/btbh_gpu_sdf_terrain.h>\nint main(void){return 0;}\n' > "$check/check.c"
cp "$check/check.c" "$check/check.cpp"
cc -std=c11 -Wall -Wextra -Werror -pedantic -I"$root/include" -c "$check/check.c" -o "$check/check_c.o"
c++ -std=c++17 -Wall -Wextra -Werror -I"$root/include" -c "$check/check.cpp" -o "$check/check_cpp.o"

echo "== all checks passed"
