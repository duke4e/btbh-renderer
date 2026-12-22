cmake_minimum_required(VERSION 3.8)
project(btbh_renderer LANGUAGES C CXX)

if(APPLE)
    enable_language(OBJC)
endif()

# ========================================
# Standards and Policies
# ========================================

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(POLICY CMP0141)
    cmake_policy(SET CMP0141 NEW)
    # This section configures MSVC (Visual Studio) to enable "Edit and Continue" debugging
    set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<IF:$<AND:$<C_COMPILER_ID:MSVC>,$<CXX_COMPILER_ID:MSVC>>,$<$<CONFIG:Debug,RelWithDebInfo>:EditAndContinue>,$<$<CONFIG:Debug,RelWithDebInfo>:ProgramDatabase>>")
endif()

# ========================================
# Project Configuration
# ========================================

set(BTBH_RENDERER_ROOT ${CMAKE_CURRENT_SOURCE_DIR})

# The option names predate the SDL_GPU renderer; the game build scripts pass
# them, so they keep their names.
option(R3D_ASSIMP_VENDORED "Use vendored assimp from submodule" OFF)
option(
    BTBH_BUILD_GPU_SPIKE
    "Build the SDL_GPU production shaders, native library and native tests"
    OFF
)
option(
    BTBH_BUILD_GPU_NATIVE_TESTS
    "Build the SDL_GPU native test executables (with BTBH_BUILD_GPU_SPIKE)"
    OFF
)
option(
    BTBH_BUILD_GPU_PACKAGE_RUNTIME
    "Build native dependencies for the production Swift GPU package"
    OFF
)
# Since 0.16.0: SDL's objects carry their debug info inside them (/Z7 on MSVC, -g elsewhere) in every configuration,
# so that a sampling profiler names SDL's functions from SDL3-static.lib alone. The code is the same either way.
option(
    BTBH_SDL_DEBUG_INFO
    "Compile SDL with debug info embedded in its objects (/Z7 on MSVC, -g elsewhere), in every configuration"
    OFF
)

if(APPLE AND BTBH_BUILD_GPU_PACKAGE_RUNTIME)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
endif()

# ========================================
# Output Directories
# ========================================

set(BTBH_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(BTBH_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
set(BTBH_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${BTBH_RUNTIME_OUTPUT_DIRECTORY})
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${BTBH_LIBRARY_OUTPUT_DIRECTORY})
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${BTBH_ARCHIVE_OUTPUT_DIRECTORY})

# ========================================
# Dependencies: Assimp
# ========================================

if(R3D_ASSIMP_VENDORED)
    set(BTBH_ASSIMP_SUBMODULE_PATH "${BTBH_RENDERER_ROOT}/external/assimp")
    set(BTBH_ASSIMP_CMAKELISTS "${BTBH_ASSIMP_SUBMODULE_PATH}/CMakeLists.txt")

    if(NOT EXISTS "${BTBH_ASSIMP_CMAKELISTS}")
        message(FATAL_ERROR
            "Vendored assimp not found!\n"
            "Missing: ${BTBH_ASSIMP_CMAKELISTS}\n"
            "Please initialize the submodule with:\n"
            "    git submodule update --init --recursive")
    endif()

    message(STATUS "Using vendored assimp from: ${BTBH_ASSIMP_SUBMODULE_PATH}")

    # Common settings
    set(ASSIMP_INJECT_DEBUG_POSTFIX     OFF CACHE BOOL "")
    set(ASSIMP_WARNINGS_AS_ERRORS       OFF CACHE BOOL "")
    set(ASSIMP_IGNORE_GIT_HASH          ON CACHE BOOL "")
    set(ASSIMP_BUILD_TESTS              OFF CACHE BOOL "")
    set(ASSIMP_NO_EXPORT                ON CACHE BOOL "")
    set(ASSIMP_INSTALL                  OFF CACHE BOOL "")

    # Enabled importers
    set(_ASSIMP_ENABLED_IMPORTERS
        COLLADA GLTF OBJ FBX IQM
    )

    # Disabled importers
    set(_ASSIMP_DISABLED_IMPORTERS
        AMF BVH OFF COB STL 3DS AC ASE ASSBIN B3D DXF CSM HMP
        IRRMESH IRR LWO LWS M3D MD2 MD3 MD5 MDC MDL NFF NDO OGRE
        OPENGEX PLY MS3D BLEND IFC XGL Q3D Q3BSP RAW SIB SMD
        TERRAGEN 3D X X3D 3MF MMD
    )

    foreach(importer ${_ASSIMP_ENABLED_IMPORTERS})
        set(ASSIMP_BUILD_${importer}_IMPORTER ON CACHE BOOL "")
    endforeach()

    foreach(importer ${_ASSIMP_DISABLED_IMPORTERS})
        set(ASSIMP_BUILD_${importer}_IMPORTER OFF CACHE BOOL "")
    endforeach()

    add_subdirectory("${BTBH_ASSIMP_SUBMODULE_PATH}")

    set(BTBH_ASSIMP_INC "${BTBH_ASSIMP_SUBMODULE_PATH}/include")
    set(BTBH_ASSIMP_LIB "assimp")

    set_target_properties(assimp PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY ${BTBH_RUNTIME_OUTPUT_DIRECTORY}
        LIBRARY_OUTPUT_DIRECTORY ${BTBH_LIBRARY_OUTPUT_DIRECTORY}
        ARCHIVE_OUTPUT_DIRECTORY ${BTBH_ARCHIVE_OUTPUT_DIRECTORY}
    )
else()
    find_package(assimp QUIET)
    if(assimp_FOUND)
        message(STATUS "Using system-installed Assimp")
        set(BTBH_ASSIMP_INC "${ASSIMP_INCLUDE_DIRS}")
        set(BTBH_ASSIMP_LIB "${ASSIMP_LIBRARIES}")
    else()
        message(FATAL_ERROR
            "System Assimp not found.\n"
            "Please install Assimp development files for your platform, "
            "or use the vendored version included with this project.")
    endif()
endif()

# ========================================
# Dependencies: SDL3
# ========================================

if(BTBH_BUILD_GPU_SPIKE OR BTBH_BUILD_GPU_PACKAGE_RUNTIME)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)
    set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
    set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
    if(BTBH_SDL_DEBUG_INFO AND MSVC)
        # SDL's directory takes its flags from here: without the configurations' own debug info flags (/Zi in Debug
        # and RelWithDebInfo, which writes a separate PDB), restored below for everything else.
        set(_btbh_sdl_flag_variables)
        foreach(_btbh_language C CXX)
            foreach(_btbh_config DEBUG RELEASE MINSIZEREL RELWITHDEBINFO)
                list(APPEND _btbh_sdl_flag_variables CMAKE_${_btbh_language}_FLAGS_${_btbh_config})
            endforeach()
        endforeach()
        foreach(_btbh_variable IN LISTS _btbh_sdl_flag_variables)
            set(_btbh_saved_${_btbh_variable} "${${_btbh_variable}}")
            string(REGEX REPLACE "(^| )[/-]Z[7iI]( |$)" " " ${_btbh_variable} "${${_btbh_variable}}")
        endforeach()
    endif()
    # SDL's source tree (since 0.27.0): the external/SDL submodule of this checkout, unpatched, unless
    # BTBH_SDL_SOURCE_DIR names another tree or BTBH_SDL_PATCH_PIPELINE_CACHE asks for a patched copy (the Vulkan
    # pipeline cache, btbh_gpu.h's BTBHGPUDeviceOptions). The submodule itself is never patched. (Empty by default, so a
    # build folder configured from another checkout still takes this checkout's submodule.)
    set(BTBH_SDL_SOURCE_DIR "" CACHE PATH
        "SDL3's source tree (empty: this checkout's external/SDL submodule, unpatched)")
    option(
        BTBH_SDL_PATCH_PIPELINE_CACHE
        "Build SDL3 from a copy of SDL's tree (a git work tree) in the build folder with patches/sdl-vk-pipeline-cache.patch applied"
        OFF
    )
    if(BTBH_SDL_SOURCE_DIR STREQUAL "")
        set(_btbh_sdl_source "${BTBH_RENDERER_ROOT}/external/SDL")
    else()
        set(_btbh_sdl_source "${BTBH_SDL_SOURCE_DIR}")
    endif()
    set(_btbh_sdl_tree "${_btbh_sdl_source}")
    if(BTBH_SDL_PATCH_PIPELINE_CACHE)
        include("${BTBH_RENDERER_ROOT}/cmake/BTBHPatchedSDL.cmake")
        btbh_patched_sdl_copy(
            "${_btbh_sdl_source}"
            "${BTBH_RENDERER_ROOT}/patches/sdl-vk-pipeline-cache.patch"
            "${CMAKE_CURRENT_BINARY_DIR}/sdl-patched-src"
            "${CMAKE_CURRENT_BINARY_DIR}/external/SDL"
            _btbh_sdl_tree
        )
        message(STATUS "BTBH_SDL_PATCH_PIPELINE_CACHE: SDL3 from ${_btbh_sdl_tree} (patches/sdl-vk-pipeline-cache.patch)")
    elseif(NOT _btbh_sdl_source STREQUAL "${BTBH_RENDERER_ROOT}/external/SDL")
        message(STATUS "BTBH_SDL_SOURCE_DIR: SDL3 from ${_btbh_sdl_source}")
    endif()
    add_subdirectory(
        "${_btbh_sdl_tree}"
        "${CMAKE_CURRENT_BINARY_DIR}/external/SDL"
        EXCLUDE_FROM_ALL
    )
    if(BTBH_SDL_DEBUG_INFO)
        if(MSVC)
            foreach(_btbh_variable IN LISTS _btbh_sdl_flag_variables)
                set(${_btbh_variable} "${_btbh_saved_${_btbh_variable}}")
            endforeach()
            target_compile_options(SDL3-static PRIVATE "$<$<COMPILE_LANGUAGE:C,CXX>:/Z7>")
            # CMP0141 is set after project() above, so today the format comes from the flags (stripped above) and the
            # target property is ignored. Should it ever take effect, the property makes CMake's own flag /Z7 too
            # (instead of the /ZI or /Zi of CMAKE_MSVC_DEBUG_INFORMATION_FORMAT), never two formats at once.
            set_property(TARGET SDL3-static PROPERTY MSVC_DEBUG_INFORMATION_FORMAT Embedded)
        else()
            target_compile_options(SDL3-static PRIVATE "$<$<COMPILE_LANGUAGE:C,CXX,OBJC>:-g>")
        endif()
        message(STATUS "BTBH_SDL_DEBUG_INFO: SDL3-static's objects carry their debug info")
    endif()
endif()

# ========================================
# SDL_GPU shaders, native library and tests
# ========================================

if(BTBH_BUILD_GPU_SPIKE)
    enable_testing()

    set(SDLSHADERCROSS_DXC ON CACHE BOOL "" FORCE)
    set(SDLSHADERCROSS_SHARED OFF CACHE BOOL "" FORCE)
    set(SDLSHADERCROSS_STATIC ON CACHE BOOL "" FORCE)
    set(SDLSHADERCROSS_SPIRVCROSS_SHARED OFF CACHE BOOL "" FORCE)
    set(SDLSHADERCROSS_VENDORED ON CACHE BOOL "" FORCE)
    set(SDLSHADERCROSS_CLI ON CACHE BOOL "" FORCE)
    set(SDLSHADERCROSS_CLI_STATIC ON CACHE BOOL "" FORCE)
    set(SDLSHADERCROSS_INSTALL OFF CACHE BOOL "" FORCE)
    set(SDLSHADERCROSS_TESTS OFF CACHE BOOL "" FORCE)
    set(SPIRV_SKIP_TESTS ON CACHE BOOL "" FORCE)
    add_subdirectory(
        "${BTBH_RENDERER_ROOT}/external/SDL_shadercross"
        "${CMAKE_CURRENT_BINARY_DIR}/external/SDL_shadercross"
        EXCLUDE_FROM_ALL
    )
    # SDL_shadercross sets its own deployment target; pass the parent's only when one is set.
    if(APPLE AND CMAKE_OSX_DEPLOYMENT_TARGET)
        target_link_options(
            shadercross
            PRIVATE
                "-mmacosx-version-min=${CMAKE_OSX_DEPLOYMENT_TARGET}"
        )
    endif()
    set(
        BTBH_GPU_SHADER_OUTPUT_DIR
        "${CMAKE_CURRENT_BINARY_DIR}/generated/btbh_gpu/shaders"
    )
    if(WIN32 AND TARGET dxcompiler AND TARGET dxildll)
        set_target_properties(
            dxcompiler
            dxildll
            PROPERTIES
                RUNTIME_OUTPUT_DIRECTORY "${BTBH_RUNTIME_OUTPUT_DIRECTORY}"
        )
    endif()

    set(BTBH_GPU_SHADER_ARTIFACTS)
    set(BTBH_GPU_SHADER_SPECS
        "production_model.vert|vertex"
        "production_model_detail_table.vert|vertex"
        "production_model_lift.vert|vertex"
        "production_model_detail_table_lift.vert|vertex"
        "production_animated_model.vert|vertex"
        "production_shadow_fast.vert|vertex"
        "production_shadow_fast.frag|fragment"
        "production_shadow.vert|vertex"
        "production_animated_shadow.vert|vertex"
        "production_shadow.frag|fragment"
        "production_model.frag|fragment"
        "production_model_2d_shadows.frag|fragment"
        "production_model_unshadowed.frag|fragment"
        "production_model_unlit.frag|fragment"
        "production_model_rc.frag|fragment"
        "production_model_rc_2d_shadows.frag|fragment"
        "production_model_rc_unshadowed.frag|fragment"
        "production_particle_lit.frag|fragment"
        "production_particle_lit_2d_shadows.frag|fragment"
        "production_particle_lit_unshadowed.frag|fragment"
        "production_particle_transmittance.vert|vertex"
        "production_particle_transmittance.frag|fragment"
        "production_post.vert|vertex"
        "production_post_view.vert|vertex"
        "production_ssao.frag|fragment"
        "production_ssao_denoise.frag|fragment"
        "production_ssao_resolve.frag|fragment"
        "production_hbao.frag|fragment"
        "production_hbao_denoise.frag|fragment"
        "production_hbao_resolve.frag|fragment"
        "production_scene_distance.frag|fragment"
        "production_rc_source.vert|vertex"
        "production_rc_source.frag|fragment"
        "production_rc_directional_source.vert|vertex"
        "production_rc_directional_source.frag|fragment"
        "production_rc_direct_light.vert|vertex"
        "production_rc_direct_light.frag|fragment"
        "production_rc_material_source.vert|vertex"
        "production_rc_animated_material_source.vert|vertex"
        "production_rc_material_source.frag|fragment"
        "production_hrc_trace.comp|compute"
        "production_hrc_merge_up.comp|compute"
        "production_hrc_merge_down.comp|compute"
        "production_hrc_reproject.comp|compute"
        "production_hrc_finish.comp|compute"
        "production_hrc_blur.comp|compute"
        "production_hrc_resolve.comp|compute"
        "production_hrc_reconstruct.comp|compute"
        "production_fsr3_prepare_inputs.comp|compute"
        "production_fsr3_luma_pyramid.comp|compute"
        "production_fsr3_shading_change_pyramid.comp|compute"
        "production_fsr3_shading_change.comp|compute"
        "production_fsr3_prepare_reactivity.comp|compute"
        "production_fsr3_luma_instability.comp|compute"
        "production_fsr3_accumulate.comp|compute"
        "production_fsr3_debug_view.comp|compute"
        "production_fsr3_clear.comp|compute"
        "production_fsr3_motion_view.comp|compute"
        "production_rc_compose.frag|fragment"
        "production_bloom_downsample.frag|fragment"
        "production_bloom_upsample.frag|fragment"
        "production_hdr_composite.frag|fragment"
        "production_lut.frag|fragment"
        "production_cas.frag|fragment"
        "production_tilt_shift.frag|fragment"
        "production_upscale_lanczos.frag|fragment"
        "production_upscale_fsr_easu.frag|fragment"
        "production_upscale_fsr_rcas.frag|fragment"
        "production_post.frag|fragment"
        "production_fxaa.frag|fragment"
        "production_smaa_edge_medium.frag|fragment"
        "production_smaa_edge_high.frag|fragment"
        "production_smaa_weights_medium.frag|fragment"
        "production_smaa_weights_high.frag|fragment"
        "production_smaa_blend.frag|fragment"
        "production_canvas.vert|vertex"
        "production_canvas.frag|fragment"
        "production_canvas_textured.frag|fragment"
        "production_canvas_coverage.frag|fragment"
        # HDR output (RFC 0017, since 0.17.0): the HDR variants of the post tail (each its SDR source with
        # BTBH_HDR_OUTPUT), the encode into the swapchain and the fold of an HDR capture into SDR.
        "production_post_hdr.frag|fragment"
        "production_tilt_shift_hdr.frag|fragment"
        "production_lut_hdr.frag|fragment"
        "production_cas_hdr.frag|fragment"
        "production_upscale_fsr_rcas_hdr.frag|fragment"
        "production_hdr_encode.frag|fragment"
        "production_hdr_fold.frag|fragment"
        # Screen-space distortion (RFC 0018, since 0.18.0): the source pass into the offset field, and the HDR composite
        # displaced by it (its source with BTBH_DISTORTION 1, and 2 also writing FSR 3's reactive mask).
        "production_distortion.vert|vertex"
        "production_distortion.frag|fragment"
        "production_hdr_composite_distort.frag|fragment"
        "production_hdr_composite_distort_reactive.frag|fragment"
        # Distortion sources on the height lift (RFC 0018 phase 2, since 0.32.0): the source pass's grid for the lifted
        # sources on uneven ground (with production_distortion.frag).
        "production_distortion_lift.vert|vertex"
        # The cover laid by facing and still ice (RFC 0020, since 0.18.0): production_model.frag and its five siblings
        # with BTBH_COVER, which a batch whose cover layer is on and a still-ice batch draw with.
        "production_model_cover.frag|fragment"
        "production_model_cover_2d_shadows.frag|fragment"
        "production_model_cover_unshadowed.frag|fragment"
        "production_model_cover_rc.frag|fragment"
        "production_model_cover_rc_2d_shadows.frag|fragment"
        "production_model_cover_rc_unshadowed.frag|fragment"
        # Lit volumes (RFC 0019 phase 1): the froxel and integrate passes of a view's grid, the grid laid over the opaque
        # picture (and with FSR 3's reactive mask: the same source with BTBH_VOLUME_REACTIVE), and the analytic tier.
        "production_volume_froxel.comp|compute"
        "production_volume_integrate.comp|compute"
        "production_volume_apply.frag|fragment"
        "production_volume_apply_reactive.frag|fragment"
        "production_volume_analytic.frag|fragment"
        "production_particle_lit_volumes.frag|fragment"
        "production_particle_lit_2d_shadows_volumes.frag|fragment"
        "production_particle_lit_unshadowed_volumes.frag|fragment"
        "production_model_unlit_volumes.frag|fragment"
        # Half-resolution reflections (RFC 0021, since 0.20.0): the trace, its temporal filter (since 0.22.0, RFC 0021
        # phase 2, in place of 0.20.0's production_ssr_denoise.frag) and the upsample over the scene, each
        # production_ssao_resolve.frag.hlsl with BTBH_SSR_PASS 1, 2 or 3.
        "production_ssr_trace.frag|fragment"
        "production_ssr_temporal.frag|fragment"
        "production_ssr_upsample.frag|fragment"
        # The global medium's own cap (since 0.20.0, BTBH_GPU_SCENE_VOLUMES_MAXIMUM_OPACITY_GLOBAL): the froxel and
        # integrate passes' sources with BTBH_VOLUME_GLOBAL_CAP.
        "production_volume_froxel_global_cap.comp|compute"
        "production_volume_integrate_global_cap.comp|compute"
        # The lean scene shader tier (RFC 0022, since 0.24.0, BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS):
        # production_model.frag with BTBH_LEAN, which a lean frame's lit batches draw with: the sun's shadow through the
        # comparison taps, no shadow, or the spot's own map alone into one colour target.
        "production_model_lean.frag|fragment"
        "production_model_lean_unshadowed.frag|fragment"
        "production_model_lean_spot.frag|fragment"
        # The phone mid tier (RFC 0032, since 0.36.0): _lean_spot's cut into every colour target
        # (BTBH_LEAN_COLOR_ONLY 0), which a lean frame with the sun's shadow off and the spot's share on draws into more
        # than one, and the four lean files' lamp twins (BTBH_LEAN_LAMPS, BTBH_GPU_SCENE_POST_LEAN_LAMPS). All five make
        # metallibs.
        "production_model_lean_spot_targets.frag|fragment"
        "production_model_lean_lamps.frag|fragment"
        "production_model_lean_spot_lamps.frag|fragment"
        "production_model_lean_unshadowed_lamps.frag|fragment"
        "production_model_lean_spot_targets_lamps.frag|fragment"
        # The lean look (RFC 0022 phase 2, since 0.25.0): the procedural surface detail's bake into the lean files'
        # array, drawn with production_post.vert into each layer and level the first time a lean frame or prewarm
        # makes a lean pipeline.
        "production_detail_bake.frag|fragment"
        # The phone TAAU (since 0.27.0, BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE): its resolve, production_taau.hlsli with the
        # silhouette pass's mask or with the moving draws' screen boxes (BTBH_GPU_SCENE_TAAU_MOVING_BOXES), and the
        # silhouette pass's fragment shader, drawn with the opaque pass's own vertex shaders.
        "production_taau_resolve_mask.frag|fragment"
        "production_taau_resolve_boxes.frag|fragment"
        "production_taau_silhouette.frag|fragment"
        # The soft fade on the fast unlit shader (since 0.27.1, BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE):
        # production_model_unlit.frag with BTBH_SOFT_FADE, and with the IN_VOLUMES variant's define too.
        "production_model_unlit_soft.frag|fragment"
        "production_model_unlit_soft_volumes.frag|fragment"
        # The FX card (RFC 0026, since 0.28.0, BTBH_GPU_SCENE_SURFACE_FX_CARD): production_model_unlit.frag with BTBH_FX
        # (production_fx_card.hlsli), with the soft fade's and the IN_VOLUMES variant's defines as the fast unlit
        # shader's siblings have them, and the same four with BTBH_FX_LEAN, the lean cut
        # (BTBH_GPU_SCENE_POST_LEAN_FX_CARDS). All eight make metallibs.
        "production_model_unlit_fx.frag|fragment"
        "production_model_unlit_fx_soft.frag|fragment"
        "production_model_unlit_fx_volumes.frag|fragment"
        "production_model_unlit_fx_soft_volumes.frag|fragment"
        "production_model_unlit_fx_lean.frag|fragment"
        "production_model_unlit_fx_lean_soft.frag|fragment"
        "production_model_unlit_fx_lean_volumes.frag|fragment"
        "production_model_unlit_fx_lean_soft_volumes.frag|fragment"
        # Effect volumes (RFC 0038, since 0.47.0, BTBH_GPU_SCENE_SURFACE_EFFECT_VOLUME): the proxy box's vertex shader,
        # one fragment file per effect (ported from rustlab's SFX Lab, MIT: THIRD_PARTY_NOTICES.md) and the half
        # resolution's composite.
        "production_effect_volume.vert|vertex"
        "production_effect_volume_inferno.frag|fragment"
        "production_effect_volume_stone_eruption.frag|fragment"
        "production_effect_volume_waterspout.frag|fragment"
        "production_effect_volume_slime_splash.frag|fragment"
        "production_effect_volume_composite.frag|fragment"
        # The volumes' heightfield anchor (RFC 0019 phase 2, since 0.29.0, BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_LIFT): the
        # froxel pass (and its global-cap variant) and the analytic pass with BTBH_VOLUME_ANCHOR
        # (production_volume_anchor.hlsli), which a frame with an anchored field runs. All three make metallibs.
        "production_volume_froxel_anchor.comp|compute"
        "production_volume_froxel_global_cap_anchor.comp|compute"
        "production_volume_analytic_anchor.frag|fragment"
        # The dithered height fade (RFC 0028, since 0.31.0, BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE): the depth prepass's
        # fragment shader for a faded batch (production_height_fade.hlsli's cut, in place of production_shadow_fast.frag),
        # and the fifteen scene fragment shaders a faded batch the prepass doesn't draw can take, each its sibling with
        # BTBH_HEIGHT_FADE (production_model.frag.hlsl's one discard gains the cut). All sixteen make metallibs.
        "production_prepass_fade.frag|fragment"
        "production_model_fade.frag|fragment"
        "production_model_2d_shadows_fade.frag|fragment"
        "production_model_unshadowed_fade.frag|fragment"
        "production_model_rc_fade.frag|fragment"
        "production_model_rc_2d_shadows_fade.frag|fragment"
        "production_model_rc_unshadowed_fade.frag|fragment"
        "production_model_cover_fade.frag|fragment"
        "production_model_cover_2d_shadows_fade.frag|fragment"
        "production_model_cover_unshadowed_fade.frag|fragment"
        "production_model_cover_rc_fade.frag|fragment"
        "production_model_cover_rc_2d_shadows_fade.frag|fragment"
        "production_model_cover_rc_unshadowed_fade.frag|fragment"
        "production_model_lean_fade.frag|fragment"
        "production_model_lean_spot_fade.frag|fragment"
        "production_model_lean_unshadowed_fade.frag|fragment"
        # (RFC 0032, since 0.36.0: the five new lean files' _fade siblings.)
        "production_model_lean_spot_targets_fade.frag|fragment"
        "production_model_lean_lamps_fade.frag|fragment"
        "production_model_lean_spot_lamps_fade.frag|fragment"
        "production_model_lean_unshadowed_lamps_fade.frag|fragment"
        "production_model_lean_spot_targets_lamps_fade.frag|fragment"
        # The volumes' churn and anchored slab (RFC 0029, since 0.32.0, btbh_gpu_window_scene_set_volume_churn,
        # BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB): the anchor variants with BTBH_VOLUME_CHURN, which a frame with a
        # churning field or volume, or an anchored slab, runs. All three make metallibs.
        "production_volume_froxel_anchor_churn.comp|compute"
        "production_volume_froxel_global_cap_anchor_churn.comp|compute"
        "production_volume_analytic_anchor_churn.frag|fragment"
        # The fog's asks (RFC 0030, since 0.33.0, btbh_gpu_window_scene_set_volume_lights,
        # BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE): the froxel pass with BTBH_VOLUME_SHARES, alone (a frame without a churn
        # or an anchor) and on the churn variants (a frame with one), which a frame with a field's share of the lamps
        # or a clearing's share runs. All four make metallibs.
        "production_volume_froxel_shares.comp|compute"
        "production_volume_froxel_global_cap_shares.comp|compute"
        "production_volume_froxel_anchor_churn_shares.comp|compute"
        "production_volume_froxel_global_cap_anchor_churn_shares.comp|compute"
        # The water flow (RFC 0035, since 0.43.0, BTBHGPUSceneGeometryBatch.water_flow): the six plain lit scene
        # fragment shaders with BTBH_WATER_FLOW, which a batch with a flow draws with outside a lean frame (no cover,
        # fade or lean twin). Every other file keeps its bytes. All six make metallibs.
        "production_model_flow.frag|fragment"
        "production_model_2d_shadows_flow.frag|fragment"
        "production_model_unshadowed_flow.frag|fragment"
        "production_model_rc_flow.frag|fragment"
        "production_model_rc_2d_shadows_flow.frag|fragment"
        "production_model_rc_unshadowed_flow.frag|fragment"
        # The cel look (RFC 0036 phase 1, since 0.44.0, btbh_gpu_window_scene_set_cel_look; decision 19): the 24 full
        # scene fragment shaders (the plain, cascades and cover files and their _fade siblings) with BTBH_CEL, which a
        # frame whose look has a shading bit draws with in their place. Every other file keeps its bytes. All 24 make
        # metallibs.
        "production_model_cel.frag|fragment"
        "production_model_cel_fade.frag|fragment"
        "production_model_2d_shadows_cel.frag|fragment"
        "production_model_2d_shadows_cel_fade.frag|fragment"
        "production_model_unshadowed_cel.frag|fragment"
        "production_model_unshadowed_cel_fade.frag|fragment"
        "production_model_rc_cel.frag|fragment"
        "production_model_rc_cel_fade.frag|fragment"
        "production_model_rc_2d_shadows_cel.frag|fragment"
        "production_model_rc_2d_shadows_cel_fade.frag|fragment"
        "production_model_rc_unshadowed_cel.frag|fragment"
        "production_model_rc_unshadowed_cel_fade.frag|fragment"
        "production_model_cover_cel.frag|fragment"
        "production_model_cover_cel_fade.frag|fragment"
        "production_model_cover_2d_shadows_cel.frag|fragment"
        "production_model_cover_2d_shadows_cel_fade.frag|fragment"
        "production_model_cover_unshadowed_cel.frag|fragment"
        "production_model_cover_unshadowed_cel_fade.frag|fragment"
        "production_model_cover_rc_cel.frag|fragment"
        "production_model_cover_rc_cel_fade.frag|fragment"
        "production_model_cover_rc_2d_shadows_cel.frag|fragment"
        "production_model_cover_rc_2d_shadows_cel_fade.frag|fragment"
        "production_model_cover_rc_unshadowed_cel.frag|fragment"
        "production_model_cover_rc_unshadowed_cel_fade.frag|fragment"
        # The cel look's grading and AO steps (decision 19): the post tail's three files and their HDR forms, and the
        # two occlusion resolves, with BTBH_CEL, which a frame whose look grades (GRADE, a word not 0) or has AO_STEPS
        # draws with in their place. All eight make metallibs.
        "production_post_cel.frag|fragment"
        "production_post_hdr_cel.frag|fragment"
        "production_lut_cel.frag|fragment"
        "production_lut_hdr_cel.frag|fragment"
        "production_tilt_shift_cel.frag|fragment"
        "production_tilt_shift_hdr_cel.frag|fragment"
        "production_hbao_resolve_cel.frag|fragment"
        "production_ssao_resolve_cel.frag|fragment"
        # The soft fade beyond the fast unlit shader (RFC 0037, since 0.45.0, BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE):
        # the six plain and cascades scene fragment shaders with BTBH_SOFT_FADE, which a REFRACT batch with the bit
        # draws with, and a batch of the fast unlit kind with it that the cascades' scene shader draws. Every other file
        # keeps its bytes. All six make metallibs.
        "production_model_soft.frag|fragment"
        "production_model_2d_shadows_soft.frag|fragment"
        "production_model_unshadowed_soft.frag|fragment"
        "production_model_rc_soft.frag|fragment"
        "production_model_rc_2d_shadows_soft.frag|fragment"
        "production_model_rc_unshadowed_soft.frag|fragment"
    )
    foreach(_shader_spec IN LISTS BTBH_GPU_SHADER_SPECS)
        string(REPLACE "|" ";" _shader_parts "${_shader_spec}")
        list(GET _shader_parts 0 _shader_name)
        list(GET _shader_parts 1 _shadercross_stage)

        set(
            _shader_source
            "${BTBH_RENDERER_ROOT}/shaders/gpu/${_shader_name}.hlsl"
        )
        set(
            _shader_spirv
            "${BTBH_GPU_SHADER_OUTPUT_DIR}/${_shader_name}.spv"
        )
        set(
            _shader_msl
            "${BTBH_GPU_SHADER_OUTPUT_DIR}/${_shader_name}.msl"
        )
        set(
            _shader_reflection
            "${BTBH_GPU_SHADER_OUTPUT_DIR}/${_shader_name}.json"
        )
        set(
            _shader_dependencies
            shadercross
            "${_shader_source}"
            "${BTBH_RENDERER_ROOT}/shaders/gpu/production_surface.hlsli"
            # (Since 0.25.0: the slab and pane functions, moved verbatim out of production_model.frag.hlsl, which the
            # surface detail's bake shares.)
            "${BTBH_RENDERER_ROOT}/shaders/gpu/production_surface_detail.hlsli"
            "${BTBH_RENDERER_ROOT}/shaders/gpu/production_dig_mask.hlsli"
            "${BTBH_RENDERER_ROOT}/shaders/gpu/production_world_detail.hlsli"
            # RFC 0020 (since 0.18.0): the cover and still ice, which the scene fragment shaders include.
            "${BTBH_RENDERER_ROOT}/shaders/gpu/production_cover.hlsli"
        )
        if(
            _shader_name STREQUAL "production_model_unshadowed.frag" OR
            _shader_name STREQUAL "production_model_2d_shadows.frag" OR
            _shader_name STREQUAL "production_model_rc.frag" OR
            _shader_name STREQUAL "production_model_rc_2d_shadows.frag" OR
            _shader_name STREQUAL "production_model_rc_unshadowed.frag" OR
            _shader_name MATCHES "^production_model_cover" OR
            _shader_name MATCHES "^production_model_lean"
        )
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_model.frag.hlsl"
            )
        endif()
        # RFC 0028 (0.31.0): the height fade's files: production_model.frag.hlsl's fifteen _fade siblings (built from its
        # source with BTBH_HEIGHT_FADE, the _cover and _lean ones taken by the rule above too) and the prepass's
        # production_prepass_fade.frag, both with the fade's cut.
        if(_shader_name MATCHES "^production_model.*_fade\\.frag$")
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_model.frag.hlsl"
            )
        endif()
        # RFC 0035 (0.43.0): the water flow's six _flow siblings, built from its source with BTBH_WATER_FLOW.
        if(_shader_name MATCHES "^production_model.*_flow\\.frag$")
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_model.frag.hlsl"
            )
        endif()
        # RFC 0036 (0.44.0): the cel look's 24 _cel twins, built from its source with BTBH_CEL (the _cel_fade ones are
        # taken by the fade's rule above too).
        if(_shader_name MATCHES "^production_model.*_cel\\.frag$")
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_model.frag.hlsl"
            )
        endif()
        # RFC 0037 (0.45.0): the soft fade's six _soft twins, built from its source with BTBH_SOFT_FADE (not the fast
        # unlit shader's _soft files, which its own rules take).
        if(_shader_name MATCHES "^production_model(_rc)?(_2d_shadows|_unshadowed)?_soft\\.frag$")
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_model.frag.hlsl"
            )
        endif()
        if(
            _shader_name MATCHES "^production_model.*_fade\\.frag$" OR
            _shader_name STREQUAL "production_prepass_fade.frag"
        )
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_height_fade.hlsli"
            )
        endif()
        # RFC 0013: the lit particle's shadow variants, built from its source with a define.
        if(
            _shader_name STREQUAL "production_particle_lit_2d_shadows.frag" OR
            _shader_name STREQUAL "production_particle_lit_unshadowed.frag"
        )
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_particle_lit.frag.hlsl"
            )
        endif()
        # 0.27.1: the fast unlit shader's soft fade variant, built from its source with a define (the _volumes one is
        # taken by the IN_VOLUMES rule below).
        if(_shader_name STREQUAL "production_model_unlit_soft.frag")
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_model_unlit.frag.hlsl"
            )
        endif()
        # RFC 0026 (0.28.0): the FX card's files, built from the fast unlit shader's source with defines, and the card's
        # arithmetic.
        if(_shader_name MATCHES "^production_model_unlit_fx")
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_model_unlit.frag.hlsl"
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_fx_card.hlsli"
            )
        endif()
        # Effect volumes (RFC 0038): the entry, the resources, the stage table and each effect's port.
        if(_shader_name MATCHES "^production_effect_volume")
            file(GLOB _effect_volume_sources "${BTBH_RENDERER_ROOT}/shaders/gpu/sfx/*.hlsli")
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_effect_volume_main.hlsli"
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_effect_volume_resources.hlsli"
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_effect_volume_stage.hlsli"
                ${_effect_volume_sources}
            )
        endif()
        # Vertex shaders built from another's source with a define (RFC 0009's table variant, RFC 0012's lifted ones,
        # the RC material sources).
        if(
            _shader_name STREQUAL "production_model_detail_table.vert" OR
            _shader_name STREQUAL "production_model_lift.vert" OR
            _shader_name STREQUAL "production_model_detail_table_lift.vert" OR
            _shader_name STREQUAL "production_rc_material_source.vert"
        )
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_model.vert.hlsl"
            )
        endif()
        if(
            _shader_name STREQUAL "production_model.vert" OR
            _shader_name STREQUAL "production_model_detail_table.vert" OR
            _shader_name STREQUAL "production_model_lift.vert" OR
            _shader_name STREQUAL "production_model_detail_table_lift.vert" OR
            _shader_name STREQUAL "production_rc_material_source.vert"
        )
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_height_lift.hlsli"
            )
        endif()
        if(_shader_name STREQUAL "production_rc_animated_material_source.vert")
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_animated_model.vert.hlsl"
            )
        endif()
        if(
            _shader_name MATCHES "^production_model" OR
            _shader_name MATCHES "^production_animated_model" OR
            _shader_name MATCHES "^production_particle_lit" OR
            _shader_name MATCHES "^production_rc_.*material_source"
        )
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_temporal.hlsli"
            )
        endif()
        # RFC 0013 phase 2 (0.14.0): the particle transmittance map's read, in the lit particles and the scene shaders.
        if(
            _shader_name MATCHES "^production_model.*\.frag$" OR
            _shader_name MATCHES "^production_particle_lit"
        )
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_particle_shadow.hlsli"
            )
        endif()
        # The instance's light factor (BTBH_GPU_SCENE_BATCH_INSTANCE_LIGHT_FACTOR, since 0.11.0).
        if(
            _shader_name MATCHES "^production_model.*\\.frag$" OR
            _shader_name STREQUAL "production_rc_material_source.frag"
        )
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_light_factor.hlsli"
            )
        endif()
        if(_shader_name MATCHES "^production_fsr3_")
            file(
                GLOB_RECURSE
                _fsr3_headers
                "${BTBH_RENDERER_ROOT}/shaders/gpu/fsr3/*.h"
                "${BTBH_RENDERER_ROOT}/shaders/gpu/fsr3/*.hlsli"
            )
            list(APPEND _shader_dependencies ${_fsr3_headers})
        endif()
        # (0.27.0: the phone TAAU's two resolves are production_taau.hlsli with a define.)
        if(_shader_name MATCHES "^production_taau_resolve_")
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_taau.hlsli"
            )
        endif()
        if(_shader_name MATCHES "^production_smaa_")
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_smaa_common.hlsli"
                "${BTBH_RENDERER_ROOT}/shaders/external/SMAA.hlsl"
            )
        endif()
        if(_shader_name MATCHES "^production_hbao")
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_hbao.hlsli"
            )
        endif()
        if(_shader_name STREQUAL "production_hrc_resolve.comp")
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_rc_omni_shadow.hlsli"
            )
        endif()
        if(
            _shader_name STREQUAL "production_hrc_trace.comp" OR
            _shader_name STREQUAL "production_hrc_finish.comp"
        )
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_hrc_source_transport.hlsli"
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_hrc_media.hlsli"
            )
        endif()
        if(
            _shader_name STREQUAL "production_lut.frag" OR
            _shader_name STREQUAL "production_post.frag" OR
            _shader_name STREQUAL "production_tilt_shift.frag"
        )
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_tonemap.hlsli"
            )
        endif()
        if(_shader_name MATCHES "^production_hrc_(trace|merge_up|merge_down)\\.comp$")
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_hrc_fresh_fans.hlsli"
            )
        endif()
        # RFC 0021: the half-resolution reflections' passes are the resolve's source with BTBH_SSR_PASS.
        if(_shader_name MATCHES "^production_ssr_")
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_ssao_resolve.frag.hlsl"
            )
        endif()
        # RFC 0018: the distortion's helpers, and the displaced composites' source.
        if(_shader_name MATCHES "^production_distortion\\.")
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_distortion.hlsli"
            )
        endif()
        if(_shader_name MATCHES "^production_hdr_composite_distort")
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_hdr_composite.frag.hlsl"
            )
        endif()
        # RFC 0019: the IN_VOLUMES variants (the lit particle's, the fast unlit shader's) are their source
        # with a define, and the volumes' helpers; the analytic tier's shared helpers.
        if(_shader_name MATCHES "^(production_[a-z0-9_]+)_volumes\\.frag$")
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_volume.hlsli"
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_volume_analytic.hlsli"
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_volume_in.hlsli"
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_particle_lit.frag.hlsl"
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_model_unlit.frag.hlsl"
            )
        endif()
        # RFC 0019: the volumes' helpers, and the reactive apply's source.
        if(_shader_name MATCHES "^production_volume_")
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_volume.hlsli"
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_volume_analytic.hlsli"
            )
        endif()
        # RFC 0019 phase 2 (since 0.29.0): the anchor variants are their sources with BTBH_VOLUME_ANCHOR, and the
        # anchor's helpers.
        if(_shader_name MATCHES "^production_volume_[a-z_]*anchor\\.(comp|frag)$")
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_volume_anchor.hlsli"
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_volume_froxel.comp.hlsl"
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_volume_analytic.frag.hlsl"
            )
        endif()
        # RFC 0029 (since 0.32.0): the churn variants are the anchor variants' sources with BTBH_VOLUME_CHURN, and the
        # anchor's helpers (the pattern above doesn't match _anchor_churn).
        if(_shader_name MATCHES "^production_volume_[a-z_]*anchor_churn\\.(comp|frag)$")
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_volume_anchor.hlsli"
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_volume_froxel.comp.hlsl"
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_volume_analytic.frag.hlsl"
            )
        endif()
        # RFC 0030 (since 0.33.0): the shares variants are the froxel pass's source with BTBH_VOLUME_SHARES (and the
        # churn variants' defines), and the anchor's helpers (the patterns above don't match _shares).
        if(_shader_name MATCHES "^production_volume_froxel_[a-z_]*shares\\.comp$")
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_volume_anchor.hlsli"
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_volume_froxel.comp.hlsl"
            )
        endif()
        if(_shader_name STREQUAL "production_volume_apply_reactive.frag")
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_volume_apply.frag.hlsl"
            )
        endif()
        if(_shader_name STREQUAL "production_volume_froxel_global_cap.comp")
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_volume_froxel.comp.hlsl"
            )
        endif()
        if(_shader_name STREQUAL "production_volume_integrate_global_cap.comp")
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_volume_integrate.comp.hlsl"
            )
        endif()
        # RFC 0036 (0.44.0, decision 19): the post tail's and the occlusion resolves' _cel twins, each its source with
        # BTBH_CEL (and BTBH_HDR_OUTPUT for the _hdr_cel ones), and the tone and HDR helpers.
        if(_shader_name MATCHES "^(production_(post|lut|tilt_shift|hbao_resolve|ssao_resolve))(_hdr)?_cel\\.frag$")
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/${CMAKE_MATCH_1}.frag.hlsl"
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_tonemap.hlsli"
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_hdr.hlsli"
            )
        endif()
        # RFC 0017: an HDR variant is its SDR source with BTBH_HDR_OUTPUT, and the HDR helpers.
        if(_shader_name MATCHES "^(production_[a-z0-9_]+)_hdr\\.frag$")
            list(
                APPEND
                _shader_dependencies
                "${BTBH_RENDERER_ROOT}/shaders/gpu/${CMAKE_MATCH_1}.frag.hlsl"
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_tonemap.hlsli"
                "${BTBH_RENDERER_ROOT}/shaders/gpu/production_hdr.hlsli"
            )
        endif()
        add_custom_command(
            OUTPUT "${_shader_spirv}"
            COMMAND
                ${CMAKE_COMMAND} -E make_directory
                "${BTBH_GPU_SHADER_OUTPUT_DIR}"
            COMMAND
                "$<TARGET_FILE:shadercross>"
                "${_shader_source}"
                -s HLSL
                -d SPIRV
                -t "${_shadercross_stage}"
                -e main
                -I "${BTBH_RENDERER_ROOT}/shaders/gpu"
                -o "${_shader_spirv}"
            DEPENDS ${_shader_dependencies}
            COMMENT "Compiling ${_shader_name} HLSL to SPIR-V"
            VERBATIM
        )
        # These three FSR 3 passes use atomics on a RWTexture2D<uint>. Below MSL 3.1 SPIRV-Cross emulates those with
        # an extra `device atomic_uint* <name>_atomic [[buffer(n)]]`, and SDL_shadercross's compute path never sets
        # that n (the msl_buffer of its texture bindings is left uninitialised), so n was stack garbage on some runs
        # (buffer(1384872424)) and 0 on others, which collides with the first uniform buffer; SDL_GPU never binds such
        # a buffer either. MSL 3.1 has native texture atomics: no extra buffer, nothing left unset.
        set(_shader_msl_version 2.4.0)
        if(_shader_name MATCHES "^production_fsr3_(luma_pyramid|prepare_inputs|shading_change_pyramid)\\.comp$")
            set(_shader_msl_version 3.1.0)
        endif()
        add_custom_command(
            OUTPUT
                "${_shader_msl}"
                "${_shader_reflection}"
            COMMAND
                "$<TARGET_FILE:shadercross>"
                "${_shader_spirv}"
                -s SPIRV
                -d MSL
                -t "${_shadercross_stage}"
                -e main
                --msl-version "${_shader_msl_version}"
                -o "${_shader_msl}"
            COMMAND
                "$<TARGET_FILE:shadercross>"
                "${_shader_spirv}"
                -s SPIRV
                -d JSON
                -t "${_shadercross_stage}"
                -e main
                -o "${_shader_reflection}"
            DEPENDS
                shadercross
                "${_shader_spirv}"
            COMMENT "Translating and reflecting ${_shader_name} SPIR-V"
            VERBATIM
        )

        list(
            APPEND
            BTBH_GPU_SHADER_ARTIFACTS
            "${_shader_spirv}"
            "${_shader_msl}"
            "${_shader_reflection}"
        )

        # These six FSR 3 passes make no metallib; btbh_gpu_fsr3 keeps FSR 1 on Metal. Three (accumulate,
        # luma_instability, prepare_reactivity) give two resources one Metal texture index in their MSL 2.4 (SRVs read
        # with Load are renumbered as storage textures). The other three (luma_pyramid, prepare_inputs,
        # shading_change_pyramid) are translated at MSL 3.1 since 0.40.0 (above) and no longer collide, but MSL 3.1
        # needs macOS 14 and the metallib step compiles for 2.4 (the floor, macOS 12).
        set(_shader_metallib_supported TRUE)
        if(_shader_name MATCHES "^production_fsr3_(accumulate|luma_instability|luma_pyramid|prepare_inputs|prepare_reactivity|shading_change_pyramid)\\.comp$")
            set(_shader_metallib_supported FALSE)
        endif()
        # (0.27.0: the phone TAAU's shaders were made for Android's Vulkan; their MSL is generated and checked, but they
        # have never been compiled on a Mac, so they make no metallib, and neither the build nor tools/check.sh (which
        # skips them on Darwin) asks a Mac for one. On Metal the mode finds its resolve missing once and its frames run
        # LINEAR, as their report says.)
        if(_shader_name MATCHES "^production_taau_")
            set(_shader_metallib_supported FALSE)
        endif()
        if(APPLE AND _shader_metallib_supported)
            set(
                _shader_air
                "${BTBH_GPU_SHADER_OUTPUT_DIR}/${_shader_name}.air"
            )
            set(
                _shader_metallib
                "${BTBH_GPU_SHADER_OUTPUT_DIR}/${_shader_name}.metallib"
            )
            add_custom_command(
                OUTPUT "${_shader_metallib}"
                COMMAND
                    xcrun -sdk macosx metal
                    -std=macos-metal2.4
                    -x metal
                    -c "${_shader_msl}"
                    -o "${_shader_air}"
                COMMAND
                    xcrun -sdk macosx metallib
                    "${_shader_air}"
                    -o "${_shader_metallib}"
                DEPENDS "${_shader_msl}"
                COMMENT "Compiling ${_shader_name} MSL to metallib"
                VERBATIM
            )
            list(APPEND BTBH_GPU_SHADER_ARTIFACTS "${_shader_metallib}")
        endif()
    endforeach()

    set(BTBH_GPU_RUNTIME_ASSET_ARTIFACTS)
    foreach(_asset_name IN ITEMS
        "brdf_lut_512_rg16_float.raw"
        "smaa_area_160x560_rg8.raw"
        "smaa_search_64x16_r8.raw"
    )
        set(_asset_source "${BTBH_RENDERER_ROOT}/assets/${_asset_name}")
        set(
            _asset_destination
            "${BTBH_GPU_SHADER_OUTPUT_DIR}/${_asset_name}"
        )
        add_custom_command(
            OUTPUT "${_asset_destination}"
            COMMAND
                ${CMAKE_COMMAND} -E make_directory
                "${BTBH_GPU_SHADER_OUTPUT_DIR}"
            COMMAND
                ${CMAKE_COMMAND} -E copy_if_different
                "${_asset_source}"
                "${_asset_destination}"
            DEPENDS "${_asset_source}"
            COMMENT "Staging GPU runtime asset ${_asset_name}"
            VERBATIM
        )
        list(
            APPEND
            BTBH_GPU_RUNTIME_ASSET_ARTIFACTS
            "${_asset_destination}"
        )
    endforeach()

    add_custom_target(
        btbh_gpu_shaders
        DEPENDS
            ${BTBH_GPU_SHADER_ARTIFACTS}
            ${BTBH_GPU_RUNTIME_ASSET_ARTIFACTS}
    )

    set(BTBH_GPU_SOURCES
        "${BTBH_RENDERER_ROOT}/src/gpu/btbh_gpu_canvas.c"
        "${BTBH_RENDERER_ROOT}/src/gpu/btbh_gpu_contract.c"
        "${BTBH_RENDERER_ROOT}/src/gpu/btbh_gpu_custom_mesh.c"
        "${BTBH_RENDERER_ROOT}/src/gpu/btbh_gpu_device.c"
        "${BTBH_RENDERER_ROOT}/src/gpu/btbh_gpu_font.c"
        "${BTBH_RENDERER_ROOT}/src/gpu/btbh_gpu_frame.c"
        "${BTBH_RENDERER_ROOT}/src/gpu/btbh_gpu_fsr3.c"
        "${BTBH_RENDERER_ROOT}/src/gpu/btbh_gpu_instance_buffer.c"
        "${BTBH_RENDERER_ROOT}/src/gpu/btbh_gpu_model.c"
        "${BTBH_RENDERER_ROOT}/src/gpu/btbh_gpu_pipeline_cache.c"
        "${BTBH_RENDERER_ROOT}/src/gpu/btbh_gpu_holographic_radiance_cascades.c"
        "${BTBH_RENDERER_ROOT}/src/gpu/btbh_gpu_radiance_cascades.c"
        "${BTBH_RENDERER_ROOT}/src/gpu/btbh_gpu_resources.c"
        "${BTBH_RENDERER_ROOT}/src/gpu/btbh_gpu_scene.c"
        "${BTBH_RENDERER_ROOT}/src/gpu/btbh_gpu_sdf_terrain.c"
        "${BTBH_RENDERER_ROOT}/src/gpu/btbh_gpu_texture.c"
        "${BTBH_RENDERER_ROOT}/src/gpu/btbh_gpu_window.c"
    )
    add_library(btbh_gpu STATIC ${BTBH_GPU_SOURCES})
    # cgltf, stb_image and stb_truetype come from the pinned raylib submodule.
    target_include_directories(btbh_gpu
        PUBLIC
            "${BTBH_RENDERER_ROOT}/include"
        PRIVATE
            "${BTBH_RENDERER_ROOT}/external/raylib/src/external"
            "${BTBH_ASSIMP_INC}"
    )
    target_compile_definitions(
        btbh_gpu
        PRIVATE
            SDL_MAIN_HANDLED
            BTBH_GPU_HAS_ASSIMP=1
    )
    target_link_libraries(
        btbh_gpu
        PRIVATE
            SDL3::SDL3-static
            ${BTBH_ASSIMP_LIB}
    )
    set_property(TARGET btbh_gpu PROPERTY C_STANDARD 11)
    if(MSVC)
        target_compile_options(btbh_gpu PRIVATE /W4 /WX)
    else()
        target_compile_options(
            btbh_gpu
            PRIVATE
                -Wall
                -Wextra
                -Wpedantic
                -Werror
        )
    endif()

    # Not every native test source is committed, so a checkout configures without
    # the tests unless they are asked for; the game builds need none of them.
    if(BTBH_BUILD_GPU_NATIVE_TESTS)
        # The library without assimp (since 0.33.0): its sources once more with BTBH_GPU_HAS_ASSIMP undefined, as
        # SwiftPM builds them off macOS, Windows and Linux, linked whole into a program that runs nothing, so a symbol
        # only the assimp build defines (btbh_gpu_model_set_debug_name before 0.33.0) fails the build. Not a test.
        add_executable(btbh_gpu_no_assimp_link
            ${BTBH_GPU_SOURCES}
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_no_assimp_link.c"
        )
        target_include_directories(btbh_gpu_no_assimp_link
            PRIVATE
                "${BTBH_RENDERER_ROOT}/include"
                "${BTBH_RENDERER_ROOT}/external/raylib/src/external"
        )
        target_compile_definitions(btbh_gpu_no_assimp_link PRIVATE SDL_MAIN_HANDLED)
        target_link_libraries(btbh_gpu_no_assimp_link PRIVATE SDL3::SDL3-static)
        set_property(TARGET btbh_gpu_no_assimp_link PROPERTY C_STANDARD 11)
        if(MSVC)
            target_compile_options(btbh_gpu_no_assimp_link PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_no_assimp_link PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
            # The library's own sources need libm where it is separate (Linux), as the tests that compile them do.
            target_link_libraries(btbh_gpu_no_assimp_link PRIVATE m)
        endif()

        add_executable(btbh_gpu_contract_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_contract_test.c"
        )
        target_link_libraries(btbh_gpu_contract_test PRIVATE btbh_gpu)
        add_test(NAME btbh_gpu_contract COMMAND btbh_gpu_contract_test)

        add_executable(btbh_gpu_radiance_cascades_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_radiance_cascades_test.c"
        )
        target_include_directories(
            btbh_gpu_radiance_cascades_test
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_link_libraries(
            btbh_gpu_radiance_cascades_test
            PRIVATE btbh_gpu
        )
        add_test(
            NAME btbh_gpu_radiance_cascades
            COMMAND btbh_gpu_radiance_cascades_test
        )

        add_executable(btbh_gpu_scene_blend_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_scene_blend_test.c"
        )
        target_include_directories(
            btbh_gpu_scene_blend_test
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_link_libraries(
            btbh_gpu_scene_blend_test
            PRIVATE btbh_gpu SDL3::SDL3-static
        )
        add_test(
            NAME btbh_gpu_scene_blend
            COMMAND btbh_gpu_scene_blend_test
        )

        # The opaque pass's front-to-back order, the batch flags' layout, the procedural detail's accepted
        # parameters and RFC 0011's run key (no GPU).
        add_executable(btbh_gpu_scene_order_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_scene_order_test.c"
        )
        target_include_directories(
            btbh_gpu_scene_order_test
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_link_libraries(
            btbh_gpu_scene_order_test
            PRIVATE btbh_gpu SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_scene_order_test PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_scene_order_test PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_test(
            NAME btbh_gpu_scene_order
            COMMAND btbh_gpu_scene_order_test
        )

        # The phone TAAU's cheap rigid bound against the clipped box it bounds (since 0.27.0): on the CPU, never smaller
        # (bent worlds far from the bend's centre, sheared matrices, off the screen, the near plane).
        add_executable(btbh_gpu_taau_bound_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_taau_bound_test.c"
        )
        target_include_directories(
            btbh_gpu_taau_bound_test
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_link_libraries(
            btbh_gpu_taau_bound_test
            PRIVATE btbh_gpu SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_taau_bound_test PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_taau_bound_test PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_test(
            NAME btbh_gpu_taau_bound
            COMMAND btbh_gpu_taau_bound_test
        )

        # RFC 0017: HDR output's curves on the CPU (btbh_gpu_hdr.h: the gain, the knee, PQ, the encode, the fold) and
        # the public structs' layout, without a GPU.
        add_executable(btbh_gpu_hdr_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_hdr_test.c"
        )
        target_include_directories(
            btbh_gpu_hdr_test
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_link_libraries(btbh_gpu_hdr_test PRIVATE btbh_gpu)
        if(MSVC)
            target_compile_options(btbh_gpu_hdr_test PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_hdr_test PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_test(
            NAME btbh_gpu_hdr
            COMMAND btbh_gpu_hdr_test
        )

        # RFC 0018: screen-space distortion's reference on the CPU (btbh_gpu_distortion.h: the setter's checks, the
        # profiles, the fold clamp, the haze, the culling, the view rules) and the public struct's layout, without a GPU.
        add_executable(btbh_gpu_distortion_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_distortion_test.c"
        )
        target_include_directories(
            btbh_gpu_distortion_test
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_link_libraries(btbh_gpu_distortion_test PRIVATE btbh_gpu)
        if(MSVC)
            target_compile_options(btbh_gpu_distortion_test PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_distortion_test PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_test(
            NAME btbh_gpu_distortion
            COMMAND btbh_gpu_distortion_test
        )

        # RFC 0019: lit volumes on the CPU (btbh_gpu_volumes.h: the setter's checks of the numbers, the slices, the noise,
        # the shapes, the integration, the analytic tier) and the public structs' layout, without a GPU.
        add_executable(btbh_gpu_volumes_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_volumes_test.c"
        )
        target_include_directories(
            btbh_gpu_volumes_test
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_link_libraries(btbh_gpu_volumes_test PRIVATE btbh_gpu)
        if(MSVC)
            target_compile_options(btbh_gpu_volumes_test PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_volumes_test PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_test(
            NAME btbh_gpu_volumes
            COMMAND btbh_gpu_volumes_test
        )

        # RFC 0020: the cover laid by facing and still ice on the CPU (btbh_gpu_cover.h: the setter's checks, the block,
        # the facing, the noise, the relief, MUD's puddles, the ice's plates, cracks and frost) and the public structs'
        # layout, without a GPU.
        add_executable(btbh_gpu_cover_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_cover_test.c"
        )
        target_include_directories(
            btbh_gpu_cover_test
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_link_libraries(btbh_gpu_cover_test PRIVATE btbh_gpu)
        if(MSVC)
            target_compile_options(btbh_gpu_cover_test PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_cover_test PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_test(
            NAME btbh_gpu_cover
            COMMAND btbh_gpu_cover_test
        )

        # RFC 0036 phase 1 (0.44.0): the cel look on the CPU (btbh_gpu_cel.h: the setter's checks, the starting set,
        # the frame's words, the bands, the AO steps, the posterize, the vibrance, the HDR knee following the shoulder)
        # and the public struct's layout, without a GPU.
        add_executable(btbh_gpu_cel_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_cel_test.c"
        )
        target_include_directories(
            btbh_gpu_cel_test
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_link_libraries(btbh_gpu_cel_test PRIVATE btbh_gpu)
        if(MSVC)
            target_compile_options(btbh_gpu_cel_test PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_cel_test PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_test(
            NAME btbh_gpu_cel
            COMMAND btbh_gpu_cel_test
        )

        # RFC 0008: the world detail's projection, frame and seed (the C copy of production_world_detail.hlsli),
        # its uniforms and its refusals, without a GPU.
        add_executable(btbh_gpu_world_detail_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_world_detail_test.c"
        )
        target_include_directories(
            btbh_gpu_world_detail_test
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_link_libraries(btbh_gpu_world_detail_test PRIVATE btbh_gpu)
        if(MSVC)
            target_compile_options(btbh_gpu_world_detail_test PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_world_detail_test PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
            target_link_libraries(btbh_gpu_world_detail_test PRIVATE m)
        endif()
        add_test(
            NAME btbh_gpu_world_detail
            COMMAND btbh_gpu_world_detail_test
        )

        # RFC 0026 (0.28.0): the FX card's C copies (the frames, the ramp's coordinate, the noise's offsets, the polar
        # mapping and its gradients, the erosion, the output by the blend), its refusals and its block, without a GPU.
        add_executable(btbh_gpu_fx_card_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_fx_card_test.c"
        )
        target_include_directories(
            btbh_gpu_fx_card_test
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_link_libraries(btbh_gpu_fx_card_test PRIVATE btbh_gpu)
        if(MSVC)
            target_compile_options(btbh_gpu_fx_card_test PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_fx_card_test PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
            target_link_libraries(btbh_gpu_fx_card_test PRIVATE m)
        endif()
        add_test(
            NAME btbh_gpu_fx_card
            COMMAND btbh_gpu_fx_card_test
        )

        # RFC 0028 (0.31.0): the height fade's C copy (the steps, the band, the least opacity, NaN and the infinities,
        # the phase; since 0.35.0 the temporal pattern's noise) and its refusals, without a GPU.
        add_executable(btbh_gpu_height_fade_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_height_fade_test.c"
        )
        target_include_directories(
            btbh_gpu_height_fade_test
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_link_libraries(btbh_gpu_height_fade_test PRIVATE btbh_gpu SDL3::SDL3-static)
        if(MSVC)
            target_compile_options(btbh_gpu_height_fade_test PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_height_fade_test PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
            target_link_libraries(btbh_gpu_height_fade_test PRIVATE m)
        endif()
        add_test(
            NAME btbh_gpu_height_fade
            COMMAND btbh_gpu_height_fade_test
        )

        # RFC 0013: the lit particle's C copies (the wrap, the phase, the transmission, the fog and its make-up), the
        # refusals of a lit particle and of the UV rect, and the frame block's layout, without a GPU.
        add_executable(btbh_gpu_particle_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_particle_test.c"
        )
        target_include_directories(
            btbh_gpu_particle_test
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_link_libraries(btbh_gpu_particle_test PRIVATE btbh_gpu)
        if(MSVC)
            target_compile_options(btbh_gpu_particle_test PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_particle_test PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
            target_link_libraries(btbh_gpu_particle_test PRIVATE m)
        endif()
        add_test(
            NAME btbh_gpu_particle
            COMMAND btbh_gpu_particle_test
        )

        # RFC 0012: the height lift's C copy (the heightfield's texels and halves, the bilinear read, the lift and the
        # tilt), its block and its refusals, without a GPU.
        add_executable(btbh_gpu_height_lift_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_height_lift_test.c"
        )
        target_include_directories(
            btbh_gpu_height_lift_test
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_link_libraries(btbh_gpu_height_lift_test PRIVATE btbh_gpu SDL3::SDL3-static)
        if(MSVC)
            target_compile_options(btbh_gpu_height_lift_test PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_height_lift_test PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
            target_link_libraries(btbh_gpu_height_lift_test PRIVATE m)
        endif()
        add_test(
            NAME btbh_gpu_height_lift
            COMMAND btbh_gpu_height_lift_test
        )
        # RFC 0035 (0.43.0): the water flow's C side (its refusals, the phases, the block and the shift the shader
        # makes), without a GPU.
        add_executable(btbh_gpu_water_flow_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_water_flow_test.c"
        )
        target_include_directories(
            btbh_gpu_water_flow_test
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_link_libraries(btbh_gpu_water_flow_test PRIVATE btbh_gpu SDL3::SDL3-static)
        if(MSVC)
            target_compile_options(btbh_gpu_water_flow_test PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_water_flow_test PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
            target_link_libraries(btbh_gpu_water_flow_test PRIVATE m)
        endif()
        add_test(
            NAME btbh_gpu_water_flow
            COMMAND btbh_gpu_water_flow_test
        )

        add_executable(btbh_gpu_gamepad_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_gamepad_test.c"
        )
        target_link_libraries(btbh_gpu_gamepad_test PRIVATE btbh_gpu SDL3::SDL3-static)
        add_test(NAME btbh_gpu_gamepad COMMAND btbh_gpu_gamepad_test)

        # The window's gamepad roster (since 0.15.0): slots, hot-plug, identity, per-pad edges and rumble, with SDL's
        # virtual gamepads on the dummy video driver (no GPU, no display), as btbh_gpu_gamepad.
        add_executable(btbh_gpu_gamepad_roster_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_gamepad_roster_test.c"
        )
        target_link_libraries(btbh_gpu_gamepad_roster_test PRIVATE btbh_gpu SDL3::SDL3-static)
        if(MSVC)
            target_compile_options(btbh_gpu_gamepad_roster_test PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_gamepad_roster_test PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_test(NAME btbh_gpu_gamepad_roster COMMAND btbh_gpu_gamepad_roster_test)

        add_executable(btbh_gpu_window_config_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_window_config_test.c"
        )
        target_include_directories(
            btbh_gpu_window_config_test
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_link_libraries(
            btbh_gpu_window_config_test
            PRIVATE btbh_gpu SDL3::SDL3-static
        )
        add_test(
            NAME btbh_gpu_window_config
            COMMAND btbh_gpu_window_config_test
        )

        add_executable(btbh_gpu_animation_math_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_animation_math_test.c"
        )
        target_include_directories(
            btbh_gpu_animation_math_test
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(
            btbh_gpu_animation_math_test
            PRIVATE
                BTBH_GPU_ANIMATION_FIXTURE_PATH="${BTBH_RENDERER_ROOT}/Tests/Fixtures/blended-animation.gltf"
                BTBH_GPU_ROOT_AFTER_CHILDREN_FIXTURE_PATH="${BTBH_RENDERER_ROOT}/Tests/Fixtures/root-after-children-skin.gltf"
        )
        target_link_libraries(
            btbh_gpu_animation_math_test
            PRIVATE btbh_gpu SDL3::SDL3-static
        )
        add_test(
            NAME btbh_gpu_animation_math
            COMMAND btbh_gpu_animation_math_test
        )

        # The decoded animation sampler (0.16.0) against v0.15.0's cgltf reads, bit for bit, and the kept palettes.
        add_executable(btbh_gpu_animation_sampler_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_animation_sampler_test.c"
        )
        target_include_directories(
            btbh_gpu_animation_sampler_test
            PRIVATE
                "${BTBH_RENDERER_ROOT}/src/gpu"
                "${BTBH_RENDERER_ROOT}/external/raylib/src/external"
        )
        target_compile_definitions(
            btbh_gpu_animation_sampler_test
            PRIVATE
                BTBH_GPU_FIXTURE_DIR="${BTBH_RENDERER_ROOT}/Tests/Fixtures"
        )
        target_link_libraries(
            btbh_gpu_animation_sampler_test
            PRIVATE btbh_gpu SDL3::SDL3-static
        )
        add_test(
            NAME btbh_gpu_animation_sampler
            COMMAND btbh_gpu_animation_sampler_test
        )

        # Pose layers (0.30.0, RFC 0027): masks by node and a layer over the base, the identity of unmasked blends to
        # the bit, the refusals, the serial and the skeleton queries against cgltf's reading.
        add_executable(btbh_gpu_animation_layers_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_animation_layers_test.c"
        )
        target_include_directories(
            btbh_gpu_animation_layers_test
            PRIVATE
                "${BTBH_RENDERER_ROOT}/src/gpu"
                "${BTBH_RENDERER_ROOT}/external/raylib/src/external"
        )
        target_compile_definitions(
            btbh_gpu_animation_layers_test
            PRIVATE
                BTBH_GPU_FIXTURE_DIR="${BTBH_RENDERER_ROOT}/Tests/Fixtures"
        )
        target_link_libraries(
            btbh_gpu_animation_layers_test
            PRIVATE btbh_gpu SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_animation_layers_test PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_animation_layers_test PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
            target_link_libraries(btbh_gpu_animation_layers_test PRIVATE m)
        endif()
        add_test(
            NAME btbh_gpu_animation_layers
            COMMAND btbh_gpu_animation_layers_test
        )

        # Skeleton transforms (0.31.0): rest transforms and world matrices against cgltf's reading and the palettes to
        # the bit, the refusals, and the two test hooks made public hashing to 0.30.0's outputs.
        add_executable(btbh_gpu_animation_skeleton_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_animation_skeleton_test.c"
        )
        target_include_directories(
            btbh_gpu_animation_skeleton_test
            PRIVATE
                "${BTBH_RENDERER_ROOT}/src/gpu"
                "${BTBH_RENDERER_ROOT}/external/raylib/src/external"
        )
        target_compile_definitions(
            btbh_gpu_animation_skeleton_test
            PRIVATE
                BTBH_GPU_FIXTURE_DIR="${BTBH_RENDERER_ROOT}/Tests/Fixtures"
        )
        target_link_libraries(
            btbh_gpu_animation_skeleton_test
            PRIVATE btbh_gpu SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_animation_skeleton_test PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_animation_skeleton_test PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
            target_link_libraries(btbh_gpu_animation_skeleton_test PRIVATE m)
        endif()
        add_test(
            NAME btbh_gpu_animation_skeleton
            COMMAND btbh_gpu_animation_skeleton_test
        )

        add_executable(btbh_gpu_model_orm_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_model_orm_test.c"
        )
        target_include_directories(
            btbh_gpu_model_orm_test
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_link_libraries(
            btbh_gpu_model_orm_test
            PRIVATE btbh_gpu SDL3::SDL3-static
        )
        add_test(
            NAME btbh_gpu_model_orm
            COMMAND btbh_gpu_model_orm_test
        )

        add_executable(btbh_gpu_model_skinning_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_model_skinning_test.c"
        )
        target_include_directories(
            btbh_gpu_model_skinning_test
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_link_libraries(
            btbh_gpu_model_skinning_test
            PRIVATE btbh_gpu SDL3::SDL3-static
        )
        add_test(
            NAME btbh_gpu_model_skinning
            COMMAND btbh_gpu_model_skinning_test
        )

        add_executable(btbh_gpu_public_header_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_public_header_test.c"
        )
        target_compile_definitions(
            btbh_gpu_public_header_test
            PRIVATE
                BTBH_GPU_PUBLIC_HEADER_PATH="${BTBH_RENDERER_ROOT}/include/btbh_gpu/btbh_gpu.h"
        )
        add_test(
            NAME btbh_gpu_public_header
            COMMAND btbh_gpu_public_header_test
        )

        add_executable(btbh_gpu_resources_public_header_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_public_header_test.c"
        )
        target_compile_definitions(
            btbh_gpu_resources_public_header_test
            PRIVATE
                BTBH_GPU_PUBLIC_HEADER_PATH="${BTBH_RENDERER_ROOT}/include/btbh_gpu/btbh_gpu_resources.h"
        )
        add_test(
            NAME btbh_gpu_resources_public_header
            COMMAND btbh_gpu_resources_public_header_test
        )

        add_executable(btbh_gpu_resource_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_resource_test.c"
        )
        target_link_libraries(btbh_gpu_resource_test PRIVATE btbh_gpu)
        if(MSVC)
            target_compile_options(btbh_gpu_resource_test PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_resource_test PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_test(NAME btbh_gpu_resources COMMAND btbh_gpu_resource_test)

        # RFC 0007: the SDF terrain's CPU core (no window): determinism with and without jobs and budgets,
        # removal, heights against the mesh, seams, the edit cap and faceted meshes.
        add_executable(btbh_gpu_sdf_terrain_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_sdf_terrain_test.c"
        )
        target_include_directories(
            btbh_gpu_sdf_terrain_test
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_link_libraries(
            btbh_gpu_sdf_terrain_test
            PRIVATE btbh_gpu SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_sdf_terrain_test PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_sdf_terrain_test PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_test(NAME btbh_gpu_sdf_terrain COMMAND btbh_gpu_sdf_terrain_test)

        add_executable(btbh_gpu_phase2_shader_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_phase2_shader_test.c"
        )
        target_compile_definitions(btbh_gpu_phase2_shader_test
            PRIVATE
                BTBH_PRODUCTION_VERTEX_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_model.vert.json"
                BTBH_PRODUCTION_TABLE_VERTEX_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_model_detail_table.vert.json"
                BTBH_PRODUCTION_LIFT_VERTEX_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_model_lift.vert.json"
                BTBH_PRODUCTION_TABLE_LIFT_VERTEX_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_model_detail_table_lift.vert.json"
                BTBH_PRODUCTION_ANIMATED_VERTEX_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_animated_model.vert.json"
                BTBH_PRODUCTION_SHADOW_VERTEX_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_shadow.vert.json"
                BTBH_PRODUCTION_FAST_SHADOW_VERTEX_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_shadow_fast.vert.json"
                BTBH_PRODUCTION_ANIMATED_SHADOW_VERTEX_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_animated_shadow.vert.json"
                BTBH_PRODUCTION_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_model.frag.json"
                BTBH_PRODUCTION_2D_SHADOW_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_model_2d_shadows.frag.json"
                BTBH_PRODUCTION_UNSHADOWED_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_model_unshadowed.frag.json"
                BTBH_PRODUCTION_UNLIT_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_model_unlit.frag.json"
                BTBH_PRODUCTION_PARTICLE_LIT_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_particle_lit.frag.json"
                BTBH_PRODUCTION_PARTICLE_LIT_2D_SHADOW_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_particle_lit_2d_shadows.frag.json"
                BTBH_PRODUCTION_PARTICLE_LIT_UNSHADOWED_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_particle_lit_unshadowed.frag.json"
                BTBH_PRODUCTION_TRANSMITTANCE_VERTEX_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_particle_transmittance.vert.json"
                BTBH_PRODUCTION_TRANSMITTANCE_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_particle_transmittance.frag.json"
                BTBH_PRODUCTION_RC_MATERIAL_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_model_rc.frag.json"
                BTBH_PRODUCTION_RC_2D_SHADOW_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_model_rc_2d_shadows.frag.json"
                BTBH_PRODUCTION_RC_UNSHADOWED_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_model_rc_unshadowed.frag.json"
                BTBH_PRODUCTION_COVER_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_model_cover.frag.json"
                BTBH_PRODUCTION_COVER_2D_SHADOW_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_model_cover_2d_shadows.frag.json"
                BTBH_PRODUCTION_COVER_UNSHADOWED_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_model_cover_unshadowed.frag.json"
                BTBH_PRODUCTION_COVER_RC_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_model_cover_rc.frag.json"
                BTBH_PRODUCTION_COVER_RC_2D_SHADOW_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_model_cover_rc_2d_shadows.frag.json"
                BTBH_PRODUCTION_COVER_RC_UNSHADOWED_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_model_cover_rc_unshadowed.frag.json"
                BTBH_PRODUCTION_LEAN_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_model_lean.frag.json"
                BTBH_PRODUCTION_LEAN_SPOT_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_model_lean_spot.frag.json"
                BTBH_PRODUCTION_LEAN_UNSHADOWED_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_model_lean_unshadowed.frag.json"
                BTBH_PRODUCTION_LEAN_SPOT_TARGETS_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_model_lean_spot_targets.frag.json"
                BTBH_PRODUCTION_LEAN_LAMPS_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_model_lean_lamps.frag.json"
                BTBH_PRODUCTION_LEAN_SPOT_LAMPS_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_model_lean_spot_lamps.frag.json"
                BTBH_PRODUCTION_LEAN_UNSHADOWED_LAMPS_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_model_lean_unshadowed_lamps.frag.json"
                BTBH_PRODUCTION_LEAN_SPOT_TARGETS_LAMPS_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_model_lean_spot_targets_lamps.frag.json"
                BTBH_PRODUCTION_LEAN_LAMPS_FADE_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_model_lean_lamps_fade.frag.json"
                BTBH_PRODUCTION_LEAN_SPOT_LAMPS_FADE_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_model_lean_spot_lamps_fade.frag.json"
                BTBH_PRODUCTION_LEAN_UNSHADOWED_LAMPS_FADE_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_model_lean_unshadowed_lamps_fade.frag.json"
                BTBH_PRODUCTION_LEAN_SPOT_TARGETS_LAMPS_FADE_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_model_lean_spot_targets_lamps_fade.frag.json"
                BTBH_PRODUCTION_DETAIL_BAKE_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_detail_bake.frag.json"
                BTBH_PRODUCTION_SSAO_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_ssao.frag.json"
                BTBH_PRODUCTION_SSAO_DENOISE_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_ssao_denoise.frag.json"
                BTBH_PRODUCTION_SSAO_RESOLVE_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_ssao_resolve.frag.json"
                BTBH_PRODUCTION_HBAO_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_hbao.frag.json"
                BTBH_PRODUCTION_HBAO_DENOISE_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_hbao_denoise.frag.json"
                BTBH_PRODUCTION_HBAO_RESOLVE_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_hbao_resolve.frag.json"
                BTBH_PRODUCTION_RC_SOURCE_VERTEX_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_rc_source.vert.json"
                BTBH_PRODUCTION_RC_SOURCE_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_rc_source.frag.json"
                BTBH_PRODUCTION_RC_DIRECTIONAL_SOURCE_VERTEX_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_rc_directional_source.vert.json"
                BTBH_PRODUCTION_RC_DIRECTIONAL_SOURCE_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_rc_directional_source.frag.json"
                BTBH_PRODUCTION_RC_DIRECT_LIGHT_VERTEX_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_rc_direct_light.vert.json"
                BTBH_PRODUCTION_RC_DIRECT_LIGHT_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_rc_direct_light.frag.json"
                BTBH_PRODUCTION_RC_MATERIAL_SOURCE_VERTEX_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_rc_material_source.vert.json"
                BTBH_PRODUCTION_RC_ANIMATED_MATERIAL_SOURCE_VERTEX_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_rc_animated_material_source.vert.json"
                BTBH_PRODUCTION_RC_MATERIAL_SOURCE_FRAGMENT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_rc_material_source.frag.json"
                BTBH_PRODUCTION_HRC_TRACE_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_hrc_trace.comp.json"
                BTBH_PRODUCTION_HRC_MERGE_UP_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_hrc_merge_up.comp.json"
                BTBH_PRODUCTION_HRC_MERGE_DOWN_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_hrc_merge_down.comp.json"
                BTBH_PRODUCTION_HRC_REPROJECT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_hrc_reproject.comp.json"
                BTBH_PRODUCTION_HRC_FINISH_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_hrc_finish.comp.json"
                BTBH_PRODUCTION_HRC_BLUR_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_hrc_blur.comp.json"
                BTBH_PRODUCTION_HRC_RESOLVE_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_hrc_resolve.comp.json"
                BTBH_PRODUCTION_HRC_RECONSTRUCT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_hrc_reconstruct.comp.json"
                BTBH_PRODUCTION_RC_COMPOSE_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_rc_compose.frag.json"
                BTBH_PRODUCTION_LUT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_lut.frag.json"
                BTBH_PRODUCTION_CAS_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_cas.frag.json"
                BTBH_PRODUCTION_TILT_SHIFT_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_tilt_shift.frag.json"
                BTBH_PRODUCTION_POST_REFLECTION_PATH="${BTBH_GPU_SHADER_OUTPUT_DIR}/production_post.frag.json"
                # RFC 0026 (0.28.0): the FX card's eight files, by name in the folder.
                BTBH_PRODUCTION_SHADER_OUTPUT_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
        )
        add_dependencies(btbh_gpu_phase2_shader_test btbh_gpu_shaders)
        add_test(NAME btbh_gpu_phase2_shaders COMMAND btbh_gpu_phase2_shader_test)

        add_executable(btbh_gpu_device_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_device_smoke.c"
        )
        target_compile_definitions(btbh_gpu_device_smoke PRIVATE SDL_MAIN_HANDLED)
        target_link_libraries(
            btbh_gpu_device_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        add_test(NAME btbh_gpu_device_smoke COMMAND btbh_gpu_device_smoke)

        add_executable(btbh_gpu_window_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_window_smoke.c"
        )
        target_compile_definitions(btbh_gpu_window_smoke PRIVATE SDL_MAIN_HANDLED)
        target_link_libraries(
            btbh_gpu_window_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        add_test(NAME btbh_gpu_window_smoke COMMAND btbh_gpu_window_smoke)

        # A scene rendered into a render target beside a window's FSR 3 frames (two hidden windows).
        add_executable(btbh_gpu_scene_target_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_scene_target_smoke.c"
        )
        target_include_directories(
            btbh_gpu_scene_target_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_scene_target_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
        )
        target_link_libraries(
            btbh_gpu_scene_target_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        add_dependencies(btbh_gpu_scene_target_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_scene_target_smoke COMMAND btbh_gpu_scene_target_smoke)
        set_tests_properties(btbh_gpu_scene_target_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # Models sharing external textures (BTBH_GPU_MODEL_IMPORT_SHARE_EXTERNAL_TEXTURES), one hidden window.
        add_executable(btbh_gpu_model_texture_share_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_model_texture_share_smoke.c"
        )
        target_include_directories(
            btbh_gpu_model_texture_share_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_model_texture_share_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_FIXTURE_DIR="${BTBH_RENDERER_ROOT}/Tests/Fixtures"
        )
        target_link_libraries(
            btbh_gpu_model_texture_share_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_model_texture_share_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_model_texture_share_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_test(NAME btbh_gpu_model_texture_share_smoke COMMAND btbh_gpu_model_texture_share_smoke)
        set_tests_properties(btbh_gpu_model_texture_share_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # Every mip level of a texture whose sides differ is written (since 0.14.1: SDL 3.4's Vulkan GenerateMipmaps
        # leaves the last ones unwritten), the same bytes every way BTBH_GPU_DEBUG_MIPS makes them, and
        # BTBH_GPU_DEBUG_TEXTURE_MIP_HASH's read-backs (since 0.40.0), one hidden window.
        add_executable(btbh_gpu_texture_mips_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_texture_mips_smoke.c"
        )
        target_include_directories(
            btbh_gpu_texture_mips_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_texture_mips_smoke PRIVATE SDL_MAIN_HANDLED)
        target_link_libraries(
            btbh_gpu_texture_mips_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_texture_mips_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_texture_mips_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_test(NAME btbh_gpu_texture_mips_smoke COMMAND btbh_gpu_texture_mips_smoke)
        set_tests_properties(btbh_gpu_texture_mips_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # Upload batching (since 0.26.1): thousands of uploads through the batch's caps, mid-batch submits and
        # read-backs, another thread and a failed batch, read back byte for byte; the submits counted with the batch on
        # and with BTBH_GPU_UPLOAD_BATCH=0 (the _off test runs it all with the batch off), one hidden window.
        add_executable(btbh_gpu_upload_batch_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_upload_batch_smoke.c"
        )
        target_include_directories(
            btbh_gpu_upload_batch_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_upload_batch_smoke PRIVATE SDL_MAIN_HANDLED)
        target_link_libraries(
            btbh_gpu_upload_batch_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_upload_batch_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_upload_batch_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_test(NAME btbh_gpu_upload_batch_smoke COMMAND btbh_gpu_upload_batch_smoke)
        set_tests_properties(btbh_gpu_upload_batch_smoke PROPERTIES SKIP_RETURN_CODE 77)
        add_test(NAME btbh_gpu_upload_batch_smoke_off COMMAND btbh_gpu_upload_batch_smoke)
        set_tests_properties(btbh_gpu_upload_batch_smoke_off PROPERTIES
            SKIP_RETURN_CODE 77
            ENVIRONMENT "BTBH_GPU_UPLOAD_BATCH=0"
        )

        # A model load's images decoded on worker threads, the ORM pair's single decode and the load log (since 0.27.0):
        # 1 to 8 workers, the log at 0 to 2 and a decoded-ahead bound of one byte against no workers: the same sharing,
        # sizes, mips, formats and texels (every level read back), the same failure messages; three loads at once on
        # two devices; the pool joined with the last device and made again; hidden windows. BTBH_DECODE_SMOKE_MODE=bench
        # and texels run Be The Bullet Hell v2's BodyLibrary::load calls from a list.
        add_executable(btbh_gpu_decode_pool_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_decode_pool_smoke.c"
        )
        target_include_directories(
            btbh_gpu_decode_pool_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_decode_pool_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_FIXTURE_DIR="${BTBH_RENDERER_ROOT}/Tests/Fixtures"
        )
        target_link_libraries(
            btbh_gpu_decode_pool_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_decode_pool_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_decode_pool_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_test(NAME btbh_gpu_decode_pool_smoke COMMAND btbh_gpu_decode_pool_smoke)
        set_tests_properties(btbh_gpu_decode_pool_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # A model prepared on another thread and created on the device thread (since 0.37.0, RFC 0025 phase 1) against
        # btbh_gpu_window_model_load_ex in a second window, byte for byte: the reports, every model and primitive field,
        # the vertex and index bytes read back, the materials, every texture's texels and sharing, the share caches and
        # arenas; static, skinned and flat-normal models, glTF and GLB, external and embedded images, texture and
        # prepare failures; no decode workers and 2; the refusals; prepares with no device and through the last
        # device's shutdown; hidden windows.
        add_executable(btbh_gpu_model_prepare_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_model_prepare_smoke.c"
        )
        target_include_directories(
            btbh_gpu_model_prepare_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_model_prepare_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_FIXTURE_DIR="${BTBH_RENDERER_ROOT}/Tests/Fixtures"
        )
        target_link_libraries(
            btbh_gpu_model_prepare_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_model_prepare_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_model_prepare_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_test(NAME btbh_gpu_model_prepare_smoke COMMAND btbh_gpu_model_prepare_smoke)
        set_tests_properties(btbh_gpu_model_prepare_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # stb_image's decode as built (since 0.27.0 STBI_NEON on arm64, SSE2 on x86) against its generic C path and a
        # stored hash of Fixtures/decode-check.jpg's pixels made on x86: on the Mac it proves the NEON path's bytes. No GPU.
        add_executable(btbh_gpu_stb_decode_test
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_stb_decode_test.c"
        )
        target_include_directories(
            btbh_gpu_stb_decode_test
            PRIVATE
                "${BTBH_RENDERER_ROOT}/src/gpu"
                "${BTBH_RENDERER_ROOT}/external/raylib/src/external"
        )
        target_compile_definitions(btbh_gpu_stb_decode_test
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_FIXTURE_DIR="${BTBH_RENDERER_ROOT}/Tests/Fixtures"
        )
        target_link_libraries(
            btbh_gpu_stb_decode_test
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_stb_decode_test PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_stb_decode_test PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_test(NAME btbh_gpu_stb_decode COMMAND btbh_gpu_stb_decode_test)

        # Target views (btbh_gpu_window_scene_render_to_target_view, since 0.15.0): view_id 0 as render_to_target, kept
        # views' shadow maps, two views beside a window's FSR 3 frames, a rect's clear outside and border band inside,
        # release, prewarm and refusals; hidden windows.
        add_executable(btbh_gpu_scene_target_view_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_scene_target_view_smoke.c"
        )
        target_include_directories(
            btbh_gpu_scene_target_view_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_scene_target_view_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
        )
        target_link_libraries(
            btbh_gpu_scene_target_view_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_scene_target_view_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_scene_target_view_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_scene_target_view_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_scene_target_view_smoke COMMAND btbh_gpu_scene_target_view_smoke)
        set_tests_properties(btbh_gpu_scene_target_view_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # Scene views (btbh_gpu_window_scene_present_views, RFC 0014 phase 1, since 0.16.0): one view byte for byte as the
        # present, vertical and diagonal splits against their views joined, taps kept to their side, shared and own
        # shadow maps taking turns, the per-view report, the FSR 3 and cascades fallbacks and the refusals; hidden windows.
        add_executable(btbh_gpu_scene_views_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_scene_views_smoke.c"
        )
        target_include_directories(
            btbh_gpu_scene_views_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_scene_views_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
        )
        target_link_libraries(
            btbh_gpu_scene_views_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_scene_views_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_scene_views_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_scene_views_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_scene_views_smoke COMMAND btbh_gpu_scene_views_smoke)
        set_tests_properties(btbh_gpu_scene_views_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # HDR output (RFC 0017, since 0.17.0), offscreen with BTBH_GPU_HDR_SIMULATE (this PC has no HDR display): the
        # encode (HDR10 PQ and scRGB) against the CPU reference, the highlight gain, peak = paper white giving the SDR
        # picture, the toggle with nothing made after a prewarm, refusals, captures, copies and read-backs.
        add_executable(btbh_gpu_hdr_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_hdr_smoke.c"
        )
        target_include_directories(
            btbh_gpu_hdr_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_hdr_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
        )
        target_link_libraries(
            btbh_gpu_hdr_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_hdr_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_hdr_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_hdr_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_hdr_smoke COMMAND btbh_gpu_hdr_smoke)
        set_tests_properties(btbh_gpu_hdr_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # A lost swapchain surface (0.24.1): test hooks fail an acquire as Android's background does, fail or undo the
        # claim, and refuse HDR; the frame is skipped with OK, the window released and claimed again, the next frames
        # the untouched window's to the byte, SDL's own swapchain (read from its window data) with the present mode,
        # HDR and the images of 3 frames in flight again, minimized and hidden frames skipped without a try and the
        # count started again, a persistent loss an error after 60 frames that tried, SDL_Log's line once; shown
        # windows. Since the SDL 3.4.22 bump: SDL 3.4.6+'s no-image answer to a loss, read as Android does.
        add_executable(btbh_gpu_surface_lost_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_surface_lost_smoke.c"
        )
        target_include_directories(
            btbh_gpu_surface_lost_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_surface_lost_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
        )
        target_link_libraries(
            btbh_gpu_surface_lost_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_surface_lost_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_surface_lost_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_surface_lost_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_surface_lost_smoke COMMAND btbh_gpu_surface_lost_smoke)
        set_tests_properties(btbh_gpu_surface_lost_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # Screen-space distortion (btbh_gpu_window_scene_set_distortion, RFC 0018, since 0.18.0): identity without
        # sources, each source's field and frame against the CPU reference, scene views by the line, FSR 3's reactive
        # mask, the setter's refusals, prewarm and a missing shader; hidden windows.
        add_executable(btbh_gpu_scene_distortion_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_scene_distortion_smoke.c"
        )
        target_include_directories(
            btbh_gpu_scene_distortion_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_scene_distortion_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
        )
        target_link_libraries(
            btbh_gpu_scene_distortion_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_scene_distortion_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_scene_distortion_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_scene_distortion_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_scene_distortion_smoke COMMAND btbh_gpu_scene_distortion_smoke)
        set_tests_properties(btbh_gpu_scene_distortion_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # Distortion sources on the height lift (btbh_gpu_window_scene_set_distortion_lift, RFC 0018 phase 2, since
        # 0.32.0): rings, strips and haze on a slope and a ridge against the CPU's surface, level ground and no lift
        # to the byte, the lifted bounds, scene views, FSR 3's reactive mask, the refusals, prewarm and a missing
        # shader; hidden windows. Its _runs_verify run is below.
        add_executable(btbh_gpu_distortion_lift_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_distortion_lift_smoke.c"
        )
        target_include_directories(
            btbh_gpu_distortion_lift_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_distortion_lift_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
        )
        target_link_libraries(
            btbh_gpu_distortion_lift_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_distortion_lift_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_distortion_lift_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_distortion_lift_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_distortion_lift_smoke COMMAND btbh_gpu_distortion_lift_smoke)
        set_tests_properties(btbh_gpu_distortion_lift_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # Lit volumes (btbh_gpu_window_scene_set_volumes, RFC 0019 phase 1): identity without them, every froxel, column
        # and pixel of the grid against the CPU reference (the global medium, the fields with the blend between writes,
        # the local volumes, the sun, sky, lamps and point lights), the analytic tier, the sun's shadow, scene views, the
        # history, FSR 3's reactive mask, the refusals, the report and fallbacks, prewarm, a missing shader; hidden windows.
        add_executable(btbh_gpu_volumes_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_volumes_smoke.c"
        )
        target_include_directories(
            btbh_gpu_volumes_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_volumes_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
        )
        target_link_libraries(
            btbh_gpu_volumes_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_volumes_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_volumes_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_volumes_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_volumes_smoke COMMAND btbh_gpu_volumes_smoke)
        set_tests_properties(btbh_gpu_volumes_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # The volumes' heightfield anchor (btbh_gpu_window_scene_set_volume_anchor, RFC 0019 phase 2, since 0.29.0): a
        # fog-of-war field over a terrain of two levels, its sight edge on the ground at both against the CPU's
        # projection (ANALYTIC, MEDIUM, two views), every pixel at ANALYTIC against the CPU reference, the plane's
        # frames to the byte (no anchor, the bit without one, an anchor no field takes, a destroyed heightfield), the
        # refusals, the prewarm, a missing variant; and first a ridge in front of a valley over a flat ground, every
        # ANALYTIC pixel and MEDIUM froxel against the CPU, which a broken march fails; hidden windows.
        add_executable(btbh_gpu_volume_anchor_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_volume_anchor_smoke.c"
        )
        target_include_directories(
            btbh_gpu_volume_anchor_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_volume_anchor_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
        )
        target_link_libraries(
            btbh_gpu_volume_anchor_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_volume_anchor_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_volume_anchor_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_volume_anchor_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_volume_anchor_smoke COMMAND btbh_gpu_volume_anchor_smoke)
        set_tests_properties(btbh_gpu_volume_anchor_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # The volumes' churn and anchored slab (btbh_gpu_window_scene_set_volume_churn,
        # BTBH_GPU_SCENE_VOLUME_FIELD_ANCHOR_SLAB, RFC 0029, since 0.32.0): the churn against the C reference per froxel,
        # against 81 translations, over the phase (no pulse, small steps smooth), the CPU's shift search; whole phases
        # and the negative controls to the byte; the slab on a ridge against the smoke's own computation (LOW, MEDIUM),
        # beside a churning field against the reference; ANALYTIC per pixel; BY_HEIGHT over the anchor on a hill's faces;
        # the refusals; the prewarm; a missing variant; hidden windows.
        add_executable(btbh_gpu_volume_churn_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_volume_churn_smoke.c"
        )
        target_include_directories(
            btbh_gpu_volume_churn_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_volume_churn_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
        )
        target_link_libraries(
            btbh_gpu_volume_churn_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_volume_churn_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_volume_churn_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_volume_churn_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_volume_churn_smoke COMMAND btbh_gpu_volume_churn_smoke)
        set_tests_properties(btbh_gpu_volume_churn_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # The fog's asks, phase 1 (RFC 0030, since 0.33.0: BTBH_GPU_SCENE_VOLUMES_ANALYTIC_SLABS,
        # btbh_gpu_window_scene_set_volume_lights, BTBH_GPU_SCENE_VOLUME_CLEARS_SHARE): ANALYTIC's slabs (asked and on
        # the DEVICE fallback) against the smoke's closed form and the reference, their twins to the byte, an IN_VOLUMES
        # quad; an anchored slab searched on the ground; the lamps' share per field and a clearing's share per froxel
        # against the reference (LOW, MEDIUM, churned, the global cap), only the field's lamp light changing; the
        # negative controls to the byte; the refusals; the prewarm (since 0.34.0 also
        # BTBH_GPU_SCENE_VOLUMES_PREWARM_SHARES: the shares twin, each way round, and nothing at ANALYTIC); a missing
        # variant; hidden windows.
        add_executable(btbh_gpu_volume_shares_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_volume_shares_smoke.c"
        )
        target_include_directories(
            btbh_gpu_volume_shares_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_volume_shares_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
        )
        target_link_libraries(
            btbh_gpu_volume_shares_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_volume_shares_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_volume_shares_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_volume_shares_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_volume_shares_smoke COMMAND btbh_gpu_volume_shares_smoke)
        set_tests_properties(btbh_gpu_volume_shares_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # The depth prepass (BTBH_GPU_SCENE_BATCH_FLAGS2_DEPTH_PREPASS, RFC 0016, since 0.20.0): a kit city flagged and not,
        # byte for byte through four post chains, the opaque sort, the ground first and last, FSR 3 and FSR 1, two split
        # views, renders into a target and a target view; exact ties; BTBH_GPU_SCENE_PREPASS=0; the refusals; the reports
        # and telemetry; the prewarms; hidden windows. Again with BTBH_GPU_SCENE_RUNS=verify (the prepass's run key), and
        # with the cost log (its prepass fields).
        add_executable(btbh_gpu_scene_prepass_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_scene_prepass_smoke.c"
        )
        target_include_directories(
            btbh_gpu_scene_prepass_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_scene_prepass_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
                BTBH_GPU_SMOKE_FIXTURE_DIR="${BTBH_RENDERER_ROOT}/Tests/Fixtures"
        )
        target_link_libraries(
            btbh_gpu_scene_prepass_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_scene_prepass_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_scene_prepass_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_scene_prepass_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_scene_prepass_smoke COMMAND btbh_gpu_scene_prepass_smoke)
        set_tests_properties(btbh_gpu_scene_prepass_smoke PROPERTIES SKIP_RETURN_CODE 77)
        add_test(NAME btbh_gpu_scene_prepass_smoke_cost_log COMMAND btbh_gpu_scene_prepass_smoke)
        set_tests_properties(btbh_gpu_scene_prepass_smoke_cost_log PROPERTIES
            SKIP_RETURN_CODE 77
            ENVIRONMENT "BTBH_PREPASS_SMOKE_COST_LOG=1"
        )

        # The cover laid by facing and still ice (btbh_gpu_window_scene_set_cover, BTBH_GPU_SCENE_SURFACE_ICE, RFC 0020,
        # since 0.18.0): identity without them, each pattern and COARSE against the CPU reference, the targets the
        # screen-space passes and the radiance cascades read, SSR, see-through batches, still ice, runs, scene views, a
        # render into a target, prewarm, the refusals and old shaders; hidden windows.
        add_executable(btbh_gpu_scene_cover_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_scene_cover_smoke.c"
        )
        target_include_directories(
            btbh_gpu_scene_cover_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_scene_cover_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
        )
        target_link_libraries(
            btbh_gpu_scene_cover_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_scene_cover_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_scene_cover_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_scene_cover_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_scene_cover_smoke COMMAND btbh_gpu_scene_cover_smoke)
        set_tests_properties(btbh_gpu_scene_cover_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # Half-resolution reflections (RFC 0021, since 0.20.0): identity at zero, the upsample against the full-resolution
        # reference (the gate, a one-pixel line, the contact, silhouettes), the split line, the street's surfaces (wet
        # paving, water, still ice, glass), the SSAO path, odd sizes, renders into targets, FSR 3's still and pan, the
        # prewarm and the missing shaders' refusals; see the file.
        add_executable(btbh_gpu_scene_ssr_half_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_scene_ssr_half_smoke.c"
        )
        target_include_directories(
            btbh_gpu_scene_ssr_half_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_scene_ssr_half_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
        )
        target_link_libraries(
            btbh_gpu_scene_ssr_half_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_scene_ssr_half_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_scene_ssr_half_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_scene_ssr_half_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_scene_ssr_half_smoke COMMAND btbh_gpu_scene_ssr_half_smoke)
        set_tests_properties(btbh_gpu_scene_ssr_half_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # The sun's tent through comparison taps (BTBH_GPU_SCENE_SHADOW_FILTER_TENT_PCF, since 0.23.0): its frames
        # against the tent's by day and night radius, lit and unlit receivers, the filter's refusal, and no new
        # pipeline (prewarms and presents); hidden windows.
        add_executable(btbh_gpu_scene_shadow_pcf_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_scene_shadow_pcf_smoke.c"
        )
        target_include_directories(
            btbh_gpu_scene_shadow_pcf_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_scene_shadow_pcf_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
        )
        target_link_libraries(
            btbh_gpu_scene_shadow_pcf_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_scene_shadow_pcf_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_scene_shadow_pcf_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_scene_shadow_pcf_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_scene_shadow_pcf_smoke COMMAND btbh_gpu_scene_shadow_pcf_smoke)
        set_tests_properties(btbh_gpu_scene_shadow_pcf_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # The lean scene shaders (RFC 0022, since 0.24.0, BTBH_GPU_SCENE_POST_LEAN_SCENE_SHADERS): the kept features and
        # the body shadows against the full shaders, the degraded batches,
        # the pipelines (prewarms, folders without the full or the lean files, the lazy creation log), a window's
        # present against a render into a target, the cascades' refusal and the debug switch; hidden windows. Its
        # _cost_log run (BTBH_LEAN_SMOKE_COST_LOG=1) checks the cost log's tier=lean alone, FSR 3's lean frames among
        # them; its _runs_verify run is below.
        add_executable(btbh_gpu_scene_lean_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_scene_lean_smoke.c"
        )
        target_include_directories(
            btbh_gpu_scene_lean_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_scene_lean_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
                BTBH_GPU_SMOKE_FIXTURE_DIR="${BTBH_RENDERER_ROOT}/Tests/Fixtures"
        )
        target_link_libraries(
            btbh_gpu_scene_lean_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_scene_lean_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_scene_lean_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_scene_lean_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_scene_lean_smoke COMMAND btbh_gpu_scene_lean_smoke)
        set_tests_properties(btbh_gpu_scene_lean_smoke PROPERTIES SKIP_RETURN_CODE 77)
        add_test(NAME btbh_gpu_scene_lean_smoke_cost_log COMMAND btbh_gpu_scene_lean_smoke)
        set_tests_properties(btbh_gpu_scene_lean_smoke_cost_log PROPERTIES
            SKIP_RETURN_CODE 77
            ENVIRONMENT "BTBH_LEAN_SMOKE_COST_LOG=1"
        )

        # The phone mid tier (RFC 0032, since 0.36.0): the lean files' lamp twins (BTBH_GPU_SCENE_POST_LEAN_LAMPS)
        # against the full shaders at night, the bit where it can't act, the caps and their line, the lens's glow, the
        # kaiju's spot shadow into every colour target (production_model_lean_spot_targets.frag) with HBAO and SSAO and
        # its targets, the _fade twins, the prewarms, a missing twin, the refusals, the debug switches and the cost
        # log's lamps=lean; hidden windows. Its _runs_verify run is below.
        add_executable(btbh_gpu_scene_mid_tier_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_scene_mid_tier_smoke.c"
        )
        target_include_directories(
            btbh_gpu_scene_mid_tier_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_scene_mid_tier_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
                BTBH_GPU_SMOKE_FIXTURE_DIR="${BTBH_RENDERER_ROOT}/Tests/Fixtures"
        )
        target_link_libraries(
            btbh_gpu_scene_mid_tier_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_scene_mid_tier_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_scene_mid_tier_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_scene_mid_tier_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_scene_mid_tier_smoke COMMAND btbh_gpu_scene_mid_tier_smoke)
        set_tests_properties(btbh_gpu_scene_mid_tier_smoke PROPERTIES SKIP_RETURN_CODE 77)
        add_test(NAME btbh_gpu_scene_mid_tier_smoke_cost_log COMMAND btbh_gpu_scene_mid_tier_smoke)
        set_tests_properties(btbh_gpu_scene_mid_tier_smoke_cost_log PROPERTIES
            SKIP_RETURN_CODE 77
            ENVIRONMENT "BTBH_MID_TIER_SMOKE_COST_LOG=1"
        )

        # The lean look (RFC 0022 phase 2, since 0.25.0): the surface detail's bake (once a device, shared by every
        # runtime, its line once a process, a lean prewarm's, none without the bit, a missing bake shader, a stale lean
        # file), and in each lean file the L2 ambient, the L1 reflection, the wetness and the bake up close against the
        # full shaders; in _lean_spot the means over large surfaces, the shimmer, the paving's blocks (seams, whole
        # slabs, the tile's period) and the ambient share; hidden windows.
        add_executable(btbh_gpu_scene_lean_look_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_scene_lean_look_smoke.c"
        )
        target_include_directories(
            btbh_gpu_scene_lean_look_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_scene_lean_look_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
        )
        target_link_libraries(
            btbh_gpu_scene_lean_look_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_scene_lean_look_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_scene_lean_look_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_scene_lean_look_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_scene_lean_look_smoke COMMAND btbh_gpu_scene_lean_look_smoke)
        set_tests_properties(btbh_gpu_scene_lean_look_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # The lean surface detail baked when the host says (RFC 0031 phase 1, since 0.34.0):
        # btbh_gpu_device_bake_lean_detail, BTBH_GPU_DEVICE_LEAN_DETAIL_EXPLICIT's refusals of the nine lean calls
        # (nothing left behind: the window, its targets and the device byte for byte, one log line a device), each
        # refused, baked and retried beside a twin without the flag (the frames to the byte), the array against an
        # implicit bake's, the device's hold (a tier switch, every window closed), and the call's refusals; hidden
        # windows.
        add_executable(btbh_gpu_lean_detail_bake_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_lean_detail_bake_smoke.c"
        )
        target_include_directories(
            btbh_gpu_lean_detail_bake_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_lean_detail_bake_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
        )
        target_link_libraries(
            btbh_gpu_lean_detail_bake_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_lean_detail_bake_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_lean_detail_bake_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_lean_detail_bake_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_lean_detail_bake_smoke COMMAND btbh_gpu_lean_detail_bake_smoke)
        set_tests_properties(btbh_gpu_lean_detail_bake_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # The phone TAAU (since 0.27.0, BTBH_GPU_SCENE_UPSCALE_TAAU_PHONE) in its four variants (the silhouette pass or
        # the boxes; the largest moving body or all): its prewarm makes exactly its resources and its frames nothing,
        # the CPU's pick of the draws moving of their own (a moving box, a skinned quad; a two-part body against a
        # crowd, movers off the screen and behind the camera), a box clipped at the near plane, a dropped frame's
        # history, the lean frame's _lean_spot, the fallbacks to LINEAR and the refused bit (into targets too), the
        # frames byte for byte in two windows, a still scene's convergence and a striped moving body kept solid; hidden
        # windows. Its _cost_log run (BTBH_TAAU_SMOKE_COST_LOG=1) checks the cost log's tier=lean and the taau steps
        # each variant runs.
        add_executable(btbh_gpu_scene_taau_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_scene_taau_smoke.c"
        )
        target_include_directories(
            btbh_gpu_scene_taau_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_scene_taau_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
                BTBH_GPU_SMOKE_FIXTURE_DIR="${BTBH_RENDERER_ROOT}/Tests/Fixtures"
        )
        target_link_libraries(
            btbh_gpu_scene_taau_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_scene_taau_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_scene_taau_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_scene_taau_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_scene_taau_smoke COMMAND btbh_gpu_scene_taau_smoke)
        set_tests_properties(btbh_gpu_scene_taau_smoke PROPERTIES SKIP_RETURN_CODE 77)
        add_test(NAME btbh_gpu_scene_taau_smoke_cost_log COMMAND btbh_gpu_scene_taau_smoke)
        set_tests_properties(btbh_gpu_scene_taau_smoke_cost_log PROPERTIES
            SKIP_RETURN_CODE 77
            ENVIRONMENT "BTBH_TAAU_SMOKE_COST_LOG=1"
        )

        # The soft fade on the fast unlit shader (since 0.27.1, BTBH_GPU_SCENE_BATCH_FLAGS2_SOFT_FADE): a card standing
        # through a floor, flagged and not, read back against the CPU's fade with each blend (also at half alpha), lifted
        # and skinned, against the lit particle's curve (flat and bent), where the bit does nothing (to the byte), with
        # fog and volumes, in two views, under FSR 3 and the phone TAAU, prewarmed, without its files (nothing made, no
        # distance pass), and in runs (hidden windows).
        add_executable(btbh_gpu_scene_soft_fade_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_scene_soft_fade_smoke.c"
        )
        target_include_directories(
            btbh_gpu_scene_soft_fade_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_scene_soft_fade_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
                BTBH_GPU_SMOKE_FIXTURE_DIR="${BTBH_RENDERER_ROOT}/Tests/Fixtures"
        )
        target_link_libraries(
            btbh_gpu_scene_soft_fade_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_scene_soft_fade_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_scene_soft_fade_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_scene_soft_fade_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_scene_soft_fade_smoke COMMAND btbh_gpu_scene_soft_fade_smoke)
        set_tests_properties(btbh_gpu_scene_soft_fade_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # The glTF winding (since 0.28.0, the loader reverses a glTF's triangles): Tests/Fixtures/winding-cube*.gltf
        # (indexed, index-less, under a mirroring node, skinned) under a sun against the same cube as a custom mesh
        # wound clockwise, culled back, none and front, under each sun shadow filter, and the loaded meshes' indices
        # (a hidden window; BTBH_WINDING_SMOKE_DUMP=<dir> writes the pictures). Since 0.30.0 also glTF's flat normals
        # for a primitive without NORMAL: Tests/Fixtures/flat-cube*.gltf against their twins with normals given, their
        # vertices read back from the GPU; the primitives with NORMAL hashed against 0.28.0's loader; a small mirroring
        # node, a transform that isn't its own inverse transpose, a posed palette, a normal map along the uvs and the
        # corner limit.
        add_executable(btbh_gpu_gltf_winding_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_gltf_winding_smoke.c"
        )
        target_include_directories(
            btbh_gpu_gltf_winding_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_gltf_winding_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
                BTBH_GPU_SMOKE_FIXTURE_DIR="${BTBH_RENDERER_ROOT}/Tests/Fixtures"
        )
        target_link_libraries(
            btbh_gpu_gltf_winding_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_gltf_winding_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_gltf_winding_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_gltf_winding_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_gltf_winding_smoke COMMAND btbh_gpu_gltf_winding_smoke)
        set_tests_properties(btbh_gpu_gltf_winding_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # The FX card (RFC 0026, since 0.28.0, BTBH_GPU_SCENE_SURFACE_FX_CARD) and its lean cut
        # (BTBH_GPU_SCENE_POST_LEAN_FX_CARDS): a card filling an orthographic render, read back against the CPU's
        # reference (the ramp, the blends, erosion and its band, the flipbook, the scroll, custom w, the polar mapping),
        # against the white fast unlit card (every blend, the soft fade, lifted and skinned, the volumes, two views, the
        # cascades, FSR 3), the lean cut, its refusals, prewarmed, without its files, and in runs (hidden windows).
        add_executable(btbh_gpu_scene_fx_card_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_scene_fx_card_smoke.c"
        )
        target_include_directories(
            btbh_gpu_scene_fx_card_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_scene_fx_card_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
                BTBH_GPU_SMOKE_FIXTURE_DIR="${BTBH_RENDERER_ROOT}/Tests/Fixtures"
        )
        target_link_libraries(
            btbh_gpu_scene_fx_card_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_scene_fx_card_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_scene_fx_card_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_scene_fx_card_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_scene_fx_card_smoke COMMAND btbh_gpu_scene_fx_card_smoke)
        set_tests_properties(btbh_gpu_scene_fx_card_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # Effect volumes (RFC 0038, since 0.47.0, BTBH_GPU_SCENE_SURFACE_EFFECT_VOLUME): the budget's rules and a batch's
        # refusals, then on the GPU a close inferno at half resolution against full, skipped and off the screen (the frame
        # without it to the byte), one batch's instances at full, half and skipped, the light floor at night, a present's
        # refusal, two views (present_views) and FSR 3 (hidden windows). With a folder, the shots and the bench
        # (btbh_gpu_effect_volume_smoke <folder> [shots|bench|all]).
        add_executable(btbh_gpu_effect_volume_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_effect_volume_smoke.c"
        )
        target_include_directories(
            btbh_gpu_effect_volume_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_effect_volume_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
        )
        target_link_libraries(
            btbh_gpu_effect_volume_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_effect_volume_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_effect_volume_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_effect_volume_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_effect_volume_smoke COMMAND btbh_gpu_effect_volume_smoke)
        set_tests_properties(btbh_gpu_effect_volume_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # The dithered height fade (RFC 0028, since 0.31.0, BTBH_GPU_SCENE_BATCH_FLAGS2_HEIGHT_FADE): a faded tower over a
        # contrasting red box and ground, drawn through the prepass and through the _fade files and read back against
        # the C copy (the cut height, the band's ramp, the least opacity, F 0 and A 1 to the byte, what lies below H and
        # behind a cut pixel, the shadows, the two paths alike), every file a frame can pick (shadows, cascades, cover,
        # lean), the refusals, the prewarm, a folder without the fade files, a negative control, and in runs (hidden
        # windows); since 0.35.0 the window's pattern (btbh_gpu_window_scene_set_height_fade_pattern: TEMPORAL's noise
        # under FSR 3 and the phone TAAU alone, the count through present_views and renders into targets, the overrides,
        # the refusals, the prewarm).
        add_executable(btbh_gpu_height_fade_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_height_fade_smoke.c"
        )
        target_include_directories(
            btbh_gpu_height_fade_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_height_fade_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
        )
        target_link_libraries(
            btbh_gpu_height_fade_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_height_fade_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_height_fade_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_height_fade_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_height_fade_smoke COMMAND btbh_gpu_height_fade_smoke)
        set_tests_properties(btbh_gpu_height_fade_smoke PROPERTIES SKIP_RETURN_CODE 77)
        add_test(NAME btbh_gpu_height_fade_smoke_cost_log COMMAND btbh_gpu_height_fade_smoke)
        set_tests_properties(btbh_gpu_height_fade_smoke_cost_log PROPERTIES
            SKIP_RETURN_CODE 77
            ENVIRONMENT "BTBH_HEIGHT_FADE_SMOKE_COST_LOG=1"
        )

        # btbh_gpu_window_font_load_ex (RFC 0004 A): its checks, and a line of text at 10, 12 and
        # 16 px with and without it, read back into PNGs (font-smoke/ in the build directory).
        add_executable(btbh_gpu_font_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_font_smoke.c"
        )
        target_include_directories(
            btbh_gpu_font_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_font_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
                BTBH_GPU_FONT_SMOKE_FONT="${BTBH_RENDERER_ROOT}/Tests/Fixtures/TitilliumWeb-SemiBold.ttf"
                BTBH_GPU_FONT_SMOKE_OUTPUT_DIR="${CMAKE_CURRENT_BINARY_DIR}/font-smoke"
        )
        target_link_libraries(
            btbh_gpu_font_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        add_dependencies(btbh_gpu_font_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_font_smoke COMMAND btbh_gpu_font_smoke)
        set_tests_properties(btbh_gpu_font_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # RFC 0007: an SDF terrain's crater patch over a dug ground, rendered into a target (a hidden window).
        add_executable(btbh_gpu_sdf_terrain_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_sdf_terrain_smoke.c"
        )
        target_include_directories(
            btbh_gpu_sdf_terrain_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_sdf_terrain_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
                BTBH_GPU_SMOKE_FIXTURE_DIR="${BTBH_RENDERER_ROOT}/Tests/Fixtures"
        )
        target_link_libraries(
            btbh_gpu_sdf_terrain_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        add_dependencies(btbh_gpu_sdf_terrain_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_sdf_terrain_smoke COMMAND btbh_gpu_sdf_terrain_smoke)
        set_tests_properties(btbh_gpu_sdf_terrain_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # RFC 0008: the world detail, rendered into targets and read back (hidden windows).
        add_executable(btbh_gpu_world_detail_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_world_detail_smoke.c"
        )
        target_include_directories(
            btbh_gpu_world_detail_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_world_detail_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
                BTBH_GPU_SMOKE_FIXTURE_DIR="${BTBH_RENDERER_ROOT}/Tests/Fixtures"
        )
        target_link_libraries(
            btbh_gpu_world_detail_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        add_dependencies(btbh_gpu_world_detail_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_world_detail_smoke COMMAND btbh_gpu_world_detail_smoke)
        set_tests_properties(btbh_gpu_world_detail_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # 0.9.0's flags (BTBH_GPU_SCENE_BATCH_NO_RC_SOURCE, BTBHGPUScenePost.flags), rendered into targets and read
        # back (hidden windows). BTBH_SMOKE_BENCH=1|ssr|hbao times them.
        add_executable(btbh_gpu_scene_flags_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_scene_flags_smoke.c"
        )
        target_include_directories(
            btbh_gpu_scene_flags_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_scene_flags_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
                BTBH_GPU_SMOKE_FIXTURE_DIR="${BTBH_RENDERER_ROOT}/Tests/Fixtures"
        )
        target_link_libraries(
            btbh_gpu_scene_flags_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_scene_flags_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_scene_flags_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_scene_flags_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_scene_flags_smoke COMMAND btbh_gpu_scene_flags_smoke)
        set_tests_properties(btbh_gpu_scene_flags_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # btbh_gpu_window_scene_prewarm (0.7.0): a prewarmed window's frames make no pipelines and match a cold
        # window's byte for byte (hidden windows). BTBH_SMOKE_BENCH=cold|prewarm times one sequence at 1080p.
        add_executable(btbh_gpu_scene_prewarm_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_scene_prewarm_smoke.c"
        )
        target_include_directories(
            btbh_gpu_scene_prewarm_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_scene_prewarm_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
                BTBH_GPU_SMOKE_FIXTURE_DIR="${BTBH_RENDERER_ROOT}/Tests/Fixtures"
        )
        target_link_libraries(
            btbh_gpu_scene_prewarm_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_scene_prewarm_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_scene_prewarm_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_scene_prewarm_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_scene_prewarm_smoke COMMAND btbh_gpu_scene_prewarm_smoke)
        set_tests_properties(btbh_gpu_scene_prewarm_smoke PROPERTIES SKIP_RETURN_CODE 77)
        # btbh_gpu_window_scene_prewarm_frame_copies (0.41.0): with two frames in flight (a fence each, as a swapchain
        # throttles them) a window without the copies names SDL's copies in the frames after its first, one with them
        # names none (BTBH_GPU_LOG_LOADS=2's lines, with patches/sdl-vk-pipeline-cache.patch's counters; n/a without).
        add_test(NAME btbh_gpu_scene_frame_copies_smoke COMMAND btbh_gpu_scene_prewarm_smoke)
        set_tests_properties(btbh_gpu_scene_frame_copies_smoke PROPERTIES
            SKIP_RETURN_CODE 77
            ENVIRONMENT "BTBH_SMOKE_BENCH=inflight-copies"
        )

        # The lazy creation log and the upload staging budget (0.11.0): what cold frames make is logged, prewarmed
        # frames log nothing a prewarm covers, frames are the same with the log and the budget or without, and every
        # upload path delivers its pixels through the staging pool (hidden windows).
        add_executable(btbh_gpu_lazy_creation_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_lazy_creation_smoke.c"
        )
        target_include_directories(
            btbh_gpu_lazy_creation_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_lazy_creation_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
                BTBH_GPU_SMOKE_FIXTURE_DIR="${BTBH_RENDERER_ROOT}/Tests/Fixtures"
        )
        target_link_libraries(
            btbh_gpu_lazy_creation_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_lazy_creation_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_lazy_creation_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_lazy_creation_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_lazy_creation_smoke COMMAND btbh_gpu_lazy_creation_smoke)
        set_tests_properties(btbh_gpu_lazy_creation_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # The Vulkan pipeline cache (0.27.0, BTBHGPUDeviceOptions): every build checks the calls without a cache (no
        # file, BTBH_GPU_PIPELINE_CACHE=0, a path too long, a file in use); with an SDL built with
        # patches/sdl-vk-pipeline-cache.patch (BTBH_SDL_PATCH_PIPELINE_CACHE=ON) also cold, warm, unchanged, the
        # explicit and the shutdown's saves, 13 refused files, failing saves, a torn .tmp and the environment's file,
        # on Round 10's v2-like title prewarm; unpatched or on Metal that part is skipped. Hidden windows.
        # BTBH_CACHE_SMOKE_MODE=bench times one prewarm.
        add_executable(btbh_gpu_pipeline_cache_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_pipeline_cache_smoke.c"
        )
        target_include_directories(
            btbh_gpu_pipeline_cache_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_pipeline_cache_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
                BTBH_GPU_SMOKE_FIXTURE_DIR="${BTBH_RENDERER_ROOT}/Tests/Fixtures"
        )
        target_link_libraries(
            btbh_gpu_pipeline_cache_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_pipeline_cache_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_pipeline_cache_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_pipeline_cache_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_pipeline_cache_smoke COMMAND btbh_gpu_pipeline_cache_smoke)
        set_tests_properties(btbh_gpu_pipeline_cache_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # RFC 0011 phase 1 (0.10.0): custom meshes in the shared geometry buffers and same-material runs draw byte
        # for byte as before, through every pass that encodes batches; the shared meshes' refusals and lifetime
        # (hidden windows).
        add_executable(btbh_gpu_scene_runs_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_scene_runs_smoke.c"
        )
        target_include_directories(
            btbh_gpu_scene_runs_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_scene_runs_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
                BTBH_GPU_SMOKE_FIXTURE_DIR="${BTBH_RENDERER_ROOT}/Tests/Fixtures"
        )
        target_link_libraries(
            btbh_gpu_scene_runs_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_scene_runs_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_scene_runs_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_scene_runs_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_scene_runs_smoke COMMAND btbh_gpu_scene_runs_smoke)
        set_tests_properties(btbh_gpu_scene_runs_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # RFC 0010 (0.10.0): radiance-cascade sources with a top (source_tops, top_above): a street of a two-storey
        # and a one-storey house round a lamp head and emitters, at Low and High; byte for byte as before with the
        # switch off (hidden windows).
        add_executable(btbh_gpu_rc_tops_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_rc_tops_smoke.c"
        )
        target_include_directories(
            btbh_gpu_rc_tops_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_rc_tops_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
        )
        target_link_libraries(
            btbh_gpu_rc_tops_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_rc_tops_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_rc_tops_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_rc_tops_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_rc_tops_smoke COMMAND btbh_gpu_rc_tops_smoke)
        set_tests_properties(btbh_gpu_rc_tops_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # RFC 0039 (0.48.0): the cascades' two fresh fans change no byte, partly opaque media dim as they should; also
        # each cascade pass's GPU time (bench).
        add_executable(btbh_gpu_rc_media_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_rc_media_smoke.c"
        )
        target_include_directories(
            btbh_gpu_rc_media_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_rc_media_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
        )
        target_link_libraries(
            btbh_gpu_rc_media_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_rc_media_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_rc_media_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_rc_media_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_rc_media_smoke COMMAND btbh_gpu_rc_media_smoke)
        set_tests_properties(btbh_gpu_rc_media_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # 0.49.1: FSR 3 behind a moving body against the same moment held still; also each scene's error with a set of
        # shaders (measure).
        add_executable(btbh_gpu_fsr3_motion_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_fsr3_motion_smoke.c"
        )
        target_include_directories(
            btbh_gpu_fsr3_motion_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_fsr3_motion_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
        )
        target_link_libraries(
            btbh_gpu_fsr3_motion_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_fsr3_motion_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_fsr3_motion_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_fsr3_motion_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_fsr3_motion_smoke COMMAND btbh_gpu_fsr3_motion_smoke)
        set_tests_properties(btbh_gpu_fsr3_motion_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # RFC 0012 (0.11.0): lifted batches against meshes lifted on the CPU, through every pass that draws them; the
        # lift with a world-detail table; the refusals; prewarm; and the queued custom-mesh updates (hidden windows).
        # RFC 0013 (0.11.0): lit particles against CPU references (the sun with its shadow, the wrap, the transmission,
        # the point lights, the fill, the spot and the lamps, the fog's make-up, the cascades, the fades), the UV rect on
        # every static vertex shader's path, the refusals, prewarm and old shaders (hidden windows).
        # RFC 0035 (0.43.0): the water flow map: frames without a flow, and with one that moves nothing (a 0, or speed
        # 0), byte for byte as before (and as 0.42.0's shaders with BTBH_WATER_FLOW_BASELINE_SHADER_DIR); a nearly still
        # flow, a moving one against the uv offset moved as far, the half period, the resets, a split map, foam; lean
        # frames ignoring the flow; the refusals; the _flow twins' prewarm and a copy of the shaders without them;
        # BTBH_SMOKE_BENCH=flow, its cost (hidden windows).
        # RFC 0036 phase 1 (0.44.0): the cel look: off byte for byte as before (and as 0.43.0's shaders with
        # BTBH_CEL_BASELINE_SHADER_DIR); the bands on a lit sphere, one highlight disc; the exclusions and NO_CEL byte
        # for byte as off; lean frames ignoring the shading; the posterize's levels, the vibrance keeping grey, the AO
        # steps; the tone fields refused off PBR Neutral; the prewarm's two sets, and (decision 23, 0.45.0) a twin only
        # for a batch the look shades; BTBH_SMOKE_BENCH=cel, its cost (hidden windows).
        foreach(_lift_smoke btbh_gpu_height_lift_smoke btbh_gpu_mesh_queue_smoke btbh_gpu_lit_particle_smoke
                btbh_gpu_water_flow_smoke btbh_gpu_scene_cel_look_smoke)
            add_executable(${_lift_smoke}
                "${BTBH_RENDERER_ROOT}/Tests/${_lift_smoke}.c"
            )
            target_include_directories(
                ${_lift_smoke}
                PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
            )
            target_compile_definitions(${_lift_smoke}
                PRIVATE
                    SDL_MAIN_HANDLED
                    BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
                    BTBH_GPU_SMOKE_FIXTURE_DIR="${BTBH_RENDERER_ROOT}/Tests/Fixtures"
            )
            target_link_libraries(
                ${_lift_smoke}
                PRIVATE
                    btbh_gpu
                    SDL3::SDL3-static
            )
            if(MSVC)
                target_compile_options(${_lift_smoke} PRIVATE /W4 /WX)
            else()
                target_compile_options(${_lift_smoke} PRIVATE
                    -Wall -Wextra -Wpedantic -Werror
                )
            endif()
            add_dependencies(${_lift_smoke} btbh_gpu_shaders)
            add_test(NAME ${_lift_smoke} COMMAND ${_lift_smoke})
            set_tests_properties(${_lift_smoke} PROPERTIES SKIP_RETURN_CODE 77)
        endforeach()

        # RFC 0034 phase 1 (0.40.0): the geometry arenas reuse freed ranges (no block opened, the stats), the retire rule
        # (a range freed while a frame waits for its canvas stays out of use until the frame is submitted: the pending
        # frame captured byte for byte), the floor and the reserve, a prepared model's bytes; a texture update in the
        # upload batch with its mips against a fresh create and a plain update, every level; the load log's texture
        # lines, blocks_opened and SDL's allocations (patches/sdl-vk-pipeline-cache.patch's counters, or n/a). Hidden
        # windows.
        add_executable(btbh_gpu_geometry_reuse_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_geometry_reuse_smoke.c"
        )
        target_include_directories(
            btbh_gpu_geometry_reuse_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_geometry_reuse_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
                BTBH_GPU_SMOKE_FIXTURE_DIR="${BTBH_RENDERER_ROOT}/Tests/Fixtures"
        )
        target_link_libraries(
            btbh_gpu_geometry_reuse_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_geometry_reuse_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_geometry_reuse_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_geometry_reuse_smoke btbh_gpu_shaders)
        add_test(NAME btbh_gpu_geometry_reuse_smoke COMMAND btbh_gpu_geometry_reuse_smoke)
        set_tests_properties(btbh_gpu_geometry_reuse_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # 0.41.0's load-screen reserves (btbh_gpu_window_staging_reserve, _stats; the named allocations at
        # BTBH_GPU_LOG_LOADS=2; SDL's per-thread memory counters; call=font) and 0.42.0's staging trim
        # (btbh_gpu_window_staging_trim, dropped_unpresented_bytes: it shows a window to present frames).
        add_executable(btbh_gpu_load_reserves_smoke
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_load_reserves_smoke.c"
        )
        target_include_directories(
            btbh_gpu_load_reserves_smoke
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_load_reserves_smoke
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_FIXTURE_DIR="${BTBH_RENDERER_ROOT}/Tests/Fixtures"
        )
        target_link_libraries(
            btbh_gpu_load_reserves_smoke
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_load_reserves_smoke PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_load_reserves_smoke PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_test(NAME btbh_gpu_load_reserves_smoke COMMAND btbh_gpu_load_reserves_smoke)
        set_tests_properties(btbh_gpu_load_reserves_smoke PROPERTIES SKIP_RETURN_CODE 77)

        # BTBH_GPU_SCENE_RUNS=verify (0.13.0): the smokes whose scenes have same-material runs (RFC 0011), again in the
        # debug mode, where every draw that continues a run rebuilds what it would push and bind without the run and
        # compares it with what the pass holds. The core logs a mismatch, which fails the test; the runs and flags
        # smokes also read the window's counts at their end and fail on a mismatch or on nothing checked
        # (Tests/btbh_gpu_smoke_runs_verify.h). The runs smoke's waterfront has runs of every kind of batch added since
        # 0.10.0 (lifted, light factor, UV rect, flags2, lit particles); the others add tables, dig masks, the
        # cascades' sources with tops, queued mesh updates and the lazy creation log's scenes, and (0.14.0) the lit
        # particle smoke runs of lit particles with RFC 0013 phase 2's particle shadow, interleaved with unflagged ones,
        # and (0.18.0) the cover smoke runs of covered batches, and (0.20.0) the prepass smoke the depth prepass's runs,
        # and (0.27.1) the soft fade smoke runs of flagged cards beside an unflagged one, and (0.28.0) the FX card smoke
        # runs of FX cards, and (0.31.0) the height fade smoke runs of faded towers beside unfaded ones (the prepass's
        # fade block among them), and (0.32.0) the distortion lift smoke a run of two lifted ground tiles, and (0.36.0)
        # the mid tier smoke runs of lean batches drawn with the lamp twins and the spot targets' file.
        # (The height lift and prewarm smokes draw no run.)
        foreach(_verify_smoke
            btbh_gpu_scene_runs_smoke
            btbh_gpu_scene_flags_smoke
            btbh_gpu_world_detail_smoke
            btbh_gpu_rc_tops_smoke
            btbh_gpu_sdf_terrain_smoke
            btbh_gpu_mesh_queue_smoke
            btbh_gpu_scene_target_smoke
            btbh_gpu_lazy_creation_smoke
            btbh_gpu_lit_particle_smoke
            btbh_gpu_scene_cover_smoke
            btbh_gpu_scene_prepass_smoke
            btbh_gpu_scene_lean_smoke
            btbh_gpu_scene_soft_fade_smoke
            btbh_gpu_scene_fx_card_smoke
            btbh_gpu_height_fade_smoke
            btbh_gpu_distortion_lift_smoke
            btbh_gpu_scene_mid_tier_smoke
        )
            add_test(NAME ${_verify_smoke}_runs_verify COMMAND ${_verify_smoke})
            set_tests_properties(${_verify_smoke}_runs_verify PROPERTIES
                SKIP_RETURN_CODE 77
                ENVIRONMENT "BTBH_GPU_SCENE_RUNS=verify"
                FAIL_REGULAR_EXPRESSION "BTBH_GPU_SCENE_RUNS=verify: mismatch;found [1-9][0-9]* mismatches"
            )
        endforeach()

        # A measurement, not a test: a frame like Be The Bullet Hell v2's city (RFC 0009's follow-up); see the file
        # and tools/frame_bench_summary.py.
        add_executable(btbh_gpu_frame_bench
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_frame_bench.c"
        )
        target_compile_definitions(btbh_gpu_frame_bench
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
                # RFC 0021 (0.20.0): BTBH_FRAME_BENCH_DUMP's read-back, through the core's internal header.
                BTBH_FRAME_BENCH_INTERNAL=1
        )
        target_include_directories(btbh_gpu_frame_bench PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu")
        target_link_libraries(
            btbh_gpu_frame_bench
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_frame_bench PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_frame_bench PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_frame_bench btbh_gpu_shaders)

        # A measurement, not a test (0.11.0): the first frames of a new stage at v2's Deck preset, timed with the lazy
        # creation log; see the file.
        add_executable(btbh_gpu_stage_bench
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_stage_bench.c"
        )
        target_include_directories(
            btbh_gpu_stage_bench
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_stage_bench
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
                BTBH_GPU_SMOKE_FIXTURE_DIR="${BTBH_RENDERER_ROOT}/Tests/Fixtures"
        )
        target_link_libraries(
            btbh_gpu_stage_bench
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_stage_bench PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_stage_bench PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_stage_bench btbh_gpu_shaders)

        # A measurement, not a test (0.15.0): a target view's rect and kept runtime on a 4K render to a target (Be The
        # Bullet Hell v2's second co-op view); see the file.
        add_executable(btbh_gpu_target_view_bench
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_target_view_bench.c"
        )
        target_include_directories(
            btbh_gpu_target_view_bench
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_target_view_bench
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
        )
        target_link_libraries(
            btbh_gpu_target_view_bench
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_target_view_bench PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_target_view_bench PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_target_view_bench btbh_gpu_shaders)

        # A measurement, not a test (0.16.0, RFC 0014): scene views at 4K against one view and against 0.15.0's way of
        # drawing a split (a present and a target view, composed); see the file.
        add_executable(btbh_gpu_scene_views_bench
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_scene_views_bench.c"
        )
        target_include_directories(
            btbh_gpu_scene_views_bench
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_scene_views_bench
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
        )
        target_link_libraries(
            btbh_gpu_scene_views_bench
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_scene_views_bench PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_scene_views_bench PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_scene_views_bench btbh_gpu_shaders)

        # A measurement, not a test (0.19.0, RFC 0019): lit volumes' cost a frame at a quality, one view and split; see
        # the file.
        add_executable(btbh_gpu_volumes_bench
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_volumes_bench.c"
        )
        target_include_directories(
            btbh_gpu_volumes_bench
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_volumes_bench
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
        )
        target_link_libraries(
            btbh_gpu_volumes_bench
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_volumes_bench PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_volumes_bench PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_volumes_bench btbh_gpu_shaders)

        # A measurement, not a test (0.16.0): the bone palettes' CPU for an army of skinned bodies (Be The Bullet Hell
        # v2's enemies); see the file.
        add_executable(btbh_gpu_bone_bench
            "${BTBH_RENDERER_ROOT}/Tests/btbh_gpu_bone_bench.c"
        )
        target_include_directories(
            btbh_gpu_bone_bench
            PRIVATE "${BTBH_RENDERER_ROOT}/src/gpu"
        )
        target_compile_definitions(btbh_gpu_bone_bench
            PRIVATE
                SDL_MAIN_HANDLED
                BTBH_GPU_SMOKE_SHADER_DIR="${BTBH_GPU_SHADER_OUTPUT_DIR}"
                BTBH_GPU_SMOKE_FIXTURE_DIR="${BTBH_RENDERER_ROOT}/Tests/Fixtures"
        )
        target_link_libraries(
            btbh_gpu_bone_bench
            PRIVATE
                btbh_gpu
                SDL3::SDL3-static
        )
        if(MSVC)
            target_compile_options(btbh_gpu_bone_bench PRIVATE /W4 /WX)
        else()
            target_compile_options(btbh_gpu_bone_bench PRIVATE
                -Wall -Wextra -Wpedantic -Werror
            )
        endif()
        add_dependencies(btbh_gpu_bone_bench btbh_gpu_shaders)

        # The tests check with assert(): keep it in optimised builds, where NDEBUG would
        # compile every check away.
        get_property(_btbh_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
        foreach(_btbh_target IN LISTS _btbh_targets)
            if(_btbh_target MATCHES "^btbh_gpu_.*(_test|_smoke)$")
                target_compile_options(${_btbh_target} PRIVATE -UNDEBUG)
            endif()
        endforeach()
    endif()
endif()
