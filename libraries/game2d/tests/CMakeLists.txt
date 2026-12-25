mssm_add_gtest(game2d_tests
    SERIAL
    SOURCES
        shapes2d_test.cpp
        sprite_test.cpp
        camera2d_test.cpp
        tilemap_test.cpp
        timer_test.cpp
        game2dfixture.h
        ${LIBRARY_ABSOLUTE_PATH}/canvas_renderer/tests/softwarebackend.h
    LINK_LIBS
        game2d
        canvas_renderer
)

target_include_directories(game2d_tests PRIVATE
    ${LIBRARY_ABSOLUTE_PATH}/canvas_renderer/tests
)

target_compile_definitions(game2d_tests PRIVATE
    SHARED_FONTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../fonts/assets/fonts"
)
