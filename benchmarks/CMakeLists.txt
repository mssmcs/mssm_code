cmake_minimum_required(VERSION 3.22)

get_filename_component(MSSM_BUNDLE_NAME "${CMAKE_CURRENT_LIST_DIR}" NAME)
string(REPLACE " " "_" MSSM_BUNDLE_NAME "${MSSM_BUNDLE_NAME}")
project(${MSSM_BUNDLE_NAME} LANGUAGES CXX C)

# Vulkan's shaders can't be compiled without this
find_program(GLSLANGVALIDATOR_EXE "glslangValidator")
if(NOT GLSLANGVALIDATOR_EXE)
    message(STATUS "glslangValidator was not found, so the programs that use Vulkan are left out. It comes with the Vulkan SDK.")
    set(MSSM_AGGREGATE_EXCLUDE_SUBDIRS vulkan_benchmark vulkan_loading_benchmark frame_pacing)
endif()

include("${CMAKE_CURRENT_SOURCE_DIR}/../libraries/cmake/MssmAggregateRoot.cmake")
