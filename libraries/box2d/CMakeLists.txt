# The Box2D physics engine. https://github.com/erincatto/box2d
#
# Most apps should use physics2d instead, which has it inside.

set(COMMIT_HASH "178495ba35695aefe9c321e569d2277f06db3b90") # v3.2.0

# This makes a target called box2d
CPMAddPackage(
    NAME  box2d_source
    URL  https://github.com/erincatto/box2d/archive/${COMMIT_HASH}.zip
    EXCLUDE_FROM_ALL TRUE
    SYSTEM TRUE
)
