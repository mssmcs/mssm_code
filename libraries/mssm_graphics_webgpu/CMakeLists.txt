set(NAME "mssm_graphics_webgpu")
# DEPENDS_ON: mssm_webgpu window color

add_library(${NAME} STATIC
    webgpuwindow.h
    webgpuwindow.cpp
)

target_include_directories(${NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(${NAME} PROPERTIES LINKER_LANGUAGE CXX)

target_link_libraries(${NAME} PUBLIC
    mssm_webgpu
    mssm_window
    mssm_color
)
