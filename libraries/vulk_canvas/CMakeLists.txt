set(NAME "vulk_canvas")
# DEPENDS_ON: vulkan canvas_renderer gpu_canvas

# Draws CanvasRenderer's frames with Vulkan. mssm_graphics_vulk uses it.
# The drawing code and the shaders are in gpu_canvas, which WebGPU uses too.

add_library(${NAME} STATIC
    vulkcanvasbackend.cpp
    vulkcanvasbackend.h
    vulkcanvassurface.cpp
    vulkcanvassurface.h
    vulklastingbackend.h
    vulklayer.cpp
    vulklayer.h
)

target_include_directories(${NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} )
set_target_properties(${NAME} PROPERTIES LINKER_LANGUAGE CXX)

target_link_libraries(${NAME} PUBLIC 
vulk
canvas_renderer
gpu_canvas
)

if(MSSM_BUILD_TESTS)
    add_subdirectory(tests)
endif()
