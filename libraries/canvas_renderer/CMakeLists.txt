set(NAME "canvas_renderer")
# DEPENDS_ON: canvas2d color vec fonts image poly_partition

add_library(${NAME} STATIC
    canvasbackend.h
    canvasrenderer.h
    canvasrenderer.cpp
)

target_include_directories(${NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(${NAME} PROPERTIES LINKER_LANGUAGE CXX)

target_link_libraries(${NAME} PUBLIC
    canvas2d
    mssm_color
    mssm_vec
    mssm_fonts
    image_base
    poly_partition
)

if(MSSM_BUILD_TESTS)
    add_subdirectory(tests)
endif()
