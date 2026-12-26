set(NAME "print_compat")

# Explicitly declare header files so they show up in IDEs
set(HEADER_FILES
    print_compat.h
)

# Check for C++23 print support. MinGW has it in GCC 14 and later, but the program has to link
# stdc++exp to use it. (The checks use CMAKE_CXX_STANDARD, like the rest of the build.)
include(CheckCXXSourceCompiles)
include(CMakePushCheckState)
set(_mssm_print_test "
    #include <print>
    int main() {
        std::print(\"Hello, {}\", \"World\");
        return 0;
    }
")
check_cxx_source_compiles("${_mssm_print_test}" HAS_CPP23_PRINT)
if(NOT HAS_CPP23_PRINT)
    cmake_push_check_state()
    list(APPEND CMAKE_REQUIRED_LIBRARIES stdc++exp)
    check_cxx_source_compiles("${_mssm_print_test}" HAS_CPP23_PRINT_IN_STDCXXEXP)
    cmake_pop_check_state()
endif()

# Create the print_compat library with explicit headers
add_library(${NAME} INTERFACE ${HEADER_FILES})
target_include_directories(${NAME} INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

# Set compiler flags
target_compile_features(${NAME} INTERFACE cxx_std_23)

# IMPORTANT: Pass the detected value to the code
if(HAS_CPP23_PRINT OR HAS_CPP23_PRINT_IN_STDCXXEXP)
    message(STATUS "Using native C++23 print/println")
    target_compile_definitions(${NAME} INTERFACE HAS_CPP23_PRINT=1)
    if(HAS_CPP23_PRINT_IN_STDCXXEXP)
        target_link_libraries(${NAME} INTERFACE stdc++exp)
    endif()
else()
    message(STATUS "C++23 print/println not available, using fmt library as fallback")
    target_compile_definitions(${NAME} INTERFACE HAS_CPP23_PRINT=0)
endif()

# fmt comes with every compiler, even if print doesn't need it. Otherwise a project that includes
# <fmt/format.h> would only build with the compilers that need the fallback.
CPMAddPackage(
    NAME fmt
    GIT_REPOSITORY https://github.com/fmtlib/fmt.git
    GIT_TAG 12.2.1
    GIT_SHALLOW TRUE
    EXCLUDE_FROM_ALL TRUE
)
target_link_libraries(${NAME} INTERFACE fmt::fmt)

if(MSSM_BUILD_TESTS)
    add_subdirectory(tests)
endif()
