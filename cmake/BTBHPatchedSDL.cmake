# BTBHPatchedSDL.cmake (since 0.27.0): a patched copy of SDL's source tree for -DBTBH_SDL_PATCH_PIPELINE_CACHE=ON.
#
# btbh_patched_sdl_copy(<SDL tree> <patch> <copy folder> <SDL's binary folder> <out variable>) exports the SDL folder's
# own git tree at HEAD (git archive of `HEAD:<the folder>`'s tree id, from the repository's top: every file gets the
# time it is unpacked, not the commit's; line endings as committed, core.autocrlf off) into <copy folder>, makes the
# copy a git repository of its own (so git apply's paths start at its root even inside another work tree), applies
# <patch> with git apply (after git apply --check), and writes a stamp: the patch's SHA-256 and the SDL folder's tree
# id (not the commit: SDL kept inside a larger repository isn't made again for the other folders' commits). A later
# configure with the same stamp keeps the copy as it is; another patch or another SDL tree makes it again and deletes
# <SDL's binary folder> (SDL's objects), so SDL is built again whole, from the new copy only.
# CMake configures again by itself when the patch changes or the SDL tree's HEAD moves: its git folder's HEAD and
# logs/HEAD (the reflog, appended at every move and every commit on the checked-out branch), the branch's ref and
# packed-refs, and a reftable's tables.list, those that exist, are configure dependencies (a submodule's .git is a file
# pointing elsewhere, so the folders come from git rev-parse).
# Safety (delta review N1): an in-source build (the build folder is the source folder) stops the configure, and nothing
# is deleted that is, or lies inside, the SDL tree or the project's source (outside its build folder), nor a "binary
# folder" that holds a CMakeLists.txt or a .git: those stop the configure with what they are.
# <SDL tree> must be a git work tree (the external/SDL submodule); its uncommitted changes are not in the copy. The tree
# itself is never written to. Sets <out variable> to the copy's folder. A patch that doesn't apply stops the configure.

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

# A path made real (links followed), in one case on Windows, for comparing.
function(btbh_patched_sdl_real out_variable path)
    get_filename_component(real "${path}" REALPATH)
    if(CMAKE_HOST_WIN32)
        string(TOLOWER "${real}" real)
    endif()
    string(REGEX REPLACE "/+$" "" real "${real}")
    set(${out_variable} "${real}" PARENT_SCOPE)
endfunction()

# Whether real path <path> is real path <root> or inside it.
function(btbh_patched_sdl_within out_variable path root)
    string(FIND "${path}/" "${root}/" at)
    if(at EQUAL 0)
        set(${out_variable} TRUE PARENT_SCOPE)
    else()
        set(${out_variable} FALSE PARENT_SCOPE)
    endif()
endfunction()

# Stops the configure instead of deleting <path> (<what>) when it is a source tree or inside one (above).
# <contents>: also when it holds a CMakeLists.txt or a .git (SDL's binary folder never does).
function(btbh_patched_sdl_guard path what sdl_tree contents)
    btbh_patched_sdl_real(real "${path}")
    btbh_patched_sdl_real(real_sdl "${sdl_tree}")
    set(problem "")
    if(contents AND (EXISTS "${path}/CMakeLists.txt" OR EXISTS "${path}/.git"))
        set(problem "it holds a CMakeLists.txt or a .git: a source tree, not a build folder")
    endif()
    btbh_patched_sdl_within(in_sdl "${real}" "${real_sdl}")
    if(in_sdl)
        set(problem "it is SDL's source tree (${sdl_tree}) or inside it")
    endif()
    foreach(pair "${CMAKE_SOURCE_DIR}|${CMAKE_BINARY_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}|${CMAKE_CURRENT_BINARY_DIR}")
        string(REPLACE "|" ";" pair "${pair}")
        list(GET pair 0 source)
        list(GET pair 1 binary)
        btbh_patched_sdl_real(real_source "${source}")
        btbh_patched_sdl_real(real_binary "${binary}")
        btbh_patched_sdl_within(in_source "${real}" "${real_source}")
        btbh_patched_sdl_within(in_binary "${real}" "${real_binary}")
        if(in_source AND (NOT in_binary OR real_binary STREQUAL real_source))
            set(problem "it is the project's source (${source}) or inside it, outside the build folder")
        endif()
    endforeach()
    if(NOT problem STREQUAL "")
        message(FATAL_ERROR "BTBH_SDL_PATCH_PIPELINE_CACHE: not deleting ${what} ${path}: ${problem}. Configure in a "
            "separate build folder (cmake -S <source> -B <build>).")
    endif()
endfunction()

function(btbh_patched_sdl_copy sdl_tree patch copy sdl_binary_dir out_variable)
    # (An in-source build: SDL's binary folder would be the submodule itself.)
    foreach(pair "${CMAKE_SOURCE_DIR}|${CMAKE_BINARY_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}|${CMAKE_CURRENT_BINARY_DIR}")
        string(REPLACE "|" ";" pair "${pair}")
        list(GET pair 0 source)
        list(GET pair 1 binary)
        btbh_patched_sdl_real(real_source "${source}")
        btbh_patched_sdl_real(real_binary "${binary}")
        if(real_source STREQUAL real_binary)
            message(FATAL_ERROR "BTBH_SDL_PATCH_PIPELINE_CACHE: an in-source build (the build folder is ${source}): "
                "the patched SDL needs a separate build folder (cmake -S <source> -B <build>).")
        endif()
    endforeach()
    find_package(Git QUIET)
    if(NOT GIT_FOUND)
        message(FATAL_ERROR "BTBH_SDL_PATCH_PIPELINE_CACHE: git is needed to make the patched copy of SDL")
    endif()
    if(NOT EXISTS "${patch}")
        message(FATAL_ERROR "BTBH_SDL_PATCH_PIPELINE_CACHE: no patch at ${patch}")
    endif()
    btbh_patched_sdl_git(sdl_commit "${sdl_tree}" rev-parse HEAD)
    btbh_patched_sdl_git(sdl_tree_id "${sdl_tree}" rev-parse "HEAD:./")
    btbh_patched_sdl_git(top "${sdl_tree}" rev-parse --show-toplevel)
    if(sdl_commit STREQUAL "" OR sdl_tree_id STREQUAL "" OR top STREQUAL "")
        message(FATAL_ERROR "BTBH_SDL_PATCH_PIPELINE_CACHE: ${sdl_tree} is not a git work tree (or not committed)")
    endif()
    # (Configure again when the patch changes, or the tree's HEAD moves.)
    set(dependencies "${patch}")
    btbh_patched_sdl_git(git_dir "${sdl_tree}" rev-parse --absolute-git-dir)
    btbh_patched_sdl_git(common_dir "${sdl_tree}" rev-parse --path-format=absolute --git-common-dir)
    if(git_dir STREQUAL "" OR NOT EXISTS "${git_dir}/HEAD")
        message(FATAL_ERROR "BTBH_SDL_PATCH_PIPELINE_CACHE: no git folder for ${sdl_tree}")
    endif()
    list(APPEND dependencies "${git_dir}/HEAD")
    set(candidates "${git_dir}/logs/HEAD")
    btbh_patched_sdl_git(branch "${sdl_tree}" symbolic-ref -q HEAD)
    if(NOT common_dir STREQUAL "")
        if(NOT branch STREQUAL "")
            list(APPEND candidates "${common_dir}/${branch}")
        endif()
        list(APPEND candidates "${common_dir}/packed-refs" "${common_dir}/reftable/tables.list")
    endif()
    foreach(candidate IN LISTS candidates)
        if(EXISTS "${candidate}")
            list(APPEND dependencies "${candidate}")
        endif()
    endforeach()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${dependencies})
    file(SHA256 "${patch}" patch_hash)
    set(stamp "${patch_hash}-${sdl_tree_id}")
    set(stamp_file "${copy}/.btbh-patch-stamp")
    set(old_stamp "")
    if(EXISTS "${stamp_file}")
        file(STRINGS "${stamp_file}" old_stamp LIMIT_COUNT 1)
    endif()
    if(NOT old_stamp STREQUAL stamp)
        message(STATUS "BTBH_SDL_PATCH_PIPELINE_CACHE: making ${copy} (SDL tree ${sdl_tree_id} at ${sdl_commit}, patch "
            "${patch_hash}; was \"${old_stamp}\"), SDL built again whole")
        btbh_patched_sdl_guard("${copy}" "the patched copy" "${sdl_tree}" FALSE)
        btbh_patched_sdl_guard("${sdl_binary_dir}" "SDL's binary folder" "${sdl_tree}" TRUE)
        file(REMOVE_RECURSE "${copy}")
        # (SDL's objects of another copy: none may outlive it, whatever their times.)
        file(REMOVE_RECURSE "${sdl_binary_dir}")
        file(MAKE_DIRECTORY "${copy}")
        set(archive "${copy}.tar")
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" -c core.autocrlf=false -C "${top}" archive --format=tar -o "${archive}"
                "${sdl_tree_id}"
            RESULT_VARIABLE result
            ERROR_VARIABLE error
        )
        if(NOT result EQUAL 0)
            file(REMOVE "${archive}")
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
