set(NAME "physics3d")
# DEPENDS_ON: game3d linmath vec jolt
# MSSM_LIB_DESC: Things that fall, roll, stack and tip over, for 3D games

add_library(${NAME} STATIC
physics3d.h
world3d.h world3d.cpp
body3d.h body3d.cpp
player3d.h player3d.cpp
solidland.h solidland.cpp
physics3dinternal.h
)

# Jolt is private, because an app that used it too would have to be compiled with its settings
target_link_libraries(${NAME} PUBLIC game3d mssm_linmath mssm_vec PRIVATE jolt)

target_include_directories(${NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(${NAME} PROPERTIES LINKER_LANGUAGE CXX)

if(MSSM_BUILD_TESTS)
    add_subdirectory(tests)
endif()
