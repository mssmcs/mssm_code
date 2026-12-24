mssm_add_gtest(webgpu_tests
    SOURCES
        webgpu_test.cpp
    LINK_LIBS
        mssm_webgpu
)

mssm_copy_library_dll(webgpu_tests mssm_wgpu_native)
