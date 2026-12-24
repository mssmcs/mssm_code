set(NAME "fontstash")

# The one copy of fontstash that every graphics back end uses. fontstash.h is NanoVG's
# version, which sizes fonts differently from the original at github.com/memononen/fontstash.

add_library(${NAME} STATIC
fontstash.h
fontstash.c
stb_truetype.h
)

target_include_directories(${NAME} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
