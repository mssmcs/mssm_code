include(${CMAKE_SOURCE_DIR}/../libraries/cmake/util.cmake)

# Assets for all platforms
# set(STATIC_ASSETS ${PROJECT_SOURCE_DIR}/assets/fonts/Manrope.ttf)

message("PROJECT_SOURCE_DIR: ${PROJECT_SOURCE_DIR}")
message("CMAKE_SOURCE_DIR: ${CMAKE_SOURCE_DIR}")
message("CMAKE_CURRENT_SOURCE_DIR: ${CMAKE_CURRENT_SOURCE_DIR}")

get_filename_component(MSSM_CODE_ROOT "${CMAKE_SOURCE_DIR}/.." ABSOLUTE)

if(EXISTS "${PROJECT_SOURCE_DIR}/assets/icons")
    # look for project level icons
    set(ASSETS_ICONS_SOURCE_FOLDER "${PROJECT_SOURCE_DIR}/assets/icons")
else()
    # revert to mssm_code icons
    set(ASSETS_ICONS_SOURCE_FOLDER "${MSSM_CODE_ROOT}/assets/icons")
endif()

if(EXISTS "${PROJECT_SOURCE_DIR}/packaging")
    # look for project level packaging info
    set(PROJECT_PACKAGING_SOURCE_FOLDER "${PROJECT_SOURCE_DIR}/packaging")
else()
    # revert to mssm_code packaging info
    set(PROJECT_PACKAGING_SOURCE_FOLDER "${MSSM_CODE_ROOT}/packaging")
endif()

# Multi-config generators (VS, Ninja Multi-Config) place the executable under
# RUNTIME_OUTPUT_DIRECTORY/<Config>/; single-config generators use RUNTIME_OUTPUT_DIRECTORY
# as-is. Match assets to the same layout so findAsset sees them next to the exe.
# CMAKE_CONFIGURATION_TYPES doesn't tell which one it is, because some libraries (OpenCV) set it
# in the cache of every build.
get_property(_MSSM_MULTI_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(_MSSM_MULTI_CONFIG)
    set(_MSSM_RUNTIME_CONFIG_SUBDIR "/$<CONFIG>")
else()
    set(_MSSM_RUNTIME_CONFIG_SUBDIR "")
endif()

# Set up the directory structure based on platform
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # Create a project-specific folder inside bin for Linux
    set_target_properties(${PROJECT_NAME} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/${PROJECT_NAME}"
    )

    set(TARGET_ASSET_DIR "${CMAKE_BINARY_DIR}/bin/${PROJECT_NAME}${_MSSM_RUNTIME_CONFIG_SUBDIR}/assets")
elseif(WIN32)
    # For Windows, create a project-specific folder structure similar to Linux
    set_target_properties(${PROJECT_NAME} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/${PROJECT_NAME}"
    )

    set(TARGET_ASSET_DIR "${CMAKE_BINARY_DIR}/${PROJECT_NAME}${_MSSM_RUNTIME_CONFIG_SUBDIR}/assets")
else()
    # For other platforms (like macOS)
    set(TARGET_ASSET_DIR "$<TARGET_FILE_DIR:${PROJECT_NAME}>/assets")
endif()

# Platform specific static assets
if (CMAKE_SYSTEM_NAME STREQUAL "Windows")
  target_sources(${PROJECT_NAME} PUBLIC
    ${STATIC_ASSETS}
    ${ASSETS_ICONS_SOURCE_FOLDER}/icon.ico
    ${PROJECT_PACKAGING_SOURCE_FOLDER}/Manifests/app.rc
    ${PROJECT_PACKAGING_SOURCE_FOLDER}/Manifests/App.manifest)
elseif (CMAKE_SYSTEM_NAME STREQUAL "Darwin")
  set(MACOSX_STATIC_ASSETS
    ${STATIC_ASSETS}
    ${ASSETS_ICONS_SOURCE_FOLDER}/icon.icns)
  target_sources(${PROJECT_NAME} PUBLIC ${MACOSX_STATIC_ASSETS})
elseif (CMAKE_SYSTEM_NAME STREQUAL "Linux")
  target_sources(${PROJECT_NAME} PRIVATE ${STATIC_ASSETS})
endif ()

# A project gets the files in its own assets folder, and the files in the assets folder of every
# library it uses (libraries/<library>/assets). If two of them have the same path and name, the
# project's own file is used. Between libraries, the one that comes first in LIBRARIES is used.
#
# Shaders in assets/vulkan are compiled in the build folder. Only the compiled ones go to the app.

set(_mssm_asset_names "") # path inside the assets folder, such as vulkan/font.frag.glsl
set(_mssm_asset_keys "")  # the same, but in lowercase where file names ignore case
set(_mssm_asset_files "") # where each one comes from

function(mssm_add_asset_folder folder)
    # CONFIGURE_DEPENDS notices added and removed files without running CMake again by hand
    file(GLOB_RECURSE names LIST_DIRECTORIES false RELATIVE "${folder}" CONFIGURE_DEPENDS "${folder}/*")
    foreach(name IN LISTS names)
        if(name MATCHES "(^|/)(\\.DS_Store|\\.gitignore)$")
            continue()
        endif()
        # Shaders used to be compiled next to their source, so old results can still be there
        if("vulkan" IN_LIST LIBRARIES AND name MATCHES "^vulkan/.*\\.glsl\\.spv$")
            continue()
        endif()

        set(key "${name}")
        if(WIN32 OR APPLE)
            string(TOLOWER "${key}" key)
        endif()
        list(FIND _mssm_asset_keys "${key}" index)
        if(index EQUAL -1)
            list(APPEND _mssm_asset_names "${name}")
            list(APPEND _mssm_asset_keys "${key}")
            list(APPEND _mssm_asset_files "${folder}/${name}")
        else()
            list(GET _mssm_asset_files ${index} used)
            message(STATUS "${PROJECT_NAME} uses ${used} instead of ${folder}/${name}")
        endif()
    endforeach()
    set(_mssm_asset_names "${_mssm_asset_names}" PARENT_SCOPE)
    set(_mssm_asset_keys "${_mssm_asset_keys}" PARENT_SCOPE)
    set(_mssm_asset_files "${_mssm_asset_files}" PARENT_SCOPE)
endfunction()

mssm_add_asset_folder("${PROJECT_SOURCE_DIR}/assets")
foreach(_mssm_library IN LISTS LIBRARIES)
    if(IS_DIRECTORY "${LIBRARY_ABSOLUTE_PATH}/${_mssm_library}/assets")
        mssm_add_asset_folder("${LIBRARY_ABSOLUTE_PATH}/${_mssm_library}/assets")
    endif()
endforeach()

# Lists where each asset comes from. Everything is copied again when this changes, because a file
# that replaces another one can be older than the copy in the build folder.
set(_mssm_asset_list "${CMAKE_CURRENT_BINARY_DIR}/assets.txt")
string(REPLACE ";" "\n" _mssm_asset_list_content "${_mssm_asset_files}")
file(GENERATE OUTPUT "${_mssm_asset_list}" CONTENT "${_mssm_asset_list_content}\n")

set(_mssm_asset_outputs "")

foreach(_mssm_name _mssm_file IN ZIP_LISTS _mssm_asset_names _mssm_asset_files)
    get_filename_component(_mssm_folder "${_mssm_name}" DIRECTORY)

    # Show the file in the IDE, but don't compile it
    # (wavefront obj mesh files were being treated as compiled files to be linked)
    set_source_files_properties("${_mssm_file}" PROPERTIES HEADER_FILE_ONLY TRUE)
    target_sources(${PROJECT_NAME} PRIVATE "${_mssm_file}")
    source_group("Assets/${_mssm_folder}" FILES "${_mssm_file}")

    if("vulkan" IN_LIST LIBRARIES AND _mssm_name MATCHES "^vulkan/.*\\.glsl$")
        find_program(GLSLANGVALIDATOR_EXE "glslangValidator")
        if(NOT GLSLANGVALIDATOR_EXE)
            message(FATAL_ERROR "Can't compile the Vulkan shaders, because glslangValidator was not found. It comes with the Vulkan SDK.")
        endif()

        set(_mssm_spv "${CMAKE_CURRENT_BINARY_DIR}/shaders/${_mssm_name}.spv")
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/shaders/${_mssm_folder}")
        add_custom_command(
            OUTPUT "${_mssm_spv}"
            DEPENDS "${_mssm_file}" "${_mssm_asset_list}"
            COMMAND "${GLSLANGVALIDATOR_EXE}" --target-env vulkan1.1 -V -g "${_mssm_file}" -o "${_mssm_spv}"
            COMMENT "Compile shader ${_mssm_name}"
            VERBATIM
        )
        set(_mssm_file "${_mssm_spv}")
        set(_mssm_name "${_mssm_name}.spv")
    endif()

    # For the package/installer
    install(FILES "${_mssm_file}" DESTINATION "assets/${_mssm_folder}" COMPONENT ${PROJECT_NAME})

    if(APPLE)
        # Goes inside the app package (under Resources)
        target_sources(${PROJECT_NAME} PRIVATE "${_mssm_file}")
        set_property(SOURCE "${_mssm_file}" PROPERTY MACOSX_PACKAGE_LOCATION "Resources/${_mssm_folder}")
    else()
        # Goes next to the program, so that it can run from the IDE
        set(_mssm_output "${TARGET_ASSET_DIR}/${_mssm_name}")
        add_custom_command(
            OUTPUT "${_mssm_output}"
            DEPENDS "${_mssm_file}" "${_mssm_asset_list}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${TARGET_ASSET_DIR}/${_mssm_folder}"
            COMMAND "${CMAKE_COMMAND}" -E copy "${_mssm_file}" "${_mssm_output}"
            COMMENT "Copy asset ${_mssm_name}"
            VERBATIM
        )
        list(APPEND _mssm_asset_outputs "${_mssm_output}")
    endif()
endforeach()

if(_mssm_asset_outputs)
    add_custom_target(${PROJECT_NAME}_mssm_assets DEPENDS ${_mssm_asset_outputs})
    add_dependencies(${PROJECT_NAME} ${PROJECT_NAME}_mssm_assets)
endif()
