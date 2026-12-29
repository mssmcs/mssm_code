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
set(vsync ON)
set(run ON)

set(is_ours OFF) # the arguments before -- are for cmake
math(EXPR last "${CMAKE_ARGC} - 1")
foreach(i RANGE ${last})
    set(arg "${CMAKE_ARGV${i}}")
    if(NOT is_ours)
        if(arg STREQUAL "--")
            set(is_ours ON)
        endif()
    elseif(NOT name STREQUAL "")
        if(arg STREQUAL "" OR arg MATCHES "[^A-Za-z0-9_.:/\\=+-]")
            set(arg "\"${arg}\"")
        endif()
        string(REPLACE "%" "%%" arg "${arg}") # a batch file needs two
        string(APPEND program_args " ${arg}")
    elseif(arg STREQUAL "-pull")
        set(pull ON)
    elseif(arg STREQUAL "-release")
        set(build_type Release)
    elseif(arg STREQUAL "-debug")
        set(build_type Debug)
    elseif(arg STREQUAL "-novsync")
        set(vsync OFF)
    elseif(arg STREQUAL "-build")
        set(run OFF)
    elseif(arg MATCHES "^-")
        message(FATAL_ERROR "There's no option ${arg}. Type run by itself to see them.")
    else()
        set(name "${arg}")
    endif()
endforeach()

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

  -pull     get the newest version of the current branches first
  -release  a Release build. This is the default for the benchmarks.
  -debug    a Debug build. This is the default for everything else.
  -novsync  don't wait for the screen, to measure how fast a program is
  -build    build it, but don't run it

Programs:
  ${programs}
")
    # Not an error, but there's nothing for run.bat to start
    file(WRITE "$ENV{MSSM_LAUNCHER}" "@exit /b 0\n")
    return()
endif()

# ---------------- git pull ----------------

function(run_or_stop)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        list(JOIN ARGN " " command)
        message(FATAL_ERROR "This didn't work, so the program wasn't started: ${command}")
    endif()
endfunction()

function(pull_repository folder)
    if(EXISTS "${folder}/.git")
        message("git pull in ${folder}")
        run_or_stop(git -C "${folder}" pull)
    endif()
endfunction()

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

# CMake only has to run for a new build folder or a new program. After that, building runs it if needed.
is_in_build(ready)
if(NOT ready)
    set(configure "${CMAKE_COMMAND}" -S "${ROOT}/${bundle}" -B "${build}")
    if(NOT EXISTS "${build}/build.ninja")
        # The compiler of this command window. Without this, CMake could find another one that comes later in PATH.
        find_program(CXX NAMES g++ clang++ cl NAMES_PER_DIR NO_CMAKE_PATH NO_CMAKE_ENVIRONMENT_PATH NO_CMAKE_SYSTEM_PATH)
        if(NOT CXX)
            message(FATAL_ERROR "There's no compiler in this window. Open the one that comes with Qt: search for Qt in the Start menu, and choose the one with MinGW in its name.")
        endif()
        get_filename_component(compiler_folder "${CXX}" DIRECTORY)
        get_filename_component(CC "${CXX}" NAME)
        string(REPLACE "clang++" "clang" CC "${CC}")
        string(REPLACE "g++" "gcc" CC "${CC}")
        set(CC "${compiler_folder}/${CC}")
        message("Making the build folder ${build}. The first time takes a while.")
        list(APPEND configure -G Ninja "-DCMAKE_BUILD_TYPE=${build_type}" "-DCMAKE_C_COMPILER=${CC}" "-DCMAKE_CXX_COMPILER=${CXX}")
    endif()
    run_or_stop(${configure})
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
