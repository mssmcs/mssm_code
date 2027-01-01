# Translates the shaders from WGSL to SPIR-V, which is what Vulkan reads. Run this after changing a shader,
# from the folder of the repository:
#
#   cmake -P libraries/gpu_canvas/TranslateShaders.cmake
#
# It needs Rust (https://rustup.rs), for the small program in the translate folder. That one uses naga, the
# translator inside the WebGPU library.
#
# Only people who change the shaders need Rust, because the results are in the repository. With -DCHECK=ON
# before the -P, this only fails if they aren't up to date. That is one of the tests.

cmake_minimum_required(VERSION 3.22)
include("${CMAKE_CURRENT_LIST_DIR}/ShaderFiles.cmake")

if(CHECK)
    gpu_canvas_find_old_translations(old)
    if(old)
        message(FATAL_ERROR "These shaders have changed, but their translations for Vulkan have not: ${old}\nSee TranslateShaders.cmake.")
    endif()
    return()
endif()

find_program(CARGO cargo PATHS "$ENV{USERPROFILE}/.cargo/bin" "$ENV{HOME}/.cargo/bin" REQUIRED)

set(hashes "")
set(code_file "${GPU_CANVAS_SPIRV_FOLDER}/code.wgsl")
foreach(name IN LISTS GPU_CANVAS_SHADERS ITEMS scene)
    set(files ${name})
    if(name STREQUAL "scene")
        set(files ${GPU_CANVAS_SCENE})
    endif()
    gpu_canvas_read_shader(code ${files})
    file(WRITE "${code_file}" "${code}")
    execute_process(
        COMMAND "${CARGO}" run --quiet --release --locked --manifest-path "${CMAKE_CURRENT_LIST_DIR}/translate/Cargo.toml" --
            "${code_file}" "${GPU_CANVAS_SPIRV_FOLDER}/${name}.spv"
        RESULT_VARIABLE result)
    file(REMOVE "${code_file}")
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "Could not translate ${name}")
    endif()
    string(SHA256 hash "${code}")
    string(APPEND hashes "${name} ${hash}\n")
    message(STATUS "Translated ${name}")
endforeach()
file(WRITE "${GPU_CANVAS_SPIRV_FOLDER}/translated.txt" "${hashes}")
