mssm_add_gtest(webgpu_tests
    SOURCES
        webgpu_test.cpp
    LINK_LIBS
        mssm_webgpu
    LIBRARY_DLLS
        mssm_wgpu_native
)
