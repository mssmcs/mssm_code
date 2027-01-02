mssm_add_gtest(physics3d_tests
    SERIAL
    SOURCES
        world3d_test.cpp
        land3d_test.cpp
        player3d_test.cpp
        ${LIBRARY_ABSOLUTE_PATH}/game3d/tests/testloader.h
        ${LIBRARY_ABSOLUTE_PATH}/game3d/tests/expectnear.h
        ${LIBRARY_ABSOLUTE_PATH}/canvas_renderer/tests/softwarebackend.h
    LINK_LIBS
        physics3d
        canvas_renderer
)

target_include_directories(physics3d_tests PRIVATE
    ${LIBRARY_ABSOLUTE_PATH}/game3d/tests
    ${LIBRARY_ABSOLUTE_PATH}/canvas_renderer/tests
)

target_compile_definitions(physics3d_tests PRIVATE
    SHARED_FONTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../fonts/assets/fonts"
)
