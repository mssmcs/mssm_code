set(NAME "physics2d")
# DEPENDS_ON: game2d canvas2d vec box2d
# MSSM_LIB_DESC: Things that fall, bounce, stack and tip over, for 2D games

add_library(${NAME} STATIC
physics2d.h
world2d.h world2d.cpp
body2d.h body2d.cpp
physicsinternal.h
tileoutline.h tileoutline.cpp
)

target_link_libraries(${NAME} PUBLIC game2d canvas2d mssm_vec box2d)

target_include_directories(${NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(${NAME} PROPERTIES LINKER_LANGUAGE CXX)

if(MSSM_BUILD_TESTS)
    add_subdirectory(tests)
endif()
