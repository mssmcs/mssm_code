include("${CMAKE_CURRENT_SOURCE_DIR}/../../mssm_graphics/tests/GraphicsWindowTest.cmake")

mssm_add_graphics_window_test(vulkan_window_tests mssm_graphics_vulk)
if(TARGET vulkan_window_tests)
    target_compile_definitions(vulkan_window_tests PRIVATE TEST_VULKAN TEST_TIME_STATS)
endif()
