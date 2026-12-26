include("${CMAKE_CURRENT_SOURCE_DIR}/../../mssm_graphics/tests/GraphicsWindowTest.cmake")

find_program(GLSLANGVALIDATOR_EXE "glslangValidator")
if(NOT GLSLANGVALIDATOR_EXE)
    message(STATUS "glslangValidator was not found, so there are no tests for mssm_graphics_vulk")
    return()
endif()

mssm_add_graphics_window_test(vulkan_window_tests mssm_graphics_vulk)
if(NOT TARGET vulkan_window_tests)
    return()
endif()
target_compile_definitions(vulkan_window_tests PRIVATE TEST_VULKAN)

file(GLOB shaders CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/../../vulk_canvas/assets/vulkan/*.glsl")
set(folder "$<TARGET_FILE_DIR:vulkan_window_tests>/assets/vulkan")
add_custom_command(TARGET vulkan_window_tests POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${folder}" VERBATIM)
foreach(shader IN LISTS shaders)
    get_filename_component(name "${shader}" NAME)
    add_custom_command(TARGET vulkan_window_tests POST_BUILD
        COMMAND "${GLSLANGVALIDATOR_EXE}" --target-env vulkan1.1 -V "${shader}" -o "${folder}/${name}.spv" VERBATIM)
endforeach()
