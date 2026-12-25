cmake_minimum_required(VERSION 3.22)

# SUPPORTS_OS_Windows
# SUPPORTS_OS_Linux
# SUPPORTS_OS_Darwin

# Checks that an app gets the assets of its libraries, and that its own files are used instead.
# Its own assets/fonts/LICENSE.txt has the same name as one in the fonts library.

set(LIBRARIES fonts)

include(${CMAKE_SOURCE_DIR}/../libraries/cmake/ProjectInit.cmake)

add_executable(${PROJECT_NAME}
  main.cpp
)

include(${CMAKE_SOURCE_DIR}/../libraries/cmake/ProjectFinalize.cmake)

add_test(NAME library_assets COMMAND ${PROJECT_NAME})
