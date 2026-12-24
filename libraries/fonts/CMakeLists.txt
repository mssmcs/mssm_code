set(NAME "mssm_fonts")
# DEPENDS_ON: fontinfo paths color fontstash

add_library(${NAME} STATIC
fontset.h
fontset.cpp
textrenderer.h
textrenderer.cpp
)

target_link_libraries(${NAME} PUBLIC mssm_fontinfo mssm_paths mssm_color fontstash)
set_target_properties(${NAME} PROPERTIES LINKER_LANGUAGE CXX)

target_include_directories(${NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

if(MSSM_BUILD_TESTS)
    add_subdirectory(tests)
endif()
