mssm_add_gtest(webgpu_tests
    SERIAL
    SOURCES
        webgpu_test.cpp
        webgpu_canvas_test.cpp
        webgpu_window_test.cpp
        offscreenimage.h
    LINK_LIBS
        mssm_webgpu
    LIBRARY_DLLS
        mssm_wgpu_native
)

target_compile_definitions(webgpu_tests PRIVATE
    SHARED_FONTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../fonts/assets/fonts"
)
