

# Link this "library" to use the warnings specified in CompilerWarnings.cmake.
# add_library(project_warnings INTERFACE)
include(${CMAKE_SOURCE_DIR}/../libraries/cmake/CompilerWarnings.cmake)
set_project_warnings(${PROJECT_NAME})

# message("Calling processProjectLibraries.cmake")

include(${CMAKE_SOURCE_DIR}/../libraries/cmake/processProjectLibraries.cmake)

# wgpu_native is the one library that comes as a DLL on Windows
if("wgpu_native" IN_LIST LIBRARIES)
    include(${CMAKE_SOURCE_DIR}/../libraries/cmake/MssmWindowsRuntime.cmake)
    mssm_copy_library_dll(${PROJECT_NAME} mssm_wgpu_native)
endif()

include( InstallRequiredSystemLibraries )

include(${CMAKE_SOURCE_DIR}/../libraries/cmake/AppAssets.cmake)
include(${CMAKE_SOURCE_DIR}/../libraries/cmake/Packaging.cmake)

if (MSVC) 
  target_link_options(${PROJECT_NAME} PRIVATE $<$<CONFIG:RELWITHDEBINFO>:/PROFILE>)
endif()

# Runs the app for a few frames. The test fails if the app crashes, stops with an error or hangs.
# Only apps with a window can close by themselves (see CoreWindow::setCloseAfterFrames).
if(MSSM_TEST_RUN_APPS AND "window" IN_LIST LIBRARIES)
    add_test(NAME "run_${PROJECT_NAME}"
        COMMAND ${PROJECT_NAME}
        WORKING_DIRECTORY "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
    )
    # An app that is slow without a graphics card can set MSSM_TEST_FRAMES to a smaller number
    if(NOT DEFINED MSSM_TEST_FRAMES)
        set(MSSM_TEST_FRAMES 30)
    endif()
    # The label lets ctest leave out a back end (ctest -LE nanovg) on a computer that can't show it
    set(_mssm_back_end "${LIBRARIES}")
    list(FILTER _mssm_back_end INCLUDE REGEX "^mssm_graphics_")
    set_tests_properties("run_${PROJECT_NAME}" PROPERTIES
        LABELS "${_mssm_back_end}"
        ENVIRONMENT "MSSM_CLOSE_AFTER_FRAMES=${MSSM_TEST_FRAMES}"
        FAIL_REGULAR_EXPRESSION "WebGPU error" # these are printed, but don't stop the app
        TIMEOUT 120
    )
endif()
