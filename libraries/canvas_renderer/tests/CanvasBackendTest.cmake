# mssm_add_canvas_backend_tests(<target> [3D])
#
# Adds the drawing tests that every back end for canvas_renderer has to pass to its test program.
# The program has to define createOffscreenCanvas (see canvasbackendtest.h). Use 3D if the back
# end can draw in 3D too.
function(mssm_add_canvas_backend_tests target)
    cmake_parse_arguments(ARG "3D" "" "" ${ARGN})
    set(tests "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")

    target_sources(${target} PRIVATE "${tests}/canvasbackendtest.h" "${tests}/canvasbackend2d_test.cpp")
    if(ARG_3D)
        target_sources(${target} PRIVATE "${tests}/canvasbackend3d_test.cpp")
    endif()
    target_include_directories(${target} PRIVATE "${tests}")

    # In a folder of its own, because each back end can have different assets
    set_target_properties(${target} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/${target}_program")
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_directory "${tests}/../../fonts/assets/fonts" "$<TARGET_FILE_DIR:${target}>/assets/fonts"
        VERBATIM
    )
endfunction()
