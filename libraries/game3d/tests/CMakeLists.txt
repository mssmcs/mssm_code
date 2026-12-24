mssm_add_gtest(game3d_tests
    SERIAL
    SOURCES
        rotation_test.cpp
        modelshapes_test.cpp
        object3d_test.cpp
        orbitcamera_test.cpp
        followcamera_test.cpp
        shapes3d_test.cpp
        modelfile_test.cpp
        testloader.h
        expectnear.h
        ${LIBRARY_ABSOLUTE_PATH}/canvas_renderer/tests/softwarebackend.h
    LINK_LIBS
        game3d
        canvas_renderer
)

target_include_directories(game3d_tests PRIVATE
    ${LIBRARY_ABSOLUTE_PATH}/canvas_renderer/tests
)

target_compile_definitions(game3d_tests PRIVATE
    SHARED_FONTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../../assets/fonts"
)
