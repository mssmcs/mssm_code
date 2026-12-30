set(NAME "stbi")
# DEPENDS_ON: image

set(COMMIT_HASH "5c205738c191bcb0abc65c4febfa9bd25ff35234")

CPMAddPackage(
    NAME  stb
    URL  https://github.com/nothings/stb/archive/${COMMIT_HASH}.zip
    # GIT_SHALLOW     TRUE
    EXCLUDE_FROM_ALL TRUE
)

add_library(stb INTERFACE)

target_include_directories(
    stb
    INTERFACE
    $<BUILD_INTERFACE:${stb_SOURCE_DIR}>
    $<INSTALL_INTERFACE:${stb_SOURCE_DIR}>
)

# include(${PROJECT_SOURCE_DIR}/cmake/StaticAnalyzers.cmake)

add_library(${NAME} STATIC
stbi_impl.cpp
picturefile.h
picturefile.cpp
)

# With -O2, GCC 15.2 skips every second row of a .hdr file that isn't compressed. GCC 15.1 and 16.2
# don't. This makes loading a JPEG about a third slower, so the others don't get it.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 15.2 AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 16)
    set_source_files_properties(stbi_impl.cpp PROPERTIES COMPILE_OPTIONS -fno-expensive-optimizations)
endif()

target_link_libraries(${NAME} PUBLIC stb image_base)
set_target_properties(${NAME} PROPERTIES LINKER_LANGUAGE CXX)

target_include_directories(${NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

