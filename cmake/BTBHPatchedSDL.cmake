# BTBHPatchedSDL.cmake (since 0.27.0): a patched copy of SDL's source tree for -DBTBH_SDL_PATCH_PIPELINE_CACHE=ON.
#
# btbh_patched_sdl_copy(<SDL tree> <patch> <copy folder> <SDL's binary folder> <out variable>) exports the tree of
# <SDL tree>'s HEAD commit (git archive of <commit>^{tree}, line endings as committed: core.autocrlf off) into <copy
# folder>, makes the copy a git repository of its own (so git apply's paths start at its root even inside another work
# tree), applies <patch> with git apply (after git apply --check), and writes a stamp: the patch's SHA-256 and the SDL
# tree's commit. A later configure with the same stamp keeps the copy as it is; another patch or another SDL commit
# makes it again and deletes <SDL's binary folder> (SDL's objects), so SDL is built again whole, from the new copy
# only. (Archiving the tree, not the commit, also gives every file the time it is unpacked, not the commit's: review M2.)
# CMake configures again by itself when the patch changes or the SDL tree's HEAD moves (its git folder's HEAD, and the
# branch it names when it isn't detached, are configure dependencies: a submodule's .git is a file pointing elsewhere,
# so the folder comes from git rev-parse). <SDL tree> must be a git work tree (the external/SDL submodule); its
# uncommitted changes are not in the copy. The tree itself is never written to. Sets <out variable> to the copy's
# folder. A patch that doesn't apply stops the configure.

function(btbh_patched_sdl_git out_variable sdl_tree)
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" -C "${sdl_tree}" ${ARGN}
        RESULT_VARIABLE result
        OUTPUT_VARIABLE output
        ERROR_VARIABLE error
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )
    if(NOT result EQUAL 0)
        set(${out_variable} "" PARENT_SCOPE)
    else()
        set(${out_variable} "${output}" PARENT_SCOPE)
    endif()
endfunction()

function(btbh_patched_sdl_copy sdl_tree patch copy sdl_binary_dir out_variable)
    find_package(Git QUIET)
    if(NOT GIT_FOUND)
        message(FATAL_ERROR "BTBH_SDL_PATCH_PIPELINE_CACHE: git is needed to make the patched copy of SDL")
    endif()
    if(NOT EXISTS "${patch}")
        message(FATAL_ERROR "BTBH_SDL_PATCH_PIPELINE_CACHE: no patch at ${patch}")
    endif()
    btbh_patched_sdl_git(sdl_commit "${sdl_tree}" rev-parse HEAD)
    if(sdl_commit STREQUAL "")
        message(FATAL_ERROR "BTBH_SDL_PATCH_PIPELINE_CACHE: ${sdl_tree} is not a git work tree")
    endif()
    # (Configure again when the patch changes, or the tree's HEAD moves: HEAD itself for a detached HEAD, as a
    # submodule's is, and the branch's ref and packed-refs for a branch. A submodule in a worktree keeps them under
    # .git/worktrees/<name>/modules/<path>: git says where.)
    set(dependencies "${patch}")
    btbh_patched_sdl_git(git_dir "${sdl_tree}" rev-parse --absolute-git-dir)
    btbh_patched_sdl_git(common_dir "${sdl_tree}" rev-parse --path-format=absolute --git-common-dir)
    if(git_dir STREQUAL "" OR NOT EXISTS "${git_dir}/HEAD")
        message(FATAL_ERROR "BTBH_SDL_PATCH_PIPELINE_CACHE: no git folder for ${sdl_tree}")
    endif()
    list(APPEND dependencies "${git_dir}/HEAD")
    btbh_patched_sdl_git(branch "${sdl_tree}" symbolic-ref -q HEAD)
    if(NOT branch STREQUAL "" AND NOT common_dir STREQUAL "")
        foreach(ref_file "${common_dir}/${branch}" "${common_dir}/packed-refs")
            if(EXISTS "${ref_file}")
                list(APPEND dependencies "${ref_file}")
            endif()
        endforeach()
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${dependencies})
    file(SHA256 "${patch}" patch_hash)
    set(stamp "${patch_hash}-${sdl_commit}")
    set(stamp_file "${copy}/.btbh-patch-stamp")
    set(old_stamp "")
    if(EXISTS "${stamp_file}")
        file(STRINGS "${stamp_file}" old_stamp LIMIT_COUNT 1)
    endif()
    if(NOT old_stamp STREQUAL stamp)
        message(STATUS "BTBH_SDL_PATCH_PIPELINE_CACHE: making ${copy} (SDL ${sdl_commit}, patch ${patch_hash}; was "
            "\"${old_stamp}\"), SDL built again whole")
        file(REMOVE_RECURSE "${copy}")
        # (SDL's objects of another copy: none may outlive it, whatever their times.)
        file(REMOVE_RECURSE "${sdl_binary_dir}")
        file(MAKE_DIRECTORY "${copy}")
        set(archive "${copy}.tar")
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" -c core.autocrlf=false -C "${sdl_tree}" archive --format=tar -o "${archive}"
                "${sdl_commit}^{tree}"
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
