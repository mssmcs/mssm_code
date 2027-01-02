set(NAME "game3d")
# DEPENDS_ON: canvas3d static_mesh linmath image vec window game2d cgltf stbi obj_loader paths meshoptimizer
# MSSM_LIB_DESC: Shapes, objects and cameras for 3D games. Needs a back end with 3D: Vulkan or WebGPU.

find_package(Threads REQUIRED)

add_library(${NAME} STATIC
game3d.h
rotation.h rotation.cpp
model.h model.cpp
modelshapes.h modelshapes.cpp
modelfile.h modelfile.cpp
flatpictures.h flatpictures.cpp
matrix3d.h matrix3d.cpp
skeleton.h skeleton.cpp
animator.h animator.cpp
object3d.h object3d.cpp
modelcopies.h modelcopies.cpp
shapes3d.h shapes3d.cpp
moving.h
boxtree.h boxtree.cpp
ground.h ground.cpp
groundtriangles.h groundtriangles.cpp
walls.h walls.cpp
land.h land.cpp
orbitcamera.h orbitcamera.cpp
followcamera.h followcamera.cpp
firstpersoncamera.h firstpersoncamera.cpp
cameracontrols.h cameracontrols.cpp
pointing.h pointing.cpp
)

target_link_libraries(${NAME} PUBLIC canvas3d static_mesh mssm_linmath image_base mssm_vec mssm_window game2d
                              PRIVATE cgltf stbi obj_loader mssm_paths meshoptimizer Threads::Threads)

target_include_directories(${NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(${NAME} PROPERTIES LINKER_LANGUAGE CXX)

if(MSSM_BUILD_TESTS)
    add_subdirectory(tests)
endif()
