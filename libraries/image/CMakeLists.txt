set(NAME "image_base")

# DEPENDS_ON: color

# include(${PROJECT_SOURCE_DIR}/cmake/StaticAnalyzers.cmake)

find_package(Threads REQUIRED)

add_library(${NAME} STATIC
image.h
image.cpp
surfacemaps.h
loading.h
loading.cpp
brightpixel.h
picturedata.h
picturedata.cpp
)

target_include_directories(${NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(${NAME} PROPERTIES LINKER_LANGUAGE CXX)

target_link_libraries(${NAME} PUBLIC
mssm_color
Threads::Threads
)

