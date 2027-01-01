# Helpers for GoogleTest targets in mssm_code library bundles.
# Requires googletest to be added to ALL_LIBRARIES before library subdirectories run.

include(GoogleTest)
include(${CMAKE_CURRENT_LIST_DIR}/MssmWindowsRuntime.cmake)

function(mssm_add_gtest target)
    # SERIAL: don't run these tests in parallel with others (for tests that share files)
    set(options SERIAL)
    # PREFIX: goes before the name of each test, for when another program has the same tests
    set(oneValueArgs PREFIX)
    # LIBRARY_DLLS: linked libraries whose DLL the test needs on Windows
    set(multiValueArgs SOURCES LINK_LIBS LIBRARY_DLLS)
    cmake_parse_arguments(ARG "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})

    if(NOT ARG_SOURCES)
        message(FATAL_ERROR "mssm_add_gtest(${target}) requires SOURCES")
    endif()

    add_executable(${target} ${ARG_SOURCES})

    target_link_libraries(${target} PRIVATE googletest_main)

    if(ARG_LINK_LIBS)
        target_link_libraries(${target} PRIVATE ${ARG_LINK_LIBS})
    endif()

    target_include_directories(${target} PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/..
        ${CMAKE_CURRENT_SOURCE_DIR}
    )

    set_target_properties(${target} PROPERTIES
        CXX_STANDARD 23
        CXX_STANDARD_REQUIRED ON
    )

    # In a folder of its own. Windows can't replace a DLL while a program uses it, so copying the
    # DLLs would fail if another test program in the same folder was running.
    set_target_properties(${target} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/${target}_program"
    )

    # These have to come before gtest_discover_tests, which runs the test after the build
    mssm_copy_mingw_runtime_dlls(${target})
    foreach(library IN LISTS ARG_LIBRARY_DLLS)
        mssm_copy_library_dll(${target} ${library})
    endforeach()

    # Listing the tests is the first time that the program starts. On Windows, that can take longer
    # than the usual 5 seconds while other programs are still being built.
    set(discovery_timeout 60)
    if(ARG_SERIAL)
        gtest_discover_tests(${target} TEST_PREFIX "${ARG_PREFIX}" DISCOVERY_TIMEOUT ${discovery_timeout} PROPERTIES RUN_SERIAL TRUE)
    else()
        gtest_discover_tests(${target} TEST_PREFIX "${ARG_PREFIX}" DISCOVERY_TIMEOUT ${discovery_timeout})
    endif()
endfunction()
