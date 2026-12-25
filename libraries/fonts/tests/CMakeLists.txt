mssm_add_gtest(fonts_tests
    SERIAL
    SOURCES
        fontset_test.cpp
        textrenderer_test.cpp
    LINK_LIBS
        mssm_fonts
)

target_compile_definitions(fonts_tests PRIVATE
    SHARED_FONTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../fonts/assets/fonts"
)
