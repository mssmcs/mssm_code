cmake_minimum_required(VERSION 3.22)

# SUPPORTS_OS_Windows
# SUPPORTS_OS_Linux

set(PROJECT_DESCRIPTION "Measures the longest frame while large files load, with Vulkan")
set(PROJECT_VERSION 0.0.1.0)
set(PROJECT_COMPANY_NAME "My Company")
set(PROJECT_COMPANY_NAMESPACE "com.mycompany")  # Reverse domain name notation

set(LIBRARIES mssm_graphics_vulk game3d)

# -----------  call ProjectInit.cmake before project()  ----------------
include(${CMAKE_SOURCE_DIR}/../libraries/cmake/ProjectInit.cmake)

add_executable(${PROJECT_NAME}
  ../loading_benchmark/main.cpp
)

target_compile_definitions(${PROJECT_NAME} PRIVATE
  BUILD_NAME="$<CONFIG>"
)

# -----------  call ProjectFinalize.cmake last thing ----------------
include(${CMAKE_SOURCE_DIR}/../libraries/cmake/ProjectFinalize.cmake)
