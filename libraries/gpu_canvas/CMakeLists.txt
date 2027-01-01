set(NAME "gpu_canvas")
# DEPENDS_ON: canvas_renderer

# What the graphics back ends share besides canvas_renderer: how a frame is drawn. It uses a graphics API
# through GpuDevice, which each back end implements. For now that is only WebGPU.
#
# All shaders are here. They are in files of their own, and the build puts their text into the library.

set(_gpu_canvas_shaders
    canvas2d
    effect
    copy
    halo
    occlusion
)
# These make one shader together
set(_gpu_canvas_scene
    settings
    vertices
    shadows
    materials
    sky
    haze
    ground
    cutouts
    pixels
)
list(TRANSFORM _gpu_canvas_scene PREPEND "scene/")

set(_gpu_canvas_files ${_gpu_canvas_shaders} ${_gpu_canvas_scene})
list(TRANSFORM _gpu_canvas_files PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/shaders/")
list(TRANSFORM _gpu_canvas_files APPEND ".wgsl")

set(_gpu_canvas_code "${CMAKE_CURRENT_BINARY_DIR}/gpushaders.cpp")
add_custom_command(
    OUTPUT "${_gpu_canvas_code}"
    DEPENDS ${_gpu_canvas_files} "${CMAKE_CURRENT_SOURCE_DIR}/EmbedShaders.cmake" "${CMAKE_CURRENT_SOURCE_DIR}/CMakeLists.txt"
    COMMAND "${CMAKE_COMMAND}"
        "-DFOLDER=${CMAKE_CURRENT_SOURCE_DIR}/shaders"
        "-DSHADERS=${_gpu_canvas_shaders}"
        "-DSCENE=${_gpu_canvas_scene}"
        "-DOUTPUT=${_gpu_canvas_code}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/EmbedShaders.cmake"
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
