include("${CMAKE_CURRENT_SOURCE_DIR}/../../canvas_renderer/tests/CanvasBackendTest.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/VulkanTestShaders.cmake")

find_program(GLSLANGVALIDATOR_EXE "glslangValidator")
if(NOT GLSLANGVALIDATOR_EXE)
    message(STATUS "glslangValidator was not found, so there are no tests for vulk_canvas")
    return()
endif()

# Both back ends have to pass the same tests. SharedVulkan is the one with the drawing code in gpu_canvas.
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
mssm_add_vulkan_test_shaders(vulkan_canvas_tests)

mssm_add_gtest(shared_vulkan_canvas_tests
    SERIAL
    PREFIX SharedVulkan.
    SOURCES
        vulk_offscreencanvas.h
        vulk_offscreencanvas.cpp
        vulkcanvasbackend_test.cpp
    LINK_LIBS
        vulk_canvas
)
target_compile_definitions(shared_vulkan_canvas_tests PRIVATE SHARED_RENDERER)
mssm_add_canvas_backend_tests(shared_vulkan_canvas_tests 3D)
