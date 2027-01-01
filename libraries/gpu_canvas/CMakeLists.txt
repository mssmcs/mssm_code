set(NAME "gpu_canvas")
# DEPENDS_ON: canvas_renderer

# What the graphics back ends share besides canvas_renderer: how a frame is drawn. It uses a graphics API
# through GpuDevice, which each back end implements.
#
# All shaders are here. They are in files of their own, and the build puts them into the library.

include("${CMAKE_CURRENT_SOURCE_DIR}/ShaderFiles.cmake")

set(_gpu_canvas_files ${GPU_CANVAS_SHADERS} ${GPU_CANVAS_SCENE} ${GPU_CANVAS_PARTS})
list(TRANSFORM _gpu_canvas_files PREPEND "${GPU_CANVAS_SHADER_FOLDER}/")
list(TRANSFORM _gpu_canvas_files APPEND ".wgsl")
set(_gpu_canvas_translations ${GPU_CANVAS_SHADERS} scene)
list(TRANSFORM _gpu_canvas_translations PREPEND "${GPU_CANVAS_SPIRV_FOLDER}/")
list(TRANSFORM _gpu_canvas_translations APPEND ".spv")

set(_gpu_canvas_code "${CMAKE_CURRENT_BINARY_DIR}/gpushaders.cpp")
add_custom_command(
    OUTPUT "${_gpu_canvas_code}"
    DEPENDS ${_gpu_canvas_files} ${_gpu_canvas_translations} "${GPU_CANVAS_SPIRV_FOLDER}/translated.txt"
        "${CMAKE_CURRENT_SOURCE_DIR}/EmbedShaders.cmake" "${CMAKE_CURRENT_SOURCE_DIR}/ShaderFiles.cmake"
    COMMAND "${CMAKE_COMMAND}" "-DOUTPUT=${_gpu_canvas_code}" -P "${CMAKE_CURRENT_SOURCE_DIR}/EmbedShaders.cmake"
    COMMENT "Put the shaders into gpu_canvas"
    VERBATIM
)

add_library(${NAME} STATIC
    gpushaders.h
    gpudevice.h
    gputextures.h
    gputextures.cpp
    gpuframebuffer.h
    gpuframebuffer.cpp
    gputargetkind.h
    gpucanvas2d.h
    gpucanvas2d.cpp
    gpucanvas3d.h
    gpucanvas3d.cpp
    gpucanvasbackend.h
    gpucanvasbackend.cpp
    gpueffects.h
    gpueffects.cpp
    gpufill.h
    gpufill.cpp
    gpuhalos.h
    gpuhalos.cpp
    gpulastingbackend.h
    gpulastingbackend.cpp
    gpumeshes.h
    gpumeshes.cpp
    gpuocclusion.h
    gpuocclusion.cpp
    gputextures3d.h
    gputextures3d.cpp
    "${_gpu_canvas_code}"
    ${_gpu_canvas_files}
)
source_group("shaders" FILES ${_gpu_canvas_files})

target_include_directories(${NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(${NAME} PROPERTIES LINKER_LANGUAGE CXX)

target_link_libraries(${NAME} PUBLIC
    canvas_renderer
)

if(MSSM_BUILD_TESTS)
    add_test(NAME ShadersAreTranslated COMMAND "${CMAKE_COMMAND}" -DCHECK=ON -P "${CMAKE_CURRENT_SOURCE_DIR}/TranslateShaders.cmake")
endif()
