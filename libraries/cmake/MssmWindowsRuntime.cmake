# MinGW runtime DLLs required to run executables outside Qt Creator / without
# the compiler bin directory on PATH. No-op on Linux, macOS, and non-MinGW Windows.

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    # llvm-mingw, such as Qt's "llvm-mingw 64-bit" kit
    set(MSSM_MINGW_RUNTIME_DLL_NAMES
        libc++.dll
        libunwind.dll
        libwinpthread-1.dll
    )
else()
    set(MSSM_MINGW_RUNTIME_DLL_NAMES
        libgcc_s_seh-1.dll
        libstdc++-6.dll
        libwinpthread-1.dll
    )
endif()

# Sets out_var to the path of a MinGW runtime DLL, or to "" if this compiler doesn't have it.
function(mssm_find_mingw_runtime_dll out_var name)
    get_filename_component(_mssm_mingw_bin_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
    set(${out_var} "" PARENT_SCOPE)
    # llvm-mingw also has them in the folder of the processor it builds for
    foreach(_mssm_dir "${_mssm_mingw_bin_dir}" "${_mssm_mingw_bin_dir}/../x86_64-w64-mingw32/bin")
        if(EXISTS "${_mssm_dir}/${name}")
            set(${out_var} "${_mssm_dir}/${name}" PARENT_SCOPE)
            return()
        endif()
    endforeach()
endfunction()

function(mssm_copy_mingw_runtime_dlls target)
    if(NOT WIN32 OR NOT MINGW)
        return()
    endif()
    if(NOT TARGET ${target})
        message(FATAL_ERROR "mssm_copy_mingw_runtime_dlls: unknown target '${target}'")
    endif()

    foreach(_mssm_runtime_dll IN LISTS MSSM_MINGW_RUNTIME_DLL_NAMES)
        mssm_find_mingw_runtime_dll(_mssm_runtime_dll_path "${_mssm_runtime_dll}")
        if(NOT _mssm_runtime_dll_path)
            message(WARNING "MinGW runtime DLL not found, skipping POST_BUILD copy: ${_mssm_runtime_dll}")
            continue()
        endif()
        add_custom_command(
            TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${_mssm_runtime_dll_path}"
                "$<TARGET_FILE_DIR:${target}>"
            VERBATIM
        )
    endforeach()
endfunction()

# Copies a library's DLL next to the target's executable, so that Windows finds it.
# No-op on other systems.
function(mssm_copy_library_dll target library)
    if(NOT WIN32)
        return()
    endif()
    add_custom_command(
        TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:${library}>"
            "$<TARGET_FILE_DIR:${target}>"
        VERBATIM
    )
endfunction()
