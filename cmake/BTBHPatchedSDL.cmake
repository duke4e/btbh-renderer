# BTBHPatchedSDL.cmake (since 0.27.0): a patched copy of SDL's source tree for -DBTBH_SDL_PATCH_PIPELINE_CACHE=ON.
#
# btbh_patched_sdl_copy(<SDL tree> <patch> <copy folder> <out variable>) exports <SDL tree>'s HEAD (git archive, line
# endings as committed: core.autocrlf off) into <copy folder>, makes the copy a git repository of its own (so git
# apply's paths start at its root even inside another work tree), applies <patch> with git apply (after git apply
# --check), and writes a stamp: the patch's SHA-256 and the SDL tree's commit. A later configure with the same stamp
# keeps the copy as it is; another patch or another SDL commit makes it again. <SDL tree> must be a git work tree (the
# external/SDL submodule); its uncommitted changes are not in the copy. The tree itself is never written to.
# Sets <out variable> to the copy's folder. A patch that doesn't apply stops the configure.

function(btbh_patched_sdl_copy sdl_tree patch copy out_variable)
    find_package(Git QUIET)
    if(NOT GIT_FOUND)
        message(FATAL_ERROR "BTBH_SDL_PATCH_PIPELINE_CACHE: git is needed to make the patched copy of SDL")
    endif()
    if(NOT EXISTS "${patch}")
        message(FATAL_ERROR "BTBH_SDL_PATCH_PIPELINE_CACHE: no patch at ${patch}")
    endif()
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" -C "${sdl_tree}" rev-parse HEAD
        RESULT_VARIABLE result
        OUTPUT_VARIABLE sdl_commit
        ERROR_VARIABLE error
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "BTBH_SDL_PATCH_PIPELINE_CACHE: ${sdl_tree} is not a git work tree: ${error}")
    endif()
    file(SHA256 "${patch}" patch_hash)
    set(stamp "${patch_hash}-${sdl_commit}")
    set(stamp_file "${copy}/.btbh-patch-stamp")
    set(old_stamp "")
    if(EXISTS "${stamp_file}")
        file(STRINGS "${stamp_file}" old_stamp LIMIT_COUNT 1)
    endif()
    # (A new patch reconfigures: CMake reads the patch again and the stamp tells.)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${patch}")
    if(NOT old_stamp STREQUAL stamp)
        message(STATUS "BTBH_SDL_PATCH_PIPELINE_CACHE: making ${copy} (SDL ${sdl_commit}, patch ${patch_hash})")
        file(REMOVE_RECURSE "${copy}")
        file(MAKE_DIRECTORY "${copy}")
        set(archive "${copy}.tar")
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" -c core.autocrlf=false -C "${sdl_tree}" archive --format=tar -o "${archive}" HEAD
            RESULT_VARIABLE result
            ERROR_VARIABLE error
        )
        if(NOT result EQUAL 0)
            message(FATAL_ERROR "BTBH_SDL_PATCH_PIPELINE_CACHE: git archive of ${sdl_tree} failed: ${error}")
        endif()
        execute_process(
            COMMAND "${CMAKE_COMMAND}" -E tar xf "${archive}"
            WORKING_DIRECTORY "${copy}"
            RESULT_VARIABLE result
            ERROR_VARIABLE error
        )
        file(REMOVE "${archive}")
        if(NOT result EQUAL 0)
            message(FATAL_ERROR "BTBH_SDL_PATCH_PIPELINE_CACHE: unpacking SDL into ${copy} failed: ${error}")
        endif()
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" -C "${copy}" init -q
            RESULT_VARIABLE result
            ERROR_VARIABLE error
        )
        if(NOT result EQUAL 0)
            message(FATAL_ERROR "BTBH_SDL_PATCH_PIPELINE_CACHE: git init in ${copy} failed: ${error}")
        endif()
        foreach(step "--check" "")
            execute_process(
                COMMAND "${GIT_EXECUTABLE}" -c core.autocrlf=false -C "${copy}" apply ${step} "${patch}"
                RESULT_VARIABLE result
                ERROR_VARIABLE error
            )
            if(NOT result EQUAL 0)
                file(REMOVE_RECURSE "${copy}")
                message(FATAL_ERROR
                    "BTBH_SDL_PATCH_PIPELINE_CACHE: ${patch} doesn't apply to SDL ${sdl_commit}: ${error}")
            endif()
        endforeach()
        file(WRITE "${stamp_file}" "${stamp}\n")
    endif()
    set(${out_variable} "${copy}" PARENT_SCOPE)
endfunction()
