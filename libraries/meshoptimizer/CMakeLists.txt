set(NAME "meshoptimizer")

# Makes versions of a mesh with fewer triangles. https://github.com/zeux/meshoptimizer

set(COMMIT_HASH "4affad044571506a5724c9a6f15424f43e86f731") # v0.22

CPMAddPackage(
    NAME  meshoptimizer_source
    URL  https://github.com/zeux/meshoptimizer/archive/${COMMIT_HASH}.zip
    DOWNLOAD_ONLY TRUE
)

# The rest of it isn't used
add_library(${NAME} STATIC
${meshoptimizer_source_SOURCE_DIR}/src/allocator.cpp
${meshoptimizer_source_SOURCE_DIR}/src/indexgenerator.cpp
${meshoptimizer_source_SOURCE_DIR}/src/simplifier.cpp
)

target_include_directories(${NAME} SYSTEM PUBLIC ${meshoptimizer_source_SOURCE_DIR}/src)
set_target_properties(${NAME} PROPERTIES LINKER_LANGUAGE CXX)
