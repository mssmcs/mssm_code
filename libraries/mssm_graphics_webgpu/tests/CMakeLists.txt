include("${CMAKE_CURRENT_SOURCE_DIR}/../../mssm_graphics/tests/GraphicsWindowTest.cmake")

mssm_add_graphics_window_test(webgpu_window_tests mssm_graphics_webgpu)
if(TARGET webgpu_window_tests)
    target_compile_definitions(webgpu_window_tests PRIVATE TEST_TIME_STATS)
endif()
