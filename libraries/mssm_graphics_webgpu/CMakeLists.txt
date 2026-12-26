set(NAME "mssm_graphics_webgpu")
# DEPENDS_ON: mssm_webgpu mssm_graphics canvas_renderer window

add_library(${NAME} STATIC
    graphics.h
    graphics.cpp
    graphics3d.h
    graphics3d.cpp
    webgpugraphicsbackend.h
    webgpugraphicsbackend.cpp
    webgpuwindow.h
    webgpuwindow.cpp
)

target_include_directories(${NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(${NAME} PROPERTIES LINKER_LANGUAGE CXX)

target_link_libraries(${NAME} PUBLIC
    mssm_webgpu
    mssm_graphics
    canvas_renderer
    mssm_window
)

if(MSSM_BUILD_TESTS)
    add_subdirectory(tests)
endif()
