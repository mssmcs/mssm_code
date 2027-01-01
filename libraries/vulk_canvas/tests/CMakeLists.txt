include("${CMAKE_CURRENT_SOURCE_DIR}/../../canvas_renderer/tests/CanvasBackendTest.cmake")

mssm_add_gtest(vulkan_canvas_tests
    SERIAL
    SOURCES
        vulk_offscreencanvas.h
        vulk_offscreencanvas.cpp
        vulkcanvasbackend_test.cpp
    LINK_LIBS
        vulk_canvas
)

mssm_add_canvas_backend_tests(vulkan_canvas_tests 3D)
