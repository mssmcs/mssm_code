#ifndef CANVASBACKEND_H
#define CANVASBACKEND_H

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <compare>
#include <cstdint>
#include <memory>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

#include "color.h"
#include "effect.h"
#include "linmath.h"
#include "skinnedvertex.h"
#include "surfacemaps.h"
#include "vec3d.h"
#include "vertex3duv.h"

namespace mssm {

using TextureId = uint32_t;
constexpr TextureId NoTexture = 0;

using MeshId = uint32_t;
constexpr MeshId NoMesh = 0;

using EffectId = uint32_t;
constexpr EffectId NoEffect = 0;

enum class TextureFormat {
    Alpha, // 1 byte per pixel: how opaque it is. The color comes from the vertices.
    RGBA,  // 4 bytes per pixel, the same layout as mssm::Color
    Bright // 4 bytes per pixel, a BrightPixel. See updateSmallerCopy.
};

// How a texture looks when it is drawn larger than it is
enum class TextureFilter {
    Smooth, // colors blend from one pixel to the next
    Sharp   // each pixel is a square of one color
};

// How many sizes of a texture a back end keeps for 3D (its mipmaps). Each is half as wide and high
// as the one before, down to a single pixel.
inline uint32_t numTextureSizes(uint32_t width, uint32_t height)
{
    return static_cast<uint32_t>(std::bit_width(std::max(width, height)));
}

// What a triangle in 2D is part of
enum class CanvasKind : uint32_t {
    Plain,   // only has a color
    Picture, // the color times an RGBA texture's
    Text,    // the color, as opaque as an Alpha texture says
    Ellipse
};

// Positions are in the canvas's units, with 0, 0 at the top left. All three corners of a triangle
// have the same color and kind.
struct CanvasVertex {
    float    x, y;
    float    u, v; // from 0, 0 at the texture's top left to 1, 1 at its bottom right. For an ellipse: how far it is from the center.
    Color    color;
    uint32_t kind{0}; // see makeKind
};

// index is where a picture or text has its texture in CanvasDraw::textures, or where an ellipse is
// in CanvasFrame::ellipses. The shaders take them apart again.
constexpr uint32_t makeKind(CanvasKind kind, uint32_t index) { return static_cast<uint32_t>(kind) + 4 * index; }

// An ellipse with a border that is 1 unit wide, half of it inside of the edge and half outside.
// The border goes on top of the fill. Either can be see-through. The two triangles around the
// ellipse have the border's color.
struct CanvasEllipse {
    float radiusX, radiusY;
    Color fill;
};

struct CanvasRect {
    int x{0}, y{0}, width{0}, height{0};
    bool operator==(const CanvasRect&) const = default;
};

// The part that is inside both. Its width or height is 0 if there is none.
inline CanvasRect intersect(const CanvasRect& a, const CanvasRect& b)
{
    int left = std::max(a.x, b.x);
    int top = std::max(a.y, b.y);
    int right = std::min(a.x + a.width, b.x + b.width);
    int bottom = std::min(a.y + a.height, b.y + b.height);
    return {left, top, std::max(0, right - left), std::max(0, bottom - top)};
}

// The textures that one draw in 2D can use. WebGPU and Vulkan always allow this many.
constexpr uint32_t MaxCanvasTextures = 16;
using CanvasTextures = std::array<TextureId, MaxCanvasTextures>;

// The numbers for one rectangle with an effect. Those that the program didn't give are 0.
using CanvasEffectNumbers = std::array<float, MaxEffectNumbers>;

// A run of triangles (3 vertices each) that share a clip rectangle
struct CanvasDraw {
    // The rest are NoTexture. Some can be there without being used, and those may already be destroyed.
    CanvasTextures textures{};

    CanvasRect clip;           // always inside the canvas, and never empty
    uint32_t   firstVertex{0}; // index into CanvasFrame::vertices
    uint32_t   vertexCount{0};

    // If this isn't NoEffect, the effect gives the color of each pixel, and only uses the vertices'
    // position and u, v. The first MaxEffectImages of the textures are its images. All of them are
    // smooth, whatever their filter, and don't repeat.
    EffectId   effect{NoEffect};
    uint32_t   effectNumbers{0}; // index into CanvasFrame::effectNumbers
};

// One copy of a mesh, or of a run of triangles or lines in 3D
struct CanvasInstance {
    // From the mesh's coordinates to the world's. It's stored by column, as in linmath.h.
    mat4x4   model;

    Color    tint{WHITE};  // the color is multiplied by this
    float    glows{0};     // 1 if light doesn't change the color, otherwise 0
    float    halo{0};      // from 0 for none to 1 for the strongest in the frame. See CanvasFrame::glow.
    // For a smooth change between two cut-outs at the same place. Above 0, this part of the pixels isn't drawn. Below
    // 0, the others aren't. So something with 0.3 and something with -0.7 share the pixels without a gap.
    float    fade{0};
    uint32_t firstBone{0}; // of a mesh with bones: index into CanvasFrame::bones

    // From 0 to 1. A negative roughness means that it has no material.
    float roughness{-1};
    float metal{0};

    // For a cut-out, what is less opaque than this in the texture isn't there. Below 0 for something solid that fades. See CanvasDraw3d::isCutOut.
    float cutOut{0};

    // How far its vertices are on their way to the mesh's next shape, from 0 to 1. See CanvasBackend::setNextShape.
    float toNextShape{0};

    // How the wind moves it. Its foot is at this y in the mesh's coordinates, and it's this high above that.
    float swayBottom{0};
    float swayHeight{0};
    float sway{0}; // how easily it bends, or 0 if it stays still

    // Not 0 for a card with flat pictures, which turns to the camera. It's half of the card's width, in the mesh's
    // coordinates. See FarPicture in canvas3d.h.
    float cardRadius{0};
};

// The same for everything in a frame. Only what has a sway moves.
struct CanvasWind {
    // What goes on and on starts over in time, so the numbers stay precise
    static constexpr double TimePeriod = 20 * std::numbers::pi;   // in seconds
    static constexpr double MovedPeriod = 200 * std::numbers::pi; // in the world's units

    float time{0};
    float moved[2]{}; // how far the air went so far, in x and z
    float speed[2]{}; // in units per second
};

// The pictures of a mesh's SurfaceMaps. Any of them can be NoTexture. They repeat like the texture,
// and are also drawn as averages if they're smaller on the screen.
struct CanvasMaps {
    TextureId bumps{NoTexture};
    TextureId roughness{NoTexture}; // in the green part. The instance's roughness is multiplied by it.
    TextureId metal{NoTexture};     // in the blue part. The instance's metal is multiplied by it.

    // If the first is there, the vertices' colors say how much of each there is. See SurfaceMaps::layers.
    // It's always missing if the back end doesn't have layers.
    std::array<TextureId, MaxLayers> layers{NoTexture, NoTexture, NoTexture};

    auto operator<=>(const CanvasMaps&) const = default;

    // Every one of them, in the order of the shaders
    std::array<TextureId, 3 + MaxLayers> all() const { return {bumps, roughness, metal, layers[0], layers[1], layers[2]}; }
    bool has(TextureId texture) const
    {
        const auto ids = all();
        return std::ranges::find(ids, texture) != ids.end();
    }

    // Which of them there are, for the shaders: 1 for bumps, plus 2 for roughness, plus 4 for metal,
    // plus 256 for layers
    int32_t bits() const { return (bumps != NoTexture ? 1 : 0) + (roughness != NoTexture ? 2 : 0) + (metal != NoTexture ? 4 : 0)
                                    + (layers[0] != NoTexture ? 256 : 0); }
};

// Rough surfaces reflect a blurry sky. A back end makes these copies of a sky's picture when it's first
// drawn, or changes. They're all in one texture, from the sharpest at the top to the blurriest.
// The first is for a roughness of 0.125, and each next one for sqrt(2) times as much, up to 1.
// The last is also the average light that comes to a dull surface.
constexpr int NumBlurredSkies = 7;
constexpr int BlurredSkyWidth = 256; // of each copy
constexpr int BlurredSkyHeight = 128;

// How a back end draws the halos around what glows, if CanvasFrame::glow isn't 0:
//
// 1. It draws the frame up to the last 3D shape.
// 2. It draws the shapes with a halo again, in their own picture that starts out empty. The depths
//    from the first step hide what is behind something else.
// 3. It makes smaller and smaller copies of that picture. Each is half as wide and high as the one
//    before, and there are numHaloSizes of them. From the smallest to the largest, each is then
//    added to the next larger one. That makes the halos wide, and brightest near their shape.
// 4. It adds the largest copy to the frame, except where the shapes themselves are.
// 5. It draws the rest of the frame, which is all 2D.
//
// If CanvasFrame::hasBrightHalos is true, what is brighter than white has a halo too. In step 1, the
// shaders then also draw how much brighter it is, to a second picture with 16 bits per color. In
// step 3, the first smaller copy is the sum of the ones made from both pictures.
//
// The smallest copy is always about as small, so halos look the same in windows of every size.
inline uint32_t numHaloSizes(uint32_t height)
{
    uint32_t count = 1;
    while (height >> (count + 1) >= 10) {
        count++;
    }
    return count;
}

// What the added up copies are multiplied by. 6 of them are normal, in a window that is 800 high.
inline float haloStrength(float glow, uint32_t numSizes) { return glow * 6.0f / static_cast<float>(numSizes); }

// Ambient occlusion: how a back end makes the places darker that less light gets into, if the distance
// isn't 0. Before the frame, it makes these pictures. They are half as wide and high as the target
// (rounded up), which is much faster and hard to see.
//
// 1. The depth of each draw with hasOcclusion, with its own viewProjection and clip rectangle. Only
//    the front of its triangles counts, like in the frame.
// 2. How open each pixel is, from 0 to 1. The shader looks at 12 places around it, up to the
//    distance away, and adds up how far they are above the surface there. Which places these are
//    changes from pixel to pixel, in a pattern of 4 x 4.
// 3. The average of 4 x 4 pixels of that, which hides the pattern. It leaves out pixels that are
//    much nearer or farther away, so the edges of shapes stay sharp.
//
// A shape with hasOcclusion then gets that much of the light from everywhere (the ambient light, the
// sky's, and what is reflected), and loses a third as much of the light that comes from lights.
struct CanvasOcclusion {
    float distance{0}; // how far from a corner the dark reaches, in the world's units
    float strength{0}; // what the sum of the places' average is multiplied by, to get how dark it is
    float scale{0};    // how large 1 unit is at a distance of 1 from the camera, where the canvas is 1 high

    // From the screen and its depth, like the result of CanvasDraw3d::viewProjection, to where that
    // is from the camera. The directions are those of the world. It's stored by column.
    mat4x4 toPlace;
};

// Copies of one mesh, or a run of triangles or lines in 3D. The front of a triangle is the side that
// shows its corners counterclockwise, and only the front is drawn.
struct CanvasDraw3d {
    uint32_t   draws2dBefore{0}; // comes after this many of CanvasFrame::draws

    MeshId     mesh{NoMesh};
    uint32_t   firstVertex{0};   // without a mesh: index into CanvasFrame::vertices3d
    uint32_t   vertexCount{0};
    bool       isLines{false};   // 2 vertices each, and light doesn't change their color

    TextureId  texture{NoTexture}; // repeats outside of 0 to 1
    CanvasMaps maps;
    CanvasRect clip;               // always inside the canvas, and never empty
    bool       hasShadows{false};  // whether CanvasFrame::shadows fall on it
    bool       hasHalo{false};     // whether any of its copies has one
    bool       hasOcclusion{false}; // whether it gets darker where less light gets in. See CanvasOcclusion.

    // Each point is either there or not, by how opaque the texture is there, compared to the instance's
    // cutOut. Both sides of the triangles show, and some light comes through from behind.
    bool       isCutOut{false};
    bool       isFading{false}; // only for a cut-out: whether its instances have a fade

    // The picture of everything around the scene. See Canvas3d::setSky.
    TextureId  sky{NoTexture};
    float      skyTurn{0};   // to the left, in radians
    float      skyLight{0};  // times the average color of what a surface faces is the light it gets
    bool       isSky{false}; // only shows the sky in the direction from the camera to each point

    // For the shaders: CanvasMaps::bits, plus 8 if there is a sky, plus 16 for isSky, plus 64 for
    // hasOcclusion. The back ends add 32 for shadows with six views. WebGPU also adds 128 without
    // smooth edges.
    int32_t flags() const { return maps.bits() + (sky != NoTexture ? 8 : 0) + (isSky ? 16 : 0) + (hasOcclusion ? 64 : 0); }

    uint32_t   firstInstance{0}; // index into CanvasFrame::instances
    uint32_t   instanceCount{0}; // at least 1, even without a mesh. Draw them in order.

    // If this isn't 0, all light is multiplied by it, and very bright colors are made to fit on the
    // screen without changing their hue. That goes for the sky too, but not for lines and what
    // glows. See the function exposed in the shaders.
    float      exposure{0};

    // How much haze there is at a height of 0. After a distance, exp(-haze * distance) of a shape's
    // color is left. The rest is the color of the sky, or CanvasFrame::background without one. At another
    // height, there is exp(-hazeFall * height) times as much haze. That goes for lines and what glows too.
    float      haze{0};
    float      hazeFall{0};

    // How strong the halos are around what is brighter than white, compared to CanvasFrame::glow. If
    // this isn't 0, CanvasFrame::hasBrightHalos is true. It's 0 for lines.
    float      brightHalo{0};

    // From the world's coordinates to the screen, with -1, -1 at the bottom left, 1, 1 at the
    // top right and depths from 0 (near) to 1 (far). It's stored by column, as in linmath.h.
    mat4x4     viewProjection;

    // In the world's coordinates
    Vec3f      cameraPosition;
    Vec3f      lightPosition;
    Color      lightColor;
};

// Something that keeps light from what is behind it: copies of one mesh, or a run of triangles
struct CanvasCaster {
    MeshId   mesh{NoMesh};
    uint32_t firstVertex{0}; // without a mesh: index into CanvasFrame::vertices3d
    uint32_t vertexCount{0};
    uint32_t firstInstance{0}; // index into CanvasFrame::instances
    uint32_t instanceCount{0};
    uint32_t view{0}; // index into CanvasShadows::lightViews
    TextureId cutOutTexture{NoTexture}; // for a cut-out: only what is there in the texture keeps light away
};

// How many pixels wide and high each of the light's three views is in the shadow map at first, which
// is a picture of how far the light gets. If the light has six views, each of them is half as wide and
// high.
constexpr int ShadowMapSize = 2048;

// A back end first draws the casters' depth into a shadow map as the light sees them, both their
// front and their back. A point is in the shadow if the map has something nearer there.
struct CanvasShadows {
    float distance{0}; // from the camera. There are no shadows after that. 0 for no shadows at all.
    int   mapSize{ShadowMapSize}; // like ShadowMapSize, but it can change between frames

    // A light outside of the part with shadows has three views. The first only has what is near the
    // camera, so it's the sharpest one. The second reaches farther, and the last one has everything.
    // A point belongs to the first one that has it, but the first two fade into the next one at
    // their edges.
    //
    // A light inside has six views. They look along the x, -x, y, -y, z and -z axes, and a point
    // belongs to the one whose direction from the light is the closest.
    int numViews{3};

    // From the world's coordinates to a view, like CanvasDraw3d::viewProjection. But the depths
    // go from 1 (near) to 0 (far), because small numbers are the most precise ones.
    mat4x4 lightViews[6];
    Vec3f  lightPosition;

    std::vector<CanvasCaster> casters; // those of the first view, then those of the next one

    // In pixels. A larger map works too.
    int viewSize() const { return numViews == 3 ? mapSize : mapSize / 2; }
    int mapWidth() const { return 3 * viewSize(); }
    int mapHeight() const { return mapSize; }

    // Where a view is in the map. The first three are next to each other, and any others are below.
    CanvasRect viewRect(uint32_t view) const
    {
        int column = static_cast<int>(view % 3);
        int row = static_cast<int>(view / 3);
        return {column * viewSize(), row * viewSize(), viewSize(), viewSize()};
    }
};

// A light besides the one in CanvasDraw3d. The shaders have the same struct.
//
// At a part of its distance d, it's as bright as the other light times (1 - d * d) squared. A cone
// also fades between two angles from its direction.
struct CanvasLight {
    Vec3f position;
    float distance{0}; // how far it shines
    Vec3f color;       // from 0 to 1
    float cosOuter{0}; // of the angle where the cone ends
    Vec3f direction;   // its length is 1
    float cosInner{0}; // of the angle where the cone is as bright as in the middle. Always larger than cosOuter.
};
static_assert(sizeof(CanvasLight) == 48);

// Everything there is to draw in one frame
struct CanvasFrame {
    int   width{0};
    int   height{0};
    Color background;
    std::vector<CanvasVertex> vertices;
    std::vector<CanvasEllipse> ellipses;
    std::vector<CanvasDraw>   draws; // in order, from back to front
    std::vector<CanvasEffectNumbers> effectNumbers;
    std::vector<Vertex3dUV>   vertices3d;
    std::vector<BoneMatrix>   bones;
    std::vector<CanvasInstance> instances; // of draws3d and shadows.casters
    std::vector<CanvasDraw3d> draws3d; // in order. Depth decides what is in front, not order.
    std::vector<CanvasLight>  lights;  // these shine on all of draws3d, except for lines
    CanvasShadows shadows;
    CanvasOcclusion occlusion;
    CanvasWind wind;

    // How strong the strongest halo is: 1 is normal. If it's 0, no shape has one. See numHaloSizes.
    float glow{0};
    bool  hasBrightHalos{false}; // whether any of draws3d has a brightHalo. glow isn't 0 then.

    // How many of draws come before the last 3D shape
    size_t numDrawsUnder3d() const { return draws3d.empty() ? 0 : draws3d.back().draws2dBefore; }

    // Whether the edges of triangles are smooth. This rarely changes, so it can take a moment then.
    bool smoothEdges{true};
};

// A rectangle of the canvas (such as a clip rectangle) in a target's pixels. A target on a high
// resolution screen has more pixels than the canvas.
inline CanvasRect toPixels(const CanvasRect& rect, const CanvasFrame& frame, uint32_t targetWidth, uint32_t targetHeight)
{
    // Pixels per canvas unit
    double scaleX = static_cast<double>(targetWidth) / frame.width;
    double scaleY = static_cast<double>(targetHeight) / frame.height;

    auto left = static_cast<int>(std::lround(rect.x * scaleX));
    auto top = static_cast<int>(std::lround(rect.y * scaleY));
    auto right = static_cast<int>(std::lround((rect.x + rect.width) * scaleX));
    auto bottom = static_cast<int>(std::lround((rect.y + rect.height) * scaleY));
    return {left, top, right - left, bottom - top};
}

// What CanvasBackend::createEffect makes
struct CanvasEffect {
    EffectId id{NoEffect};
    int      numImages{0}; // how many the shader needs
};

// What a graphics back end (WebGPU, Metal, ...) implements to get a full Canvas2d and Canvas3d.
// CanvasRenderer does the rest.
class CanvasBackend {
private:
    std::shared_ptr<CanvasBackend> self{this, [](CanvasBackend*) {}}; // doesn't own anything

public:
    CanvasBackend() = default;
    virtual ~CanvasBackend() = default;

    CanvasBackend(const CanvasBackend&) = delete;
    CanvasBackend& operator=(const CanvasBackend&) = delete;

    // Empty once the back end is gone, for images and meshes that the program keeps longer
    std::weak_ptr<CanvasBackend> weak() const { return self; }

    // Returns a new texture's id, which must not be NoTexture. Its contents don't matter yet.
    virtual TextureId createTexture(int width, int height, TextureFormat format, TextureFilter filter) = 0;

    // Copies a rectangle of pixels to the texture. pixels points to the rectangle's first
    // pixel, and each row starts bytesPerRow after the one before.
    virtual void updateTexture(TextureId texture, const CanvasRect& rect, const void* pixels, int bytesPerRow) = 0;

    // Bright textures get their smaller copies from the program, because graphics cards can't make those.
    // Copy 1 is half as wide and high as the texture, and so on, up to numTextureSizes - 1. For the
    // others, the back end makes the copies when it needs them.
    virtual void updateSmallerCopy(TextureId texture, int copy, const CanvasRect& rect, const void* pixels, int bytesPerRow) = 0;

    virtual void destroyTexture(TextureId texture) = 0;

    // For 3D. A back end without these can still draw everything in 2D.
    // Returns a new mesh's id, which must not be NoMesh. Every 3 indices are a triangle.
    virtual MeshId createMesh(const std::vector<Vertex3dUV>& /*vertices*/, const std::vector<uint32_t>& /*indices*/)
    {
        throw std::logic_error("This graphics back end can't draw 3D meshes");
    }
    // Each vertex is first moved by its bones' matrices, added up by weight
    virtual MeshId createMesh(const std::vector<SkinnedVertex>& /*vertices*/, const std::vector<uint32_t>& /*indices*/)
    {
        throw std::logic_error("This graphics back end can't draw meshes with bones");
    }
    // Returns a new mesh with the same vertices as another one, and its own triangles. It can stay
    // longer than the other one.
    virtual MeshId createSimplerMesh(MeshId /*mesh*/, const std::vector<uint32_t>& /*indices*/)
    {
        throw std::logic_error("This graphics back end can't draw simpler meshes");
    }
    // Gives a mesh a second place for each of its vertices. CanvasInstance::toNextShape moves them there in a
    // straight line. Only the pos of these vertices counts. Without this, they stay where they are.
    virtual void setNextShape(MeshId /*mesh*/, const std::vector<Vertex3dUV>& /*vertices*/) {}
    virtual void destroyMesh(MeshId /*mesh*/) {}

    // Whether it can draw what has CanvasDraw3d::isCutOut. Without it, there are none, and pictures that
    // are see-through in places are blended.
    virtual bool hasCutOuts() const { return false; }

    // Whether it draws CanvasMaps::layers
    virtual bool hasLayers() const { return false; }

    // For effects, which a back end doesn't need for anything else. See Effect in effect.h.
    virtual bool hasEffects() const { return false; }

    // The code is what the program wrote, in the language of the back end's shaders. If there is a mistake
    // in it, this throws a std::runtime_error with the name and the line. The id must not be NoEffect.
    virtual CanvasEffect createEffect(const std::string& /*code*/, const std::string& /*name*/, EffectBlend /*blend*/)
    {
        throw std::logic_error("This graphics back end has no effects");
    }
    virtual void destroyEffect(EffectId /*effect*/) {}

    // Fills the window with the background color, then draws the frame. On a high resolution
    // screen the window can have more pixels than the canvas, so scale the positions and
    // clip rectangles to fit.
    //
    // Each pixel's color is the one that CanvasKind describes, blended over what is already there
    // using its alpha (which is not premultiplied).
    //
    // In 3D, a texture that is drawn smaller than it is must show the average of the pixels that
    // it can't show separately. Otherwise it would shimmer in the distance.
    //
    // The edges of ellipses must be smooth, even without the samples that smooth other edges.
    virtual void draw(const CanvasFrame& frame) = 0;

    // Measures how long the graphics card draws each frame, without its waiting. That is only for finding
    // out what is slow, because it can make frames take a little longer. Does nothing if it can't.
    virtual void measureDrawing() {}

    // Of the last frame that is known to be done, or 0
    virtual double getDrawingMs() const { return 0; }
};

} // namespace mssm

#endif // CANVASBACKEND_H
