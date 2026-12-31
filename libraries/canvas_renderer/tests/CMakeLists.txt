mssm_add_gtest(canvas_renderer_tests
    SERIAL
    SOURCES
        canvasrenderer_test.cpp
        canvasimageloader_test.cpp
        canvasrenderer3d_test.cpp
        frametimes_test.cpp
        loading_test.cpp
        softwarebackend.h
        testshapes.h
    LINK_LIBS
        canvas_renderer
)

target_compile_definitions(canvas_renderer_tests PRIVATE
    SHARED_FONTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../fonts/assets/fonts"
)
