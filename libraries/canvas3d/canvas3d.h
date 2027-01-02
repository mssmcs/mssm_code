#ifndef CANVAS3D_H
#define CANVAS3D_H

#include "canvas2d.h"
#include "color.h"
#include "linmath.h"
#include "ITriWriter.h"
#include "vec3d.h"
#include "vertextypes3d.h"
#include "skinnedvertex.h"
#include "vertex3duv.h"
#include <memory>
#include <optional>
#include <span>
#include <vector>

class StaticMesh;

namespace mssm {

class CameraParams {
public:
    Vec3d camera{0, 0, 20};
    Vec3d target{0, 0, 0};
    Vec3d up{0, 1, 0};

    double fov{M_PI/2};
    double near{0.1};
    double far{2000};

    // TODO: cache
    Vec3d ForwardDir() const { return (target - camera).unit(); }
    Vec3d BackDir() const { return -ForwardDir(); }
    Vec3d LeftDir() const { return cross(up, target-camera).unit(); }
    Vec3d RightDir() const { return -LeftDir(); }
    Vec3d UpDir() const { return cross(ForwardDir(), LeftDir()).unit(); }
    Vec3d DownDir() const { return -UpDir(); }

    void Frame(Vec3d position, double radius);

    void Translate(Vec3d offset);
    void Pan(Vec2d screenDisplacement, double screenWidth);

    void Zoom(double factor);

    void Roll(double angle);
    void Pitch(double angle);
    void Yaw(double angle);
    void OrbitHoriz(double angle);
    void OrbitVert(double angle);
};


// For drawCopies, and for something with a flat picture that is drawn instead of it far away. The picture has a mesh of
// its own. Pass the same radius for that one and for all of the meshes that it replaces.
//
// That mesh is a card whose texture and bumps have pictures from 16 sides. ModelCopies makes them for trees.
struct FarPicture {
    static constexpr int PicturesInRow = 4;

    double radius{0}; // half of the card's width, in the mesh's coordinates. 0 if there is no picture.
    bool   isThis{false}; // whether the mesh is the card
};

// How to change the look of a mesh each time it's drawn
struct MeshLook {
    Color tint{WHITE};  // the mesh's colors are multiplied by this
    bool  glows{false}; // true shows its full color without any light, for a lamp or the sun
    double glowAmount{1}; // how strong the halo around it is if it glows. 0 is none. See setGlow.

    // Its material. With neither of them, it's a bit glossy, and its shine has its own color.
    // If the mesh has a picture for one of them, the number is multiplied by the picture, and is 1
    // if it isn't set.
    std::optional<double> roughness{}; // from 0 for a mirror to 1 for something dull. 0.5 if there is only metal.
    std::optional<double> metal{};     // 1 for metal, and 0 for everything else. 0 if there is only roughness.

    // For a mesh of SkinnedVertex: where its bones are now. They're copied during drawMesh.
    std::span<const BoneMatrix> bones{};

    // How easily the wind bends it: 1 is like a tree, and 5 like grass. 0 stays still. See setWind. A mesh with
    // bones doesn't bend.
    double sway{0};

    // Where the whole plant starts and how high it is, in the mesh's coordinates, if this mesh is only a part
    // of it. Otherwise a crown would bend as if it stood on the ground.
    double swayBottom{0};
    double swayHeight{0}; // 0 is for the mesh's own

    FarPicture farPicture{};
};

// One of many copies of a mesh, for drawCopies
struct MeshCopy {
    mat4x4 modelMatrix;
    Color  tint{WHITE};
};

// Some copies that are near each other. drawCopies leaves them out together if they're out of view.
struct CopiesArea {
    size_t numCopies{0};
    Vec3f  center;          // of a box in the world that all of them fit in
    Vec3f  halfSize;
    float  largestScale{0}; // that any of their matrices has, in any direction
    float  smallestScale{0}; // it isn't used if it's 0
    bool   isOpaque{true};  // whether the alpha of every tint is 255
};

// For the back ends: throws an error if the look doesn't have all of the bones that a mesh needs
void checkBones(const StaticMesh& mesh, const MeshLook& look);

class Canvas3d : public Canvas2d {
public:

    // 3d
    virtual void line3d(Vec3d p1, Vec3d p2, mssm::Color c) = 0;
    virtual void polygon3d(const std::vector<Vec3d> &points,
                 mssm::Color border,
                 mssm::Color fill) = 0;
    virtual void setModelMatrix(mat4x4 &model) = 0;
    virtual void resetModelMatrix() = 0;
    virtual void setCameraParams(const CameraParams& params) = 0;
    virtual void setCameraParams(Vec3d eye, Vec3d target, Vec3d up, double near, double far) = 0;
    virtual void setLightParams(Vec3d pos, Color color) = 0;

    // Adds another light, such as a lamp, that shines in every direction. It gets weaker farther
    // away, and ends at this distance. A light can't be seen itself, so draw something that glows there.
    //
    // It shines on everything in the frame, even on what was drawn before, and is gone in the next
    // frame. It has no shadows, so it also shines through walls. Drawing takes longer with many lights.
    virtual void addLight(Vec3d pos, Color color, double distance) = 0;

    // The same for a light that only shines in a cone, such as a headlight. The angle is between
    // the direction and the edge of the cone, in radians.
    virtual void addSpotLight(Vec3d pos, Vec3d direction, double angle, Color color, double distance) = 0;

    // Turns on shadows, up to this far from the camera. 0 turns them off, as they are at first.
    // The light can be outside of the scene, like a sun. Then the shadows near the camera are sharp
    // even with a large distance, and those far away are softer. It can also be inside, like a lamp.
    // Then all of them are sharper with a smaller distance.
    //
    // Solid models cast shadows. See-through ones, glowing ones and lines don't. If the camera or
    // light changes during a frame, only the shapes that are drawn with the first ones have shadows.
    virtual void setShadowDistance(double distance) = 0;

    // Shows a picture of everything around the scene instead of the background color, and objects with
    // a roughness or metal reflect it. The picture is twice as wide as it is high, like a map of the
    // world. Its middle is in the direction of -z, and turnLeft turns it to the left, in radians.
    //
    // A sky from a .hdr file can be brighter than white, so metal gets bright reflections of the sun.
    // setExposure shows the colors in its bright parts. If the image was loaded with cachePixels, it's
    // cut off at white.
    //
    // It stays until clearSky or another setSky. The sky is as bright as the picture, and gives light
    // from everywhere. It belongs to the first camera that draws in each part of the window.
    virtual void setSky(const Image& panorama, double turnLeft = 0) = 0;
    virtual void clearSky() = 0;

    // How much light the sky gives, besides the light of setLightParams. 1 is normal. The sky's light
    // also comes through walls, so 0 is better inside of a building. It stays until it's set again.
    virtual void setSkyLight(double amount) = 0;

    // How strong the halos are around everything that glows and is drawn after this. 1 is normal, and
    // 0 turns them off. It stays until it's set again.
    //
    // A halo has the color of what it's around, and dark colors have much weaker ones. It's only a
    // look, so to light up other things, add a light too. It goes on top of the 3D shapes and of 2D
    // shapes before the last of them. What is drawn in 2D after that, such as text, stays clear.
    virtual void setGlow(double amount) = 0;

    // Also draws a halo around everything in 3D that is brighter than white, such as the sun in a sky
    // from a .hdr file, or its reflection on metal. 1 is normal, and 0 turns it off, as it is at first.
    // It stays until it's set again.
    //
    // This takes more of the graphics card's memory and a little time. How bright something is
    // depends on the light and on setExposure. setGlow doesn't change these halos, and they
    // also go on top of the 3D shapes and of 2D shapes before the last of them.
    virtual void setBrightGlow(double amount) = 0;

    // Makes corners and the places where things touch a little darker, because less light gets into
    // them. That's called ambient occlusion. The distance is how far from a corner the dark reaches, so
    // about the size of a step or a curb looks good. 0 turns it off, as it is at first. An amount
    // of 2 is twice as dark. It stays until it's set again.
    //
    // It mostly takes away light from everywhere, such as that of the sky, and a third as much of the
    // light of setLightParams and addLight. Only solid models get darker, and make others darker.
    // See-through ones, glowing ones and lines don't. If the camera changes during a frame, only the
    // shapes that are drawn with the first one have it.
    virtual void setAmbientOcclusion(double distance, double amount = 1) = 0;

    // How much light gets into the camera: 1 is normal, and 2 is twice as much. Strong light also keeps
    // its color then. Without it, everything brighter than white is cut off, so an orange wall
    // turns yellow under a bright lamp. White surfaces in full light get a little gray, to
    // leave room for what is brighter. 0 turns it off, as it is at first. That isn't dark, so a
    // fade to black has to stop just above 0. It stays until it's set again.
    //
    // It changes the sky and all 3D shapes that are drawn after this, except for glowing ones and
    // lines. It doesn't change 2D shapes, text or the background color.
    virtual void setExposure(double amount) = 0;

    // Makes everything in 3D that is far away fade into the sky, or into the background color if there is no
    // sky. At this distance, half of what you see is haze, and at twice the distance three quarters. 0
    // turns it off, as it is at first. It stays until it's set again, and only changes what is drawn after this.
    //
    // With a second number, the haze is thinner higher up, so hills stand out of it. At that height,
    // there is half as much as at a height of 0, at twice the height a quarter, and so on.
    virtual void setHaze(double distance, double height = 0) = 0;

    // Lets the wind blow. The vector says where it blows to, and its length is how fast, in units per second: 3
    // is a light wind, and 10 a strong one. Its y does nothing. It only moves what has a sway, such as
    // trees. There is no wind at first, and {0, 0, 0} stops it. It stays until it's set again. A
    // frame only has one wind, so set it before drawing.
    virtual void setWind(Vec3d velocity) = 0;

    virtual void drawMesh(const StaticMesh& mesh, const mat4x4& modelMatrix, const MeshLook& look = {}) = 0;

    // Looks like drawMesh for each of the copies, and is faster if there are many. They have their
    // own tints instead of the look's. The areas split up the copies: the first one has the first
    // copies, and so on. It's for copies that don't move, because then the areas stay the same. A
    // ModelCopies in game3d does all of this.
    virtual void drawCopies(const StaticMesh& mesh, std::span<const MeshCopy> copies, std::span<const CopiesArea> areas, const MeshLook& look = {}) = 0;

    virtual std::unique_ptr<ITriWriter<Vertex3dUV>> getTriangleWriter(uint32_t triCount) = 0;
};

class Canvas3dWrapper : public Canvas3d {
protected:
    Canvas3d* canvas{};
public:
    Canvas3dWrapper(Canvas3d* canvas) : canvas(canvas) {}
    bool isDrawable() override { return canvas->isDrawable(); }
    int width() override { return canvas->width(); }
    int height() override { return canvas->height(); }
    void setBackground(Color c) override { canvas->setBackground(c); }
    void line(Vec2d p1, Vec2d p2, mssm::Color c = WHITE) override { canvas->line(p1, p2, c); }
    void ellipse(Vec2d center, double w, double h, mssm::Color c = WHITE, mssm::Color f = mssm::TRANSPARENT) override { canvas->ellipse(center, w, h, c, f); }
    void arc(Vec2d center, double w, double h, double a, double alen, mssm::Color c = WHITE) override { canvas->arc(center, w, h, a, alen, c); }
    void chord(Vec2d center, double w, double h, double a, double alen, mssm::Color c = WHITE, mssm::Color f = mssm::TRANSPARENT) override
    { canvas->chord(center, w, h, a, alen, c, f); }
    void pie(Vec2d center, double w, double h, double a, double alen, mssm::Color c = WHITE, mssm::Color f = mssm::TRANSPARENT) override { canvas->pie(center, w, h, a, alen, c, f); }
    void rect(Vec2d corner, double w, double h, mssm::Color c = WHITE, mssm::Color f = mssm::TRANSPARENT) override { canvas->rect(corner, w, h, c, f); }
    void polygon(const std::vector<Vec2d> &points, mssm::Color c = WHITE, mssm::Color f = mssm::TRANSPARENT) override { canvas->polygon(points, c, f); }
    void polyline(const std::vector<Vec2d> &points, mssm::Color c = WHITE) override { canvas->polyline(points, c); }
    void points(const std::vector<Vec2d> &points, mssm::Color c = WHITE) override { canvas->points(points, c); }
    void polygon(std::initializer_list<Vec2d> points, mssm::Color c = WHITE, mssm::Color f = mssm::TRANSPARENT) override { canvas->polygon(points, c, f);}
    void polyline(std::initializer_list<Vec2d> points, mssm::Color c = WHITE) override { canvas->polyline(points, c); }
    void points(std::initializer_list<Vec2d> points, mssm::Color c = WHITE) override { canvas->points(points, c); }
    void text(Vec2d pos,
              const FontInfo &sizeAndFace,
              const std::string &str,
              mssm::Color textcolor = WHITE, HAlign hAlign = HAlign::left, VAlign vAlign = VAlign::baseline) override
    { canvas->text(pos, sizeAndFace, str, textcolor, hAlign, vAlign); }
    void textExtents(const FontInfo &sizeAndFace,
                     const std::string &str,
                     TextExtents &extents) override
    { canvas->textExtents(sizeAndFace, str, extents); }
    double textWidth(const FontInfo &sizeAndFace, const std::string &str) override { return canvas->textWidth(sizeAndFace, str); }
    std::vector<double> getCharacterXOffsets(const FontInfo &sizeAndFace,
                                             double startX,
                                             const std::string &text) override
    { return canvas->getCharacterXOffsets(sizeAndFace, startX, text); }
    void point(Vec2d pos, mssm::Color c = WHITE) override { canvas->point(pos, c); }
    void image(Vec2d pos, const Image &img, double alpha = 1.0) override { canvas->image(pos, img, alpha); }
    void image(Vec2d pos, const Image &img, Vec2d src, int srcw, int srch, double alpha = 1.0) override { canvas->image(pos, img, src, srcw, srch, alpha); }
    void image(Vec2d pos, double w, double h, const Image &img, double alpha = 1.0) override { canvas->image(pos, w, h, img, alpha); }
    void image(Vec2d pos, double w, double h, const Image &img, Vec2d src, int srcw, int srch, double alpha = 1.0) override
    { canvas->image(pos, w, h, img, src, srcw, srch, alpha); }
    void imageC(Vec2d center, double angle, const Image &img, double alpha = 1.0) override { canvas->imageC(center, angle, img, alpha); }
    void imageC(Vec2d center, double angle, const Image &img, Vec2d src, int srcw, int srch, double alpha = 1.0) override
    { canvas->imageC(center, angle, img, src, srcw, srch, alpha); }
    void imageC(Vec2d center, double angle, double w, double h, const Image &img, double alpha = 1.0) override { canvas->imageC(center, angle, w, h, img, alpha); }
    void imageC(Vec2d center,
                double angle,
                double w,
                double h,
                const Image &img,
                Vec2d src,
                int srcw,
                int srch, double alpha = 1.0) override
    { canvas->imageC(center, angle, w, h, img, src, srcw, srch, alpha); }
    bool hasEffects() const override { return canvas->hasEffects(); }
    std::shared_ptr<EffectInternal> createEffect(const std::string& code, const std::string& name, EffectBlend blend) override
    { return canvas->createEffect(code, name, blend); }
    void drawEffect(Vec2d corner, double w, double h, const Effect& effect, const std::vector<Image>& images, const EffectNumbers& numbers) override
    { canvas->drawEffect(corner, w, h, effect, images, numbers); }
    bool isClipped(Vec2d pos) const override { return canvas->isClipped(pos); }
    void pushClip(int x, int y, int w, int h, bool replace) override { canvas->pushClip(x, y, w, h, replace); }
    void popClip() override { canvas->popClip(); }
    void setClip(int x, int y, int w, int h) override { canvas->setClip(x, y, w, h); }
    void resetClip() override { canvas->resetClip(); }
    void setViewport(int x, int y, int w, int h) override { canvas->setViewport(x, y, w, h); }
    void resetViewport() override { canvas->resetViewport(); }

    // Canvas3d interface
public:
    void line3d(Vec3d p1, Vec3d p2, Color c) override { canvas->line3d(p1, p2, c); }
    void polygon3d(const std::vector<Vec3d> &points, mssm::Color c = WHITE, mssm::Color f = TRANS) override { canvas->polygon3d(points, c, f); }
    void setModelMatrix(mat4x4 &model) override { canvas->setModelMatrix(model); }
    void resetModelMatrix() override { canvas->resetModelMatrix(); }
    void setCameraParams(const mssm::CameraParams& params) override { canvas->setCameraParams(params);}
    void setCameraParams(Vec3d eye, Vec3d target, Vec3d up, double near, double far) override { canvas->setCameraParams(eye, target, up, near, far); }
    void setLightParams(Vec3d pos, Color color) override { canvas->setLightParams(pos, color); }
    void addLight(Vec3d pos, Color color, double distance) override { canvas->addLight(pos, color, distance); }
    void addSpotLight(Vec3d pos, Vec3d direction, double angle, Color color, double distance) override { canvas->addSpotLight(pos, direction, angle, color, distance); }
    void setShadowDistance(double distance) override { canvas->setShadowDistance(distance); }
    void setSky(const Image& panorama, double turnLeft = 0) override { canvas->setSky(panorama, turnLeft); }
    void clearSky() override { canvas->clearSky(); }
    void setSkyLight(double amount) override { canvas->setSkyLight(amount); }
    void setGlow(double amount) override { canvas->setGlow(amount); }
    void setBrightGlow(double amount) override { canvas->setBrightGlow(amount); }
    void setAmbientOcclusion(double distance, double amount = 1) override { canvas->setAmbientOcclusion(distance, amount); }
    void setExposure(double amount) override { canvas->setExposure(amount); }
    void setHaze(double distance, double height = 0) override { canvas->setHaze(distance, height); }
    void setWind(Vec3d velocity) override { canvas->setWind(velocity); }
    void drawMesh(const StaticMesh& mesh, const mat4x4& modelMatrix, const MeshLook& look = {}) override { canvas->drawMesh(mesh, modelMatrix, look); }
    void drawCopies(const StaticMesh& mesh, std::span<const MeshCopy> copies, std::span<const CopiesArea> areas, const MeshLook& look = {}) override { canvas->drawCopies(mesh, copies, areas, look); }
    std::unique_ptr<ITriWriter<Vertex3dUV>> getTriangleWriter(uint32_t triCount) override { return canvas->getTriangleWriter(triCount); }

    // Canvas2d interface
public:
    void pushGroup(std::string groupName) override { canvas->pushGroup(groupName); }
    void popGroup() override { canvas->popGroup(); }
    void polygonPattern(const std::vector<Vec2d> &points, Color c, Color f) override { canvas->polygonPattern(points, c, f); }
    void polygonPattern(std::initializer_list<Vec2d> points, Color c, Color f) override { canvas->polygonPattern(points, c, f); }
};



}

#endif // CANVAS3D_H
