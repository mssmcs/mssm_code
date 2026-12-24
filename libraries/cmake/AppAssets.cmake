include(${CMAKE_SOURCE_DIR}/../libraries/cmake/util.cmake)

function(escape_cmake_path path result)
    # Escape parentheses with backslashes
    string(REGEX REPLACE "\\(" "\\\\(" escaped_path "${path}")
    string(REGEX REPLACE "\\)" "\\\\)" escaped_path "${escaped_path}")
    set(${result} "${escaped_path}" PARENT_SCOPE)
endfunction()

# Assets for all platforms
# set(STATIC_ASSETS ${PROJECT_SOURCE_DIR}/assets/fonts/Manrope.ttf)

message("PROJECT_SOURCE_DIR: ${PROJECT_SOURCE_DIR}")
message("CMAKE_SOURCE_DIR: ${CMAKE_SOURCE_DIR}")
message("CMAKE_CURRENT_SOURCE_DIR: ${CMAKE_CURRENT_SOURCE_DIR}")

get_filename_component(MSSM_CODE_ROOT "${CMAKE_SOURCE_DIR}/.." ABSOLUTE)

if(EXISTS "${PROJECT_SOURCE_DIR}/assets")
    # look for project level assets
    set(ASSETS_SOURCE_FOLDER "${PROJECT_SOURCE_DIR}/assets")
else()
    # revert to mssm_code assets
    set(ASSETS_SOURCE_FOLDER "${MSSM_CODE_ROOT}/assets")
endif()

if(EXISTS "${PROJECT_SOURCE_DIR}/assets/vulkan")
    # look for project level assets
    set(ASSETS_VULKAN_SOURCE_FOLDER "${PROJECT_SOURCE_DIR}/assets/vulkan")
    set(ASSETS_VULKAN_PARENT_FOLDER "${PROJECT_SOURCE_DIR}/assets")
else()
    # revert to mssm_code assets
    set(ASSETS_VULKAN_SOURCE_FOLDER "${MSSM_CODE_ROOT}/assets/vulkan")
    set(ASSETS_VULKAN_PARENT_FOLDER "${MSSM_CODE_ROOT}/assets")
endif()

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
if(CMAKE_CONFIGURATION_TYPES)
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
  target_sources(${PROJECT_NAME} PUBLIC ${MACOSX_STATIC_ASSETS} ${ASSETS})
elseif (CMAKE_SYSTEM_NAME STREQUAL "Linux")
  target_sources(${PROJECT_NAME} PRIVATE ${STATIC_ASSETS})
endif ()

if(EXISTS "${ASSETS_SOURCE_FOLDER}")

    # --- Packaging Step ---
    # Install the entire assets directory for the package/installer.
    # This is the robust way to handle directory copying for CPack.
    # The trailing slash on the source folder is important - it copies contents.
    install(
        DIRECTORY ${ASSETS_SOURCE_FOLDER}/
        DESTINATION "assets"
        COMPONENT ${PROJECT_NAME}
    )

    # --- Local Build / IDE Step ---
    # The following logic ensures assets are copied to the build directory
    # so the application can be run directly from the IDE.

    # Build a list of all individual asset files
    file(GLOB_RECURSE ALL_ASSET_PATHS "${ASSETS_SOURCE_FOLDER}/*")
    filter_regex(EXCLUDE "\\.DS_Store" ALL_ASSET_PATHS ${ALL_ASSET_PATHS})

    # Filter out directories from the list, keeping only files
    set(ASSETS "")
    foreach(path ${ALL_ASSET_PATHS})
        if(NOT IS_DIRECTORY "${path}")
            list(APPEND ASSETS "${path}")
        endif()
    endforeach()

    # Every app that draws text also gets the shared fonts, even if it has its own assets
    # folder. A file of the same name in the app's own assets/fonts folder is used instead.
    set(SHARED_FONT_FILES "")
    if("fonts" IN_LIST LIBRARIES AND NOT ASSETS_SOURCE_FOLDER STREQUAL "${MSSM_CODE_ROOT}/assets")
        file(GLOB _mssm_font_files "${MSSM_CODE_ROOT}/assets/fonts/*.ttf" "${MSSM_CODE_ROOT}/assets/fonts/LICENSE.txt")
        foreach(_mssm_font_file ${_mssm_font_files})
            get_filename_component(_mssm_font_name "${_mssm_font_file}" NAME)
            if(NOT EXISTS "${ASSETS_SOURCE_FOLDER}/fonts/${_mssm_font_name}")
                list(APPEND SHARED_FONT_FILES "${_mssm_font_file}")
            endif()
        endforeach()
        list(APPEND ASSETS ${SHARED_FONT_FILES})
        install(FILES ${SHARED_FONT_FILES} DESTINATION "assets/fonts" COMPONENT ${PROJECT_NAME})
    endif()

    # Add asset files to the project for visibility in the IDE
    foreach (FILE ${ASSETS})
        # make sure these files don't actually get compiled
        # (wavefront obj mesh files were being treated as compiled files to be linked)
        set_source_files_properties(${FILE} PROPERTIES HEADER_FILE_ONLY TRUE)
    endforeach ()
    target_sources(${PROJECT_NAME} PUBLIC ${ASSETS})

    # Copy rules with OUTPUT+DEPENDS so edits to assets trigger re-copy (TARGET POST_BUILD
    # only runs when the executable is relinked; HEADER_FILE_ONLY sources do not do that).
    set(_mssm_asset_copy_outputs "")

    # Loop over asset files and set up copy commands for local build
    foreach (FILE ${ASSETS})
        # Get the relative path from the data-folder to the particular file.
        if("${FILE}" IN_LIST SHARED_FONT_FILES)
            file(RELATIVE_PATH NEW_FILE "${MSSM_CODE_ROOT}/assets" ${FILE})
        else()
            file(RELATIVE_PATH NEW_FILE "${ASSETS_SOURCE_FOLDER}" ${FILE})
        endif()

        # Get the relative path to the file.
        get_filename_component(NEW_FILE_PATH ${NEW_FILE} DIRECTORY)

        # MAC:  Set its location inside the app package (under Resources).
        set_property(SOURCE ${FILE} PROPERTY MACOSX_PACKAGE_LOCATION "Resources/${NEW_FILE_PATH}")

        # This custom command copies files for local runs (non-Apple)
        if(NOT APPLE)
            set(_mssm_asset_out "${TARGET_ASSET_DIR}/${NEW_FILE}")
            if(WIN32)
                add_custom_command(
                    OUTPUT "${_mssm_asset_out}"
                    DEPENDS "${FILE}"
                    COMMAND ${CMAKE_COMMAND} -E make_directory "${TARGET_ASSET_DIR}/${NEW_FILE_PATH}"
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${FILE}" "${_mssm_asset_out}"
                    COMMENT "Copy asset ${NEW_FILE}"
                    VERBATIM
                )
            else()
                # For Linux and other non-Windows/non-Apple platforms
                escape_cmake_path("${FILE}" ESCAPED_FILE)
                escape_cmake_path("${TARGET_ASSET_DIR}/${NEW_FILE}" ESCAPED_DEST_FILE)

                add_custom_command(
                    OUTPUT "${_mssm_asset_out}"
                    DEPENDS "${FILE}"
                    COMMAND ${CMAKE_COMMAND} -E make_directory "${TARGET_ASSET_DIR}/${NEW_FILE_PATH}"
                    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${ESCAPED_FILE}" "${ESCAPED_DEST_FILE}"
                    COMMENT "Copy asset ${NEW_FILE}"
                    VERBATIM
                )
            endif()
            list(APPEND _mssm_asset_copy_outputs "${_mssm_asset_out}")
        endif()

        # Make sure it shows up in the IDE Assets folder
        source_group("Assets/${NEW_FILE_PATH}" FILES "${FILE}")

    endforeach ()

    if(NOT APPLE AND _mssm_asset_copy_outputs)
        add_custom_target(${PROJECT_NAME}_mssm_assets DEPENDS ${_mssm_asset_copy_outputs})
        add_dependencies(${PROJECT_NAME} ${PROJECT_NAME}_mssm_assets)
    endif()

endif()

if ("vulkan" IN_LIST LIBRARIES)
    message("Vulkan library being used: setting up shader compilation...")

    file(GLOB_RECURSE GLSL_SOURCE_FILES "${ASSETS_VULKAN_SOURCE_FOLDER}/*.glsl")

    include(${CMAKE_SOURCE_DIR}/../libraries/cmake/glsl-shaders.cmake)

    target_glsl_shaders(${PROJECT_NAME} PRIVATE "${GLSL_SOURCE_FILES}" COMPILE_OPTIONS --target-env vulkan1.1)

    foreach (FILE ${GLSL_SOURCE_FILES})

        set(ORIG_FILE ${FILE})
        set(FILE "${FILE}.spv")

        message("Processing GLSL file: ${FILE}")

        # Get the relative path from the data-folder to the particular file.
        file(RELATIVE_PATH NEW_FILE "${ASSETS_VULKAN_PARENT_FOLDER}" ${FILE})

        # Get the relative path to the file.
        get_filename_component(NEW_FILE_PATH ${NEW_FILE} DIRECTORY)

        # MAC:  Set it's location inside the app package (under Resources).
        set_property(SOURCE ${FILE} PROPERTY MACOSX_PACKAGE_LOCATION "Resources/${NEW_FILE_PATH}")

        install(FILES ${FILE} DESTINATION ${CMAKE_INSTALL_BINDIR}/assets/${NEW_FILE_PATH} COMPONENT ${PROJECT_NAME})

    #    message("Setting property")

        if(NOT APPLE)
            if(WIN32)
                # Create a unique and valid identifier for each file (no special chars)
                string(MAKE_C_IDENTIFIER "${NEW_FILE}" SAFE_FILE_ID)

                # Create the directory for the file
                add_custom_command(
                    TARGET ${PROJECT_NAME} PRE_BUILD
                    COMMAND ${CMAKE_COMMAND} -E make_directory "${TARGET_ASSET_DIR}/${NEW_FILE_PATH}"
                )

                # Copy the file - use direct file path to avoid batch script escaping issues
                add_custom_command(
                    TARGET ${PROJECT_NAME} POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${FILE}" "${TARGET_ASSET_DIR}/${NEW_FILE}"
                )
            else()
                # For Linux and other non-Windows/non-Apple platforms
                escape_cmake_path("${FILE}" ESCAPED_FILE)
                escape_cmake_path("${TARGET_ASSET_DIR}/${NEW_FILE_PATH}" ESCAPED_DEST_PATH)
                escape_cmake_path("${TARGET_ASSET_DIR}/${NEW_FILE}" ESCAPED_DEST_FILE)

                add_custom_command(
                    TARGET ${PROJECT_NAME} POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E make_directory "${TARGET_ASSET_DIR}/${NEW_FILE_PATH}"
                    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${ESCAPED_FILE}" "${ESCAPED_DEST_FILE}"
                )
            endif()
        endif()

        # message("Assets/${NEW_FILE} FILE ${FILE}")
        # Make sure it shows up in the IDE Assets folder
        source_group("Assets/${NEW_FILE_PATH}" FILES "${FILE}")

    endforeach ()
endif()
