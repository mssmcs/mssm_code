include("${CMAKE_CURRENT_SOURCE_DIR}/../../canvas_renderer/tests/CanvasBackendTest.cmake")

mssm_add_gtest(webgpu_tests
    SERIAL
    SOURCES
        webgpu_test.cpp
        webgpu_offscreencanvas.cpp
        webgpu_window_test.cpp
        webgpu_lasting_backend_test.cpp
        sleep_notice_test.cpp
        offscreenimage.h
    LINK_LIBS
        mssm_webgpu
    LIBRARY_DLLS
        mssm_wgpu_native
)

mssm_add_canvas_backend_tests(webgpu_tests 3D)
