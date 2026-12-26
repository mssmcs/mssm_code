# mssm_add_graphics_window_test(<target> <graphics library>)
#
# Builds graphics_window_test.cpp for one graphics back end. It looks at the screen with X11, so
# it's only for Linux. Without a screen the tests are skipped (use xvfb-run).
function(mssm_add_graphics_window_test target library)
    find_package(X11)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR NOT X11_FOUND)
        return()
    endif()
    set(tests "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")

    # SERIAL, because they count the windows and use the same file
    mssm_add_gtest(${target}
        SERIAL
        SOURCES
            ${tests}/graphics_window_test.cpp
        LINK_LIBS
            ${library}
            X11::X11
    )

    # In a folder of its own, because each back end has different assets
    set(folder "${CMAKE_CURRENT_BINARY_DIR}/${target}_program")
    set_target_properties(${target} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${folder}")
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_directory "${tests}/../../fonts/assets/fonts" "$<TARGET_FILE_DIR:${target}>/assets/fonts"
        VERBATIM
    )
endfunction()
