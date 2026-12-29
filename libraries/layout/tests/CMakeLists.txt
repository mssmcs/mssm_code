mssm_add_gtest(layout_sizebound_tests
    SOURCES
        sizebound_test.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/../sizebound.cpp
)

mssm_add_gtest(window_event_mask_tests
    SOURCES
        event_mouse_test.cpp
    LINK_LIBS
        mssm_window
)

mssm_add_gtest(widgets_tests
    SERIAL
    SOURCES
        widgets_test.cpp
        ${LIBRARY_ABSOLUTE_PATH}/canvas_renderer/tests/softwarebackend.h
    LINK_LIBS
        layout
        canvas_renderer
)

target_include_directories(widgets_tests PRIVATE
    ${LIBRARY_ABSOLUTE_PATH}/canvas_renderer/tests
)

target_compile_definitions(widgets_tests PRIVATE
    SHARED_FONTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../fonts/assets/fonts"
    SKINS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../assets/skins"
)
