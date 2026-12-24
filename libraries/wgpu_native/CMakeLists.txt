set(NAME "mssm_wgpu_native")

# wgpu-native: a ready-built WebGPU library that runs on D3D12, Vulkan or Metal.
# https://github.com/gfx-rs/wgpu-native
#
# To update it, change the version and the SHA256 of each zip file below.
set(WGPU_NATIVE_VERSION "v29.0.1.1")

if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|ARM64|aarch64)$")
    set(_wgpu_arch "aarch64")
else()
    set(_wgpu_arch "x86_64")
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    if(MINGW)
        set(_wgpu_platform "windows-${_wgpu_arch}-gnu")
    else()
        set(_wgpu_platform "windows-${_wgpu_arch}-msvc")
    endif()
elseif(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    # AppleBuild.cmake can ask for a different architecture than this Mac's
    if(CMAKE_OSX_ARCHITECTURES STREQUAL "x86_64")
        set(_wgpu_arch "x86_64")
    elseif(CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
        set(_wgpu_arch "aarch64")
    endif()
    set(_wgpu_platform "macos-${_wgpu_arch}")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(_wgpu_platform "linux-${_wgpu_arch}")
else()
    set(_wgpu_platform "${CMAKE_SYSTEM_NAME}-${_wgpu_arch}")
endif()

set(_wgpu_sha256_windows-x86_64-gnu   d471e3614733c1d4ddd61bfd19868356477d0d37bf531bf8c6cb64a7f579bd2a)
set(_wgpu_sha256_windows-x86_64-msvc  7e67d7445c42aeb85e30f88930fd8d7d83ee769e3390aeb1ada75ebf3cf78132)
set(_wgpu_sha256_windows-aarch64-msvc 4a876421a8c1e5fe72f849b3722214280fe485cb1c56f77f8b0c82414be5b29f)
set(_wgpu_sha256_macos-aarch64        a5797a37b1adf720bcd5dcffb291edbbd5b7b14be0a3874c28e6393a655a7a3e)
set(_wgpu_sha256_macos-x86_64         8e2f7378548ddd0e2cf21e7d864dda46e953f0af724855a33778b85ead206d41)
set(_wgpu_sha256_linux-aarch64        015fcdf1dbae82e614a783cc38017e5399ae0927a889fe9b69c9b664bc61b47a)
set(_wgpu_sha256_linux-x86_64         95a4d90c071005a98d03eab348beaa6b07e16eb00d1dcdb9f8348f75eb97ec5a)

if(NOT DEFINED _wgpu_sha256_${_wgpu_platform})
    message(FATAL_ERROR "wgpu_native: no wgpu-native download is set up for ${_wgpu_platform}")
endif()

CPMAddPackage(
    NAME  wgpu_native
    URL   https://github.com/gfx-rs/wgpu-native/releases/download/${WGPU_NATIVE_VERSION}/wgpu-${_wgpu_platform}-release.zip
    URL_HASH SHA256=${_wgpu_sha256_${_wgpu_platform}}
    DOWNLOAD_ONLY TRUE
)

if(WIN32)
    # The DLL has to be next to the executable: see mssm_copy_library_dll()
    add_library(${NAME} SHARED IMPORTED GLOBAL)
    if(MINGW)
        set(_wgpu_import_library "libwgpu_native.dll.a")
    else()
        set(_wgpu_import_library "wgpu_native.dll.lib")
    endif()
    set_target_properties(${NAME} PROPERTIES
        IMPORTED_LOCATION "${wgpu_native_SOURCE_DIR}/lib/wgpu_native.dll"
        IMPORTED_IMPLIB "${wgpu_native_SOURCE_DIR}/lib/${_wgpu_import_library}"
    )
else()
    add_library(${NAME} STATIC IMPORTED GLOBAL)
    set_target_properties(${NAME} PROPERTIES
        IMPORTED_LOCATION "${wgpu_native_SOURCE_DIR}/lib/libwgpu_native.a"
    )
    if(APPLE)
        target_link_libraries(${NAME} INTERFACE
            "-framework CoreFoundation"
            "-framework CoreGraphics"
            "-framework Foundation"
            "-framework IOKit"
            "-framework Metal"
            "-framework QuartzCore"
            objc)
    else()
        find_package(Threads REQUIRED)
        target_link_libraries(${NAME} INTERFACE Threads::Threads ${CMAKE_DL_LIBS} m)
    endif()
endif()

target_include_directories(${NAME} INTERFACE "${wgpu_native_SOURCE_DIR}/include")
