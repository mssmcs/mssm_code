set(NAME "mssm_webgpu")
# DEPENDS_ON: wgpu_native window canvas_renderer gpu_canvas

add_library(${NAME} STATIC
    webgpu_handle.h
    webgpu_context.h
    webgpu_context.cpp
    webgpu_surface.h
    webgpu_surface.cpp
    webgpu_glfw_surface.h
    webgpu_glfw_surface.cpp
    webgpu_drawing_timer.h
    webgpu_drawing_timer.cpp
    webgpu_layer.h
    webgpu_layer.cpp
    webgpu_canvas_backend.h
    webgpu_canvas_backend.cpp
    webgpu_lasting_backend.h
    webgpu_lasting_backend.cpp
    sleep_notice.h
    sleep_notice.cpp
)

if(APPLE)
    target_sources(${NAME} PRIVATE metal_layer.h metal_layer.mm)
endif()

target_include_directories(${NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(${NAME} PROPERTIES LINKER_LANGUAGE CXX)

target_link_libraries(${NAME} PUBLIC
    mssm_wgpu_native
    mssm_window
    canvas_renderer
    gpu_canvas
)

if(APPLE)
    target_link_libraries(${NAME} PUBLIC "-framework Cocoa" "-framework QuartzCore")
endif()

if(MSSM_BUILD_TESTS)
    add_subdirectory(tests)
endif()
