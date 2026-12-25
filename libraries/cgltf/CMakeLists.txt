set(NAME "cgltf")

# Reads glTF model files. https://github.com/jkuhlmann/cgltf

set(COMMIT_HASH "360db1a95480fe102ae9c69b27c5d101167ff5ba") # v1.15

CPMAddPackage(
    NAME  cgltf_source
    URL  https://github.com/jkuhlmann/cgltf/archive/${COMMIT_HASH}.zip
    DOWNLOAD_ONLY TRUE
)

add_library(${NAME} STATIC
cgltf_impl.cpp
)

target_include_directories(${NAME} SYSTEM PUBLIC ${cgltf_source_SOURCE_DIR})
set_target_properties(${NAME} PROPERTIES LINKER_LANGUAGE CXX)
