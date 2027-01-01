# Writes a .cpp file with the shaders, for gpushaders.h: their text, and their translations for Vulkan.
# OUTPUT is the file to write.

cmake_minimum_required(VERSION 3.22)
include("${CMAKE_CURRENT_LIST_DIR}/ShaderFiles.cmake")

gpu_canvas_find_old_translations(old)
if(old)
    message(WARNING "These shaders have changed, but Vulkan still uses the old ones: ${old}. See TranslateShaders.cmake.")
endif()

# Each file becomes a string of its own, because compilers have a limit for the length of one. C++ joins
# the ones that follow each other.
function(add_text name)
    gpu_canvas_read_shader(text ${name})
    string(APPEND code "\nR\"wgsl(${text})wgsl\"")
    set(code "${code}" PARENT_SCOPE)
endfunction()

# The numbers of a translation. The file has the lowest byte of each first.
function(add_numbers name)
    file(READ "${GPU_CANVAS_SPIRV_FOLDER}/${name}.spv" bytes HEX)
    string(REGEX REPLACE "(..)(..)(..)(..)" "0x\\4\\3\\2\\1," numbers "${bytes}")
    string(REGEX REPLACE "(...........,...........,...........,...........,...........,...........,...........,...........,)" "\\1\n" numbers "${numbers}")
    string(APPEND code "\nconstexpr uint32_t ${name}Spirv[] = {\n${numbers}\n};\n")
    set(code "${code}" PARENT_SCOPE)
endfunction()

set(code "// Made by EmbedShaders.cmake from the files in the shaders folder. Change those instead.\n\n#include \"gpushaders.h\"\n\nnamespace mssm::shaders {\n\nnamespace {\n")
foreach(name IN LISTS GPU_CANVAS_SHADERS ITEMS scene)
    add_numbers(${name})
endforeach()
string(APPEND code "\n} // namespace\n")

foreach(name IN LISTS GPU_CANVAS_SHADERS)
    string(APPEND code "\nconst GpuShaderCode ${name}{")
    add_text(${name})
    string(APPEND code ", ${name}Spirv};\n")
endforeach()

string(APPEND code "\nconst GpuShaderCode scene{")
foreach(name IN LISTS GPU_CANVAS_SCENE)
    add_text(${name})
endforeach()
string(APPEND code ", sceneSpirv};\n")

foreach(name IN LISTS GPU_CANVAS_PARTS)
    string(APPEND code "\nconst char* const ${name} =")
    add_text(${name})
    string(APPEND code ";\n")
endforeach()
string(APPEND code "\n} // namespace mssm::shaders\n")

file(WRITE "${OUTPUT}" "${code}")
