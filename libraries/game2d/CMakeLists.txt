set(NAME "game2d")
# DEPENDS_ON: canvas2d image vec
# MSSM_LIB_DESC: Sprites, collisions, cameras, tile maps and timers for 2D games

add_library(${NAME} STATIC
game2d.h
shapes2d.h shapes2d.cpp
spritesheet.h spritesheet.cpp
sprite.h sprite.cpp
camera2d.h camera2d.cpp
tilemap.h tilemap.cpp
timer.h timer.cpp
)

target_link_libraries(${NAME} PUBLIC canvas2d image_base mssm_vec)

target_include_directories(${NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(${NAME} PROPERTIES LINKER_LANGUAGE CXX)

if(MSSM_BUILD_TESTS)
    add_subdirectory(tests)
endif()
