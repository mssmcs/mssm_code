set(NAME "vulk")

CPMAddPackage(
    NAME  Vulkan-Headers
    GIT_REPOSITORY  https://github.com/KhronosGroup/Vulkan-Headers.git
    GIT_TAG v1.3.298
    GIT_SHALLOW     TRUE
    EXCLUDE_FROM_ALL TRUE
    # We only use the C headers. The optional C++ module (on by default with GCC 14+)
    # makes CMake fail with generators that lack module support, like MinGW Makefiles.
    OPTIONS "VULKAN_HEADERS_ENABLE_MODULE OFF"
)

CPMAddPackage(
    NAME  Volk
    GIT_REPOSITORY https://github.com/zeux/volk.git
    GIT_TAG 1.3.295
    GIT_SHALLOW     TRUE
    EXCLUDE_FROM_ALL TRUE
    # DOWNLOAD_ONLY   TRUE
)

add_library(Volk INTERFACE)

target_include_directories(
    Volk
    INTERFACE
    $<BUILD_INTERFACE:${Volk_SOURCE_DIR}>
    $<INSTALL_INTERFACE:${Volk_SOURCE_DIR}>
)

# https://github.com/StableCoder/cmake-scripts?tab=readme-ov-file#glsl-shader-file-targeted-compilationglsl-shaderscmake

# include(${PROJECT_SOURCE_DIR}/cmake/glsl-shaders.cmake)

# include(${PROJECT_SOURCE_DIR}/cmake/StaticAnalyzers.cmake)

add_library(${NAME} STATIC

vulkinstance.h vulkinstance.cpp
vulkdevice.h vulkdevice.cpp
vulkutil.h
vk_enum_string_helper.h

vulkmemory.h vulkmemory.cpp
vulkbuffer.h vulkbuffer.cpp
vulkcommandbuffers.h vulkcommandbuffers.cpp
vulkimageview.h vulkimageview.cpp
vulkshaders.h vulkshaders.cpp

vulkabstractwindow.h vulkabstractwindow.cpp
vulksurface.h vulksurface.cpp
vulkswapchain.h vulkswapchain.cpp
)

target_include_directories(${NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} )
set_target_properties(${NAME} PROPERTIES LINKER_LANGUAGE CXX)

target_link_libraries(${NAME} PUBLIC 
Vulkan::Headers
Volk
)

# Platform-specific definitions
if(WIN32)
    # Windows-specific macro for Vulkan
    target_compile_definitions(${NAME} PUBLIC VK_USE_PLATFORM_WIN32_KHR)
elseif(UNIX AND NOT APPLE)
    # Linux-specific macro for Vulkan (X11 is most common, but can also be XCB)
    target_compile_definitions(${NAME} PUBLIC VK_USE_PLATFORM_XCB_KHR)
elseif(APPLE)
    # macOS-specific macro for Vulkan
    target_compile_definitions(${NAME} PUBLIC VK_USE_PLATFORM_MACOS_MVK)
endif()
