# mssm_add_vulkan_test_shaders(<target>)
#
# Compiles the shaders of vulk_canvas into the target's assets folder. Tests don't have the asset
# code of apps, which does this for them. It needs glslangValidator.
function(mssm_add_vulkan_test_shaders target)
    file(GLOB shaders CONFIGURE_DEPENDS "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../assets/vulkan/*.glsl")
    # The commands below run after linking, so a changed shader has to link the target again
    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS ${shaders})
    set(folder "$<TARGET_FILE_DIR:${target}>/assets/vulkan")
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${folder}" VERBATIM)
    foreach(shader IN LISTS shaders)
        get_filename_component(name "${shader}" NAME)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND "${GLSLANGVALIDATOR_EXE}" --target-env vulkan1.1 -V "${shader}" -o "${folder}/${name}.spv" VERBATIM)
    endforeach()
endfunction()
