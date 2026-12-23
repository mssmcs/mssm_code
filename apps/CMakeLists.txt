cmake_minimum_required(VERSION 3.22)

# Show FetchContent progress in direct CMake and Qt Creator logs.
if(NOT DEFINED FETCHCONTENT_QUIET)
    set(FETCHCONTENT_QUIET OFF CACHE BOOL "Show FetchContent progress output")
endif()

get_filename_component(MSSM_BUNDLE_NAME "${CMAKE_CURRENT_LIST_DIR}" NAME)
string(REPLACE " " "_" MSSM_BUNDLE_NAME "${MSSM_BUNDLE_NAME}")
project(${MSSM_BUNDLE_NAME} LANGUAGES CXX C)

# Add subdirectories that should be excluded from the build
set(MSSM_AGGREGATE_EXCLUDE_SUBDIRS

)

include("${CMAKE_CURRENT_SOURCE_DIR}/../libraries/cmake/MssmAggregateRoot.cmake")
