mssm_add_gtest(physics2d_tests
    SERIAL
    SOURCES
        world2d_test.cpp
        tileoutline_test.cpp
        ${LIBRARY_ABSOLUTE_PATH}/game2d/tests/game2dfixture.h
        ${LIBRARY_ABSOLUTE_PATH}/canvas_renderer/tests/softwarebackend.h
    LINK_LIBS
        physics2d
        canvas_renderer
)

target_include_directories(physics2d_tests PRIVATE
    ${LIBRARY_ABSOLUTE_PATH}/game2d/tests
    ${LIBRARY_ABSOLUTE_PATH}/canvas_renderer/tests
)

target_compile_definitions(physics2d_tests PRIVATE
    SHARED_FONTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../fonts/assets/fonts"
)
