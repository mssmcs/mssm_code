# The Box2D physics engine. https://github.com/erincatto/box2d
#
# Most apps should use physics2d instead, which has it inside.

set(COMMIT_HASH "178495ba35695aefe9c321e569d2277f06db3b90") # v3.2.0

# GCC for Windows doesn't align the stack for AVX, so Box2D's AVX code crashes there, mostly in
# debug builds. https://gcc.gnu.org/bugzilla/show_bug.cgi?id=54412
#
# Box2D has no option for turning off only that, so this uses plain math instead.
if(MINGW)
    set(DISABLE_SIMD ON)
else()
    set(DISABLE_SIMD OFF)
endif()

# This makes a target called box2d
CPMAddPackage(
    NAME  box2d_source
    URL  https://github.com/erincatto/box2d/archive/${COMMIT_HASH}.zip
    EXCLUDE_FROM_ALL TRUE
    SYSTEM TRUE
    OPTIONS "BOX2D_DISABLE_SIMD ${DISABLE_SIMD}"
)
