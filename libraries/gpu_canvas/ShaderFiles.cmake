# The shaders in the shaders folder, for CMakeLists.txt and TranslateShaders.cmake

# Each of these is a shader of its own
set(GPU_CANVAS_SHADERS
    canvas2d
    copy
    halo
    occlusion
)
# These make the shader for 3D together, which is called scene
set(GPU_CANVAS_SCENE
    settings
    wind
    cards
    vertices
    shadows
    materials
    sky
    haze
    ground
    cutouts
    pixels
)
list(TRANSFORM GPU_CANVAS_SCENE PREPEND "scene/")

# The code around a program's own effect. It's no shader without the effect, so it can't be translated.
set(GPU_CANVAS_PARTS
    effect
)

set(GPU_CANVAS_SHADER_FOLDER "${CMAKE_CURRENT_LIST_DIR}/shaders")
set(GPU_CANVAS_SPIRV_FOLDER "${CMAKE_CURRENT_LIST_DIR}/shaders/spirv")

# Sets a variable to the code in some of the files. Windows line endings become the usual ones.
function(gpu_canvas_read_shader variable)
    set(code "")
    foreach(name IN LISTS ARGN)
        file(READ "${GPU_CANVAS_SHADER_FOLDER}/${name}.wgsl" text)
        string(REPLACE "\r" "" text "${text}")
        string(APPEND code "${text}")
    endforeach()
    set(${variable} "${code}" PARENT_SCOPE)
endfunction()

# Sets a variable to the names of the shaders whose translation isn't from their present code.
# translated.txt has a hash of the code that each of them was made from.
function(gpu_canvas_find_old_translations variable)
    set(old "")
    set(hashes "")
    if(EXISTS "${GPU_CANVAS_SPIRV_FOLDER}/translated.txt")
        file(STRINGS "${GPU_CANVAS_SPIRV_FOLDER}/translated.txt" hashes)
    endif()
    foreach(name IN LISTS GPU_CANVAS_SHADERS ITEMS scene)
        set(files ${name})
        if(name STREQUAL "scene")
            set(files ${GPU_CANVAS_SCENE})
        endif()
        gpu_canvas_read_shader(code ${files})
        string(SHA256 hash "${code}")
        if(NOT "${name} ${hash}" IN_LIST hashes OR NOT EXISTS "${GPU_CANVAS_SPIRV_FOLDER}/${name}.spv")
            list(APPEND old ${name})
        endif()
    endforeach()
    set(${variable} "${old}" PARENT_SCOPE)
endfunction()
