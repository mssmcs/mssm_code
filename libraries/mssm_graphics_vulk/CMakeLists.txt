set(NAME "mssm_graphics_vulk")
# DEPENDS_ON: vulkan vulk_canvas vulkan_glfw mssm_graphics canvas_renderer window

# Graphics and Graphics3d that draw with Vulkan, through CanvasRenderer and VulkCanvasBackend

add_library(${NAME} STATIC
    graphics.h
    graphics.cpp
    graphics3d.h
    graphics3d.cpp
    vulkcanvasgraphicsbackend.h
    vulkcanvasgraphicsbackend.cpp
    vulkcanvaswindow.h
    vulkcanvaswindow.cpp
)

target_include_directories(${NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(${NAME} PROPERTIES LINKER_LANGUAGE CXX)

target_link_libraries(${NAME} PUBLIC
    vulk
    vulk_canvas
    vulk_glfw
    mssm_graphics
    canvas_renderer
    mssm_window
)

if(MSSM_BUILD_TESTS)
    add_subdirectory(tests)
endif()
