mssm_add_gtest(http_tests
    SOURCES
        http_test.cpp
        testserver.cpp
        testserver.h
    LINK_LIBS
        http
        Threads::Threads
)

if(WIN32)
    target_link_libraries(http_tests PRIVATE ws2_32)
endif()
