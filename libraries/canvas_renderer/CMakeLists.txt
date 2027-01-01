set(NAME "canvas_renderer")
# DEPENDS_ON: canvas3d canvas2d static_mesh linmath color vec fonts image poly_partition stbi meshoptimizer

find_package(Threads REQUIRED)

add_library(${NAME} STATIC
    canvasbackend.h
    canvasrenderer.h
    canvasrenderer.cpp
    canvasimageloader.h
    canvasimageloader.cpp
    canvasmeshloader.h
    canvasmeshloader.cpp
    canvasrenderer3d.cpp
    meshsimplifier.h
    meshsimplifier.cpp
    frametimes.h
    frametimes.cpp
    detailmarkers.h
    detailmarkers.cpp
)

target_include_directories(${NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(${NAME} PROPERTIES LINKER_LANGUAGE CXX)

target_link_libraries(${NAME} PUBLIC
    canvas3d
    canvas2d
    static_mesh
    mssm_linmath
    mssm_color
    mssm_vec
    mssm_fonts
    image_base
    poly_partition
    stbi
PRIVATE
    meshoptimizer
    Threads::Threads
)

if(MSSM_BUILD_TESTS)
    add_subdirectory(tests)
endif()
