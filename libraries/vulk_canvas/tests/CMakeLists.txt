include("${CMAKE_CURRENT_SOURCE_DIR}/../../canvas_renderer/tests/CanvasBackendTest.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/VulkanTestShaders.cmake")

find_program(GLSLANGVALIDATOR_EXE "glslangValidator")
if(NOT GLSLANGVALIDATOR_EXE)
    message(STATUS "glslangValidator was not found, so there are no tests for vulk_canvas")
    return()
endif()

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
