set(NAME "jolt")

# The Jolt physics engine. https://github.com/jrouwe/JoltPhysics
#
# Most apps should use physics3d instead, which has it inside.

set(COMMIT_HASH "cf16769bb0ede9c45d57d06068ff0689e9702f5c") # v5.7.0

CPMAddPackage(
    NAME  jolt_source
    URL  https://github.com/jrouwe/JoltPhysics/archive/${COMMIT_HASH}.zip
    DOWNLOAD_ONLY TRUE
)

# Jolt's own CMake files change settings that the other libraries need, so this doesn't use them.
# What's left out are shaders, which only the simulation of hair needs.
file(GLOB_RECURSE JOLT_FILES CONFIGURE_DEPENDS ${jolt_source_SOURCE_DIR}/Jolt/*.cpp)
list(FILTER JOLT_FILES EXCLUDE REGEX "/Jolt/(Compute/(CPU|DX12|MTL|VK)|Shaders)/")

add_library(${NAME} STATIC ${JOLT_FILES})

target_include_directories(${NAME} SYSTEM PUBLIC ${jolt_source_SOURCE_DIR})
target_precompile_headers(${NAME} PRIVATE ${jolt_source_SOURCE_DIR}/Jolt/Jolt.h)
target_compile_definitions(${NAME} PUBLIC JPH_OBJECT_LAYER_BITS=16)
set_target_properties(${NAME} PROPERTIES LINKER_LANGUAGE CXX)

# GCC for Windows doesn't align the stack for AVX, so AVX code crashes there, mostly in debug
# builds. https://gcc.gnu.org/bugzilla/show_bug.cgi?id=54412
#
# AVX isn't faster here, so every compiler uses SSE 4.2 instead. ARM processors, such as those in
# newer Macs, have their own instructions, and Jolt uses them without any settings.
string(TOLOWER "${CMAKE_OSX_ARCHITECTURES};${CMAKE_SYSTEM_PROCESSOR}" PROCESSORS)
if(NOT PROCESSORS MATCHES "arm|aarch64")
    target_compile_definitions(${NAME} PUBLIC JPH_USE_SSE4_1 JPH_USE_SSE4_2)
    if(NOT MSVC)
        target_compile_options(${NAME} PUBLIC -msse4.2 -mpopcnt)
    endif()
endif()

if(NOT MSVC)
    # Without this, the compiler can combine a multiplication and an addition, which makes some of
    # Jolt's collisions less exact
    target_compile_options(${NAME} PRIVATE -ffp-contract=off)
endif()
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(${NAME} PUBLIC -Wno-psabi) # a note about old versions of GCC
    target_compile_options(${NAME} PRIVATE -Wno-stringop-overflow) # it warns about code that's fine
endif()

find_package(Threads REQUIRED)
target_link_libraries(${NAME} PUBLIC Threads::Threads)
