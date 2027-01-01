# Writes a .cpp file with the text of the shaders, for gpushaders.h.
#
# FOLDER has the .wgsl files. SHADERS are the names of those that are a shader of their own, and SCENE
# the ones that make the shader for 3D together. OUTPUT is the file to write.

# Each file becomes a string of its own, because compilers have a limit for the length of one. C++ joins
# the ones that follow each other.
function(add_text name)
    file(READ "${FOLDER}/${name}.wgsl" text)
    string(REPLACE "\r" "" text "${text}")
    string(APPEND code "\nR\"wgsl(${text})wgsl\"")
    set(code "${code}" PARENT_SCOPE)
endfunction()

set(code "// Made by EmbedShaders.cmake from the files in the shaders folder. Change those instead.\n\n#include \"gpushaders.h\"\n\nnamespace mssm::shaders {\n")
foreach(name IN LISTS SHADERS)
    string(APPEND code "\nconst char* const ${name} =")
    add_text("${name}")
    string(APPEND code ";\n")
endforeach()

string(APPEND code "\nconst char* const scene =")
foreach(name IN LISTS SCENE)
    add_text("${name}")
endforeach()
string(APPEND code ";\n\n} // namespace mssm::shaders\n")

file(WRITE "${OUTPUT}" "${code}")
