# Builds one program of a bundle, for run.bat, which runs it afterward.
# Usage: cmake -P tools/run.cmake -- [options] <program> [the program's own arguments]
#
# Writes the command that starts the program to the file in the environment variable MSSM_LAUNCHER,
# because a program that cmake starts itself doesn't get the keyboard and the window in the usual way.

cmake_minimum_required(VERSION 3.22)

get_filename_component(ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

# ---------------- the command line ----------------

set(name "")
set(program_args "")
set(build_type "")
set(pull OFF)
set(code_version "")     # main or the number of a pull request. Empty leaves it as it is.
set(examples_version "")
set(own_version "")      # the same, for a program with its own repository, such as apps/fate_proto
set(short_for "")        # the program that a shortcut such as fate.bat starts
set(to_main OFF)
set(vsync ON)
set(run ON)

set(number_for "") # the option that the next argument belongs to
set(is_ours OFF) # the arguments before -- are for cmake
math(EXPR last "${CMAKE_ARGC} - 1")
foreach(i RANGE ${last})
    set(arg "${CMAKE_ARGV${i}}")
    if(NOT is_ours)
        if(arg STREQUAL "--")
            set(is_ours ON)
        endif()
    elseif(number_for STREQUAL "short")
        set(short_for "${arg}")
        set(number_for "")
    elseif(number_for)
        if(NOT arg MATCHES "^[0-9]+$")
            message(FATAL_ERROR "-${number_for} needs the number of a pull request after it, such as: run -${number_for} 12 maze")
        endif()
        set(${number_for}_version "${arg}")
        set(number_for "")
    elseif(NOT name STREQUAL "")
        if(arg STREQUAL "" OR arg MATCHES "[^A-Za-z0-9_.:/\\=+-]")
            set(arg "\"${arg}\"")
        endif()
        string(REPLACE "%" "%%" arg "${arg}") # a batch file needs two
        string(APPEND program_args " ${arg}")
    elseif(arg STREQUAL "-pull")
        set(pull ON)
    elseif(arg STREQUAL "-main")
        set(to_main ON)
    elseif(arg STREQUAL "-short") # only for shortcuts: -short <program> [options] [number or here]
        set(number_for short)
    elseif(arg STREQUAL "-code" OR arg STREQUAL "-examples")
        string(SUBSTRING "${arg}" 1 -1 number_for)
    elseif(arg STREQUAL "-release")
        set(build_type Release)
    elseif(arg STREQUAL "-debug")
        set(build_type Debug)
    elseif(arg STREQUAL "-novsync")
        set(vsync OFF)
    elseif(arg STREQUAL "-build")
        set(run OFF)
    elseif(short_for AND arg MATCHES "^([0-9]+|here)$")
        set(name "${short_for}")
        set(own_version "${arg}")
    elseif(short_for)
        message(FATAL_ERROR "${arg} should be the number of a pull request, or here for what is checked out now. Without either, you get the newest main.")
    elseif(arg MATCHES "^-")
        message(FATAL_ERROR "There's no option ${arg}. Type run by itself to see them.")
    else()
        set(name "${arg}")
    endif()
endforeach()

if(number_for)
    message(FATAL_ERROR "-${number_for} needs the number of a pull request after it, such as: run -${number_for} 12 maze")
endif()

# A shortcut uses the newest mssm_code, so that a program isn't built with an old engine by accident
if(short_for)
    if(to_main OR pull)
        message(FATAL_ERROR "-main and -pull aren't needed here. You already get the newest version, unless you use the word here.")
    endif()
    set(name "${short_for}")
    if(own_version STREQUAL "here")
        set(own_version "")
    else()
        if(NOT own_version)
            set(own_version main)
        endif()
        if(NOT code_version)
            set(code_version main)
        endif()
    endif()
    if(NOT build_type)
        set(build_type Release)
    endif()
# A pull request in one repository is tried with the other one's main, unless that has a number too
elseif(to_main OR code_version OR examples_version)
    if(pull)
        message(FATAL_ERROR "-pull is for the current branches, so it can't be used with -main, -code or -examples. Those already get the newest version.")
    endif()
    foreach(repository code examples)
        if(NOT ${repository}_version)
            set(${repository}_version main)
        endif()
    endforeach()
endif()

# ---------------- the programs ----------------

# Finds the same folders as MssmAggregateRoot.cmake: <bundle>/<program> or <bundle>/<folder>/<program>
function(find_programs out_var)
    file(GLOB bundles RELATIVE "${ROOT}" "${ROOT}/*/CMakeLists.txt")
    set(programs "")
    foreach(bundle IN LISTS bundles)
        get_filename_component(bundle "${bundle}" DIRECTORY)
        if(bundle STREQUAL "tests" OR bundle STREQUAL "libraries")
            continue()
        endif()
        file(GLOB folders RELATIVE "${ROOT}" "${ROOT}/${bundle}/*")
        foreach(folder IN LISTS folders)
            if(folder MATCHES "/(build|cmake)$")
                continue()
            elseif(EXISTS "${ROOT}/${folder}/CMakeLists.txt")
                list(APPEND programs "${folder}")
            else()
                file(GLOB files RELATIVE "${ROOT}" "${ROOT}/${folder}/*/CMakeLists.txt")
                foreach(file IN LISTS files)
                    get_filename_component(file "${file}" DIRECTORY)
                    list(APPEND programs "${file}")
                endforeach()
            endif()
        endforeach()
    endforeach()
    set(${out_var} "${programs}" PARENT_SCOPE)
endfunction()

# Finds the programs called name. It can also start with the folder, such as examples\maze.
function(find_matches out_var)
    find_programs(programs)
    string(REPLACE "\\" "/" wanted "${name}")
    string(REGEX REPLACE "^\\./|/$" "" wanted "${wanted}")
    string(TOLOWER "/${wanted}" wanted) # Windows ignores case
    string(LENGTH "${wanted}" wanted_length)
    set(matches "")
    foreach(program IN LISTS programs)
        string(TOLOWER "/${program}" path)
        string(LENGTH "${path}" length)
        math(EXPR start "${length} - ${wanted_length}")
        if(start GREATER_EQUAL 0)
            string(SUBSTRING "${path}" ${start} -1 end)
            if(end STREQUAL wanted)
                list(APPEND matches "${program}")
            endif()
        endif()
    endforeach()
    set(${out_var} "${matches}" PARENT_SCOPE)
endfunction()

if(name STREQUAL "")
    find_programs(programs)
    list(JOIN programs "\n  " programs)
    message("Builds a program and runs it, such as: run maze

  run [options] <program> [the program's own arguments]

  -main         switch to the newest main first, in mssm_code and in examples
  -code 12      try pull request 12 of mssm_code, with the main of examples
  -examples 34  try pull request 34 of mssm_examples, with the main of mssm_code.
                Use both options for a change that has a pull request in each.
  -pull         get the newest version of the current branches first
  -release      a Release build. This is the default for the benchmarks.
  -debug        a Debug build. This is the default for everything else.
  -novsync      don't wait for the screen, to measure how fast a program is
  -build        build it, but don't run it

fate is a shortcut for apps\\fate_proto, which has its own repository:

  fate          the newest main of fate_proto and of mssm_code, as a Release build
  fate 3        the same with pull request 3 of fate_proto
  fate here     what is checked out now

Programs:
  ${programs}
")
    # Not an error, but there's nothing for run.bat to start
    file(WRITE "$ENV{MSSM_LAUNCHER}" "@exit /b 0\n")
    return()
endif()

# ---------------- git ----------------

function(run_or_stop)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        list(JOIN ARGN " " command)
        message(FATAL_ERROR "This didn't work, so the program wasn't started: ${command}")
    endif()
endfunction()

function(pull_repository folder)
    if(EXISTS "${folder}/.git")
        execute_process(COMMAND git -C "${folder}" symbolic-ref -q HEAD OUTPUT_QUIET RESULT_VARIABLE detached)
        if(detached)
            message(FATAL_ERROR "${folder} isn't on a branch, so there's nothing to pull. Use -main, or the number of the pull request again.")
        endif()
        message("git pull in ${folder}")
        run_or_stop(git -C "${folder}" pull)
    endif()
endfunction()

function(fetch_version folder version)
    if(version STREQUAL "main")
        run_or_stop(git -C "${folder}" fetch -q origin main)
    else()
        run_or_stop(git -C "${folder}" fetch -q origin "refs/pull/${version}/head")
    endif()
endfunction()

# Git keeps edits that aren't committed, and stops if it would have to overwrite them
function(switch_version folder version)
    if(version STREQUAL "main")
        run_or_stop(git -C "${folder}" switch -q main)
        run_or_stop(git -C "${folder}" merge -q --ff-only FETCH_HEAD)
    else()
        run_or_stop(git -C "${folder}" switch -q --detach FETCH_HEAD)
    endif()
    execute_process(COMMAND git -C "${folder}" log -1 --format=%s OUTPUT_VARIABLE title OUTPUT_STRIP_TRAILING_WHITESPACE)
    get_filename_component(repository "${folder}" NAME)
    if(NOT version STREQUAL "main")
        set(version "pull request ${version}")
    endif()
    message("${repository} is at ${version}: ${title}")
endfunction()

# The folders to switch, and the version for each
set(folders "")
set(versions "")
if(code_version)
    list(APPEND folders "${ROOT}")
    list(APPEND versions "${code_version}")
endif()
if(examples_version)
    list(APPEND folders "${ROOT}/examples")
    list(APPEND versions "${examples_version}")
endif()
if(own_version)
    find_matches(matches)
    if(NOT matches)
        message(FATAL_ERROR "There's no ${name} folder in ${ROOT}/apps. Clone its repository there first.")
    endif()
    list(GET matches 0 program)
    list(APPEND folders "${ROOT}/${program}")
    list(APPEND versions "${own_version}")
endif()

foreach(folder IN LISTS folders)
    if(NOT EXISTS "${folder}/.git")
        message(FATAL_ERROR "${folder} should be a git repository of its own, but it isn't.")
    endif()
endforeach()
# They are all downloaded first, so that a wrong number doesn't change anything
foreach(folder version IN ZIP_LISTS folders versions)
    fetch_version("${folder}" "${version}")
endforeach()
foreach(folder version IN ZIP_LISTS folders versions)
    switch_version("${folder}" "${version}")
endforeach()
if(code_version AND NOT EXISTS "${ROOT}/run.bat")
    message("This version of mssm_code is from before run.bat. To get it back afterward: git switch main")
endif()

# The bundle's repository can be the one that brings the program, so pull before looking for it
if(pull)
    pull_repository("${ROOT}")
    find_matches(matches)
    if(matches)
        list(GET matches 0 program)
        string(REGEX REPLACE "/.*" "" bundle "${program}")
        pull_repository("${ROOT}/${bundle}")
        pull_repository("${ROOT}/${program}")
    else()
        pull_repository("${ROOT}/examples")
    endif()
endif()

find_matches(matches)
list(LENGTH matches count)
if(count EQUAL 0)
    message(FATAL_ERROR "There's no program called ${name}. Type run by itself to see them all.")
elseif(count GREATER 1)
    list(JOIN matches ", " matches)
    message(FATAL_ERROR "There are several programs called ${name}. Choose one of these: ${matches}")
endif()

# ---------------- file dates ----------------

# Unpacking a zip from another time zone can give files a time in the future. Then CMake would run
# again and again, because its own output always looks older.
file(GLOB_RECURSE files "${ROOT}/${matches}/*")
list(FILTER files EXCLUDE REGEX "/\\.git/")
string(TIMESTAMP now "%s" UTC)
math(EXPR latest "${now} + 2")
set(future_files "")
foreach(file IN LISTS files)
    file(TIMESTAMP "${file}" time "%s" UTC)
    if(time GREATER latest)
        list(APPEND future_files "${file}")
    endif()
endforeach()
if(future_files)
    list(LENGTH future_files count)
    message("Files in ${matches} that are dated in the future, which now get the current time: ${count}")
    file(TOUCH ${future_files})
endif()

# ---------------- build ----------------

string(REGEX MATCH "^([^/]+)/(.+)$" _ "${matches}")
set(bundle "${CMAKE_MATCH_1}")
set(folder "${CMAKE_MATCH_2}")

if(NOT build_type)
    if(bundle STREQUAL "benchmarks")
        set(build_type Release)
    else()
        set(build_type Debug)
    endif()
endif()

set(build "${ROOT}/${bundle}/build/cmd")
if(build_type STREQUAL "Release")
    string(APPEND build "-release")
endif()

# MssmAggregateRoot.cmake makes the target's name in the same way
get_filename_component(target "${folder}" NAME)
string(MD5 hash "${folder}")
string(SUBSTRING "${hash}" 0 4 hash)
string(APPEND target "_${hash}")

function(is_in_build out_var)
    set(found "")
    if(EXISTS "${build}/build.ninja")
        file(STRINGS "${build}/build.ninja" found REGEX "^build ${target}: phony" LIMIT_COUNT 1)
    endif()
    if(found)
        set(${out_var} ON PARENT_SCOPE)
    else()
        set(${out_var} OFF PARENT_SCOPE)
    endif()
endfunction()

# Finds the compiler of this command window, or else the newest one that came with Qt
function(find_compiler out_var)
    # The first one in PATH. By itself, CMake could choose another one that comes later.
    find_program(CXX NAMES g++ clang++ cl NAMES_PER_DIR NO_CMAKE_PATH NO_CMAKE_ENVIRONMENT_PATH NO_CMAKE_SYSTEM_PATH)
    if(NOT CXX MATCHES "/Qt/|/cl\\.[a-zA-Z]+$")
        # Other programs, such as Perl, can put an old compiler in PATH. Qt's own is better.
        foreach(kind mingw llvm-mingw)
            file(GLOB compilers "C:/Qt/Tools/${kind}*/bin/g++.exe")
            if(compilers)
                list(SORT compilers COMPARE NATURAL ORDER DESCENDING)
                list(GET compilers 0 CXX)
                break()
            endif()
        endforeach()
    endif()
    if(NOT CXX)
        message(FATAL_ERROR "There's no compiler in this window or in C:/Qt/Tools. If Qt is in another folder, use the command window that comes with it: search for Qt in the Start menu.")
    endif()
    set(${out_var} "${CXX}" PARENT_SCOPE)
endfunction()

# A compiler needs the DLLs next to it, and another window or program could have different ones
function(put_compiler_first_in_path)
    file(STRINGS "${build}/CMakeCache.txt" line REGEX "^CMAKE_CXX_COMPILER:" LIMIT_COUNT 1)
    string(REGEX REPLACE "^[^=]*=" "" compiler "${line}")
    if(IS_ABSOLUTE "${compiler}")
        get_filename_component(compiler_folder "${compiler}" DIRECTORY)
        set(ENV{PATH} "${compiler_folder};$ENV{PATH}")
    endif()
endfunction()

if(EXISTS "${build}/build.ninja")
    put_compiler_first_in_path()
endif()

# The build folders that run.bat makes share one copy of the downloaded libraries. CPM trusts every
# folder in there, so what an interrupted run left behind has to go first. The list of what was there
# before tells which ones those are.
set(downloads "${ROOT}/.library_downloads")
set(unfinished "${downloads}/unfinished.txt")

function(start_downloads)
    file(MAKE_DIRECTORY "${downloads}")
    file(LOCK "${downloads}/run.lock" GUARD PROCESS TIMEOUT 0 RESULT_VARIABLE busy)
    if(busy)
        message("Waiting for the run in another window to finish its CMake step")
        file(LOCK "${downloads}/run.lock" GUARD PROCESS)
    endif()
    file(GLOB libraries RELATIVE "${downloads}" "${downloads}/*/*")
    if(EXISTS "${unfinished}")
        file(STRINGS "${unfinished}" complete)
        foreach(library IN LISTS libraries)
            if(NOT library IN_LIST complete)
                message("Removing ${library}, because its download may not have finished")
                file(REMOVE_RECURSE "${downloads}/${library}")
            endif()
        endforeach()
    else()
        list(JOIN libraries "\n" libraries)
        file(WRITE "${unfinished}" "${libraries}\n")
    endif()
endfunction()

function(finish_downloads)
    file(REMOVE "${unfinished}")
    file(LOCK "${downloads}/run.lock" RELEASE)
endfunction()

# Switching to another version and back gives files a new date, so Ninja compiles them again. ccache
# keeps what the compiler made, and hands it out again when the code is the same as some time before.
set(CCACHE_NAME ccache-4.14.4-windows-x86_64)
set(CCACHE_SHA256 e3084bd3660319dd27d561edb95e33a926b11ca1617985ea50ed8a2ec24fe80e)
set(ccache_folder "${ROOT}/.ccache")

# Gives the path of ccache, which is downloaded the first time. It's empty if that didn't work,
# because everything can be built without it.
function(get_ccache out_var)
    set(${out_var} "" PARENT_SCOPE)
    if(NOT CMAKE_HOST_WIN32) # run.bat is only for Windows, but this helps to try this file elsewhere
        find_program(installed ccache NO_CACHE)
        if(installed)
            set(${out_var} "${installed}" PARENT_SCOPE)
        endif()
        return()
    endif()
    set(ccache "${ccache_folder}/${CCACHE_NAME}/ccache.exe")
    if(NOT EXISTS "${ccache}")
        # Another window could be downloading it too
        file(MAKE_DIRECTORY "${ccache_folder}")
        file(LOCK "${ccache_folder}/run.lock" GUARD FUNCTION)
    endif()
    if(NOT EXISTS "${ccache}")
        message("Downloading ccache, which remembers compiled files")
        set(unpacked "${ccache_folder}/unpacked")
        set(archive "${unpacked}/ccache.zip")
        file(REMOVE_RECURSE "${unpacked}") # from an interrupted run
        file(DOWNLOAD "https://github.com/ccache/ccache/releases/download/v4.14.4/${CCACHE_NAME}.zip" "${archive}"
            STATUS status INACTIVITY_TIMEOUT 20)
        list(GET status 0 code)
        set(hash "")
        if(code EQUAL 0)
            file(SHA256 "${archive}" hash)
        endif()
        if(NOT hash STREQUAL CCACHE_SHA256)
            file(REMOVE_RECURSE "${unpacked}")
            message("That didn't work (${status}), so this build goes without it. The next run tries again.")
            return()
        endif()
        file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${unpacked}")
        file(RENAME "${unpacked}/${CCACHE_NAME}" "${ccache_folder}/${CCACHE_NAME}")
        file(REMOVE_RECURSE "${unpacked}")
    endif()
    set(${out_var} "${ccache}" PARENT_SCOPE)
endfunction()

# Finds the settings that the build folder should have, but doesn't have yet. Folders from before
# these settings existed get them too. Then everything is compiled once more.
function(find_missing_settings out_var)
    set(settings "")
    set(lines "")
    if(EXISTS "${build}/CMakeCache.txt")
        file(STRINGS "${build}/CMakeCache.txt" lines REGEX "^(CCACHE|CPM_SOURCE_CACHE|CMAKE_CXX_COMPILER):")
    endif()
    if(NOT DEFINED ENV{CPM_SOURCE_CACHE} AND NOT lines MATCHES "CPM_SOURCE_CACHE:[A-Z]+=[^;]*[/\\]") # CPM's own setting for the same thing
        # CPM remembers where it was before, and wouldn't start from another place
        list(APPEND settings -U "CPM_*" "-DCPM_SOURCE_CACHE=${downloads}")
    endif()
    # StandardProjectSettings.cmake uses CCACHE. MSVC's Debug builds can't be kept.
    string(REGEX MATCH "(^|;)CCACHE:[A-Z]+=([^;]*)" _ "${lines}")
    set(current "${CMAKE_MATCH_2}")
    if(NOT EXISTS "${current}" AND NOT "${CXX};${lines}" MATCHES "[/\\]cl\\.(exe|EXE)(;|$)")
        get_ccache(ccache)
        if(ccache)
            list(APPEND settings "-DCCACHE=${ccache}")
        endif()
    endif()
    set(${out_var} "${settings}" PARENT_SCOPE)
endfunction()

if(NOT DEFINED ENV{CCACHE_DIR})
    set(ENV{CCACHE_DIR} "${ccache_folder}/files") # it stays below 5 GB by itself
endif()

# CMake only has to run for a new build folder or program, or for new settings. After that, building
# runs it if needed.
if(NOT EXISTS "${build}/build.ninja")
    find_compiler(CXX)
endif()
find_missing_settings(settings)
is_in_build(ready)
if(ready AND settings)
    message("Adding new settings to ${build}, which make the next builds faster. This one compiles everything.")
    set(ready OFF)
endif()
if(NOT ready)
    set(configure "${CMAKE_COMMAND}" -S "${ROOT}/${bundle}" -B "${build}")
    if(NOT EXISTS "${build}/build.ninja")
        get_filename_component(compiler_folder "${CXX}" DIRECTORY)
        get_filename_component(CC "${CXX}" NAME)
        string(REPLACE "clang++" "clang" CC "${CC}")
        string(REPLACE "g++" "gcc" CC "${CC}")
        set(CC "${compiler_folder}/${CC}")
        set(ENV{PATH} "${compiler_folder};$ENV{PATH}")
        message("Making the build folder ${build} with ${CXX}. The first time takes a while.")
        list(APPEND configure -G Ninja "-DCMAKE_BUILD_TYPE=${build_type}" "-DCMAKE_C_COMPILER=${CC}" "-DCMAKE_CXX_COMPILER=${CXX}")
    endif()
    start_downloads()
    run_or_stop(${configure} ${settings})
    finish_downloads()
    is_in_build(ready)
    if(NOT ready)
        message(FATAL_ERROR "CMake left ${name} out. Its output above says why. For example, the programs that use Vulkan need the Vulkan SDK.")
    endif()
endif()

run_or_stop("${CMAKE_COMMAND}" --build "${build}" --target "${target}")

# ---------------- what run.bat does next ----------------

if(NOT run)
    file(WRITE "$ENV{MSSM_LAUNCHER}" "@exit /b 0\n")
    return()
endif()

# All on one line, so that it doesn't matter if another window writes this file while the program runs
string(REPLACE "/" "\\" exe_folder "${build}/${target}")
set(command "@cd /d \"${exe_folder}\"")
if(NOT vsync)
    string(APPEND command " & set \"MSSM_VSYNC=0\"")
endif()
string(APPEND command " & \"${exe_folder}\\${target}.exe\"${program_args} & exit /b")
file(WRITE "$ENV{MSSM_LAUNCHER}" "${command}\n")
message("Running ${target} (${build_type})")
