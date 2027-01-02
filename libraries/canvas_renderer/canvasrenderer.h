#ifndef CANVASRENDERER_H
#define CANVASRENDERER_H

#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include "canvas3d.h"
#include "canvasbackend.h"
#include "canvasmeshloader.h"
#include "detailmarkers.h"
#include "image.h"
#include "staticmesh.h"
#include "textrenderer.h"

namespace mssm {

// A Canvas2d and Canvas3d for any graphics back end that implements CanvasBackend.
//
// It turns every shape into triangles and collects them, then gives the back end the
// whole frame at once. Neighboring shapes share one draw where they can, which is much
// faster than drawing them one at a time.
//
// Lines are 1 unit wide and cover whole pixels when their coordinates are whole numbers.
//
// 2D and 3D shapes appear in the order they are drawn, but depth decides which 3D shapes
// are in front of each other.
class CanvasRenderer : public Canvas3d {
private:
    CanvasBackend& backend;
    CanvasFrame    frame;
    TextureId      fontAtlas{NoTexture};
    TextRenderer   textRenderer;

    // The textures of the last 2D draw. The next one starts with the same, also in the next frame, so
    // the back end can use what it made for them again.
    CanvasTextures textures{};
    uint32_t       numTextures{0};
    uint32_t       texturesInUse{0};         // a bit for each that this frame has drawn
    bool           hasOtherTextures{false};  // whether this frame needed more than fit in one draw
    uint32_t       kind{0};                  // of the vertices that are added now

    CanvasRect              clip;      // the one in use now
    std::vector<CanvasRect> clipStack;
    CanvasRect              viewport;

    // Images drawn in this frame, so they stay alive until the back end has drawn them
    std::vector<std::shared_ptr<ImageInternal>> imagesInUse;

    // Effects and meshes drawn in this frame, for the same reason
    std::vector<std::shared_ptr<EffectInternal>> effectsInUse;
    std::vector<std::shared_ptr<StaticMeshInternal>> meshesInUse;

    // These stay the same from frame to frame, except for the model matrix
    CameraParams camera;
    Vec3f        lightPosition;
    Color        lightColor{WHITE};
    mat4x4       modelMatrix;

    // Whether something changed since the last 3D draw, so new shapes can't join it
    bool settingsChanged3d{true};

    // The shadows are for the camera and light of the first shape that has them
    struct HiddenCaster { // what isn't in view, but its shadow can be
        MeshId mesh;
        const MeshBox* box;
        std::vector<CanvasInstance> instances;
        TextureId cutOutTexture;
    };
    double       shadowDistance{0};
    CameraParams shadowCamera;
    Vec3f        shadowLight;
    bool         shadowsChanged{true}; // whether to check again if new shapes have shadows
    bool         hasShadows{false};    // whether they do
    std::vector<HiddenCaster> hiddenCasters;
    std::unordered_map<MeshId, size_t> hiddenCasterOf; // index into hiddenCasters

    // The sky stays the same from frame to frame too. Null without one.
    std::shared_ptr<ImageInternal> sky;
    double                         skyTurn{0};
    double                         skyLight{1};
    std::vector<CanvasDraw3d>      skyDraws; // go before everything else. They don't have an instance yet.

    double exposure{0}; // 0 is off
    double haze{0};     // the same as in CanvasDraw3d
    double hazeFall{0};

    double windTime{0}; // the same as in CanvasWind, but more precise
    double airMoved[2]{};

    double glow{1};        // of the program
    double brightGlow{0};  // the same for what is brighter than white. 0 is off.
    bool   hasGlow{true};  // whether the player wants it

    // The ambient occlusion is for the camera of the first shape that has it
    double occlusionDistance{0};
    double occlusionAmount{1};
    bool   isOcclusionAllowed{true}; // whether the player wants it
    mat4x4 occlusionView;            // the viewProjection of that camera
    bool   occlusionChanged{true};   // whether to check again if new shapes have it
    bool   hasOcclusion{false};      // whether they do

    // For the light's views. The first two are only kept to use their memory again.
    std::vector<CanvasCaster>   sortedCasters;
    std::vector<uint8_t>        viewsOfInstances;
    std::vector<const MeshBox*> casterBoxes; // of CanvasShadows::casters. Null with bones, or if it isn't known.
    std::unordered_map<uint32_t, MeshBox> bentBoxes; // of copies with bones, by CanvasInstance::firstBone

    // Copies of a mesh join its last draw, even if other shapes came after that. Depth decides
    // what is in front, so the order only matters for see-through shapes. Those that cast a
    // shadow or have ambient occlusion are in different draws than those that don't.
    std::unordered_map<MeshId, uint32_t> lastDraws[4];  // index into CanvasFrame::draws3d
    std::vector<bool>           drawsCast;              // whether each draw casts a shadow
    std::vector<const MeshBox*> drawBoxes;              // the box of each draw's mesh. See casterBoxes.
    std::vector<uint32_t>       instanceDraws;          // which draw each instance belongs to
    std::vector<CanvasInstance> sortedInstances;        // only kept to use its memory again
    bool                        instancesAreSorted{true};
    size_t firstWithSettings3d{0}; // the draws from here on have the current camera, light and clip
    size_t firstOpenDraw3d{0};     // a mesh can join from here on without passing a see-through shape

    // Only calculated again when it is needed after the camera or viewport changed
    mat4x4 viewProjection;
    // For drawCopies. It's only kept to use its memory again.
    struct AreaToDraw {
        float  order;     // lower ones come first
        size_t area;
        size_t firstCopy;
    };
    std::vector<AreaToDraw> areasToDraw;

    double farDetail{1};
    float  pixelsPerUnit{0}; // how many pixels something 1 unit large has, 1 unit away
    bool   viewChanged{true};

    bool          showsDetail{false};
    DetailMarkers detailMarkers; // for what is drawn with the current camera

    CanvasRect fullCanvas() const { return {0, 0, frame.width, frame.height}; }

    // Call this, then addVertex three times per triangle. It joins the last draw if it can. Returns
    // false if everything is clipped, so there is nothing to add.
    bool startTriangles();
    bool startTriangles(CanvasKind newKind, TextureId texture);
    void addDraw();
    uint32_t placeOf(TextureId texture); // in the last draw's textures. Starts a new draw if they are full.
    void forgetUnusedTextures();
    CanvasVertex makeVertex(Vec2d pos, Color c, Vec2d uv = {0, 0}) const;
    void addVertex(Vec2d pos, Color c, Vec2d uv = {0, 0});
    void addQuad(const CanvasVertex& a, const CanvasVertex& b, const CanvasVertex& c, const CanvasVertex& d);
    void addQuad(Vec2d a, Vec2d b, Vec2d c, Vec2d d, Color color);

    void fillPolygon(std::span<const Vec2d> points, Color c);
    void strokePath(std::span<const Vec2d> points, bool closed, Color c);
    void strokeLine(Vec2d start, Vec2d end, Color c); // a path with two points

    // Points along an ellipse. Angles are in radians and go counterclockwise.
    static std::vector<Vec2d> arcPoints(Vec2d center, double w, double h, double a, double alen);

    // Returns null if everything is clipped, so there is nothing to draw. The box is that of the mesh.
    CanvasDraw3d* startDraw3d(bool castsShadow, const MeshBox* box = nullptr);
    void addInstance(size_t drawIndex, const CanvasInstance& instance);
    void sortInstances(); // puts those of each draw together
    void sharedSettingsChanged3d(); // those that all copies in a draw have in common
    void addVertices3d(std::span<const Vertex3dUV> vertices, bool isLines);
    void calcViewProjection(mat4x4& result, const CameraParams& from) const;
    void updateViewProjection(); // if the camera or viewport changed

    // Whether any of the box could show. It can also be true for a box just outside.
    bool canSee(const MeshBox& box, const mat4x4& model);

    void removeHiddenLights();  // those that shine on nothing in view, at the end of the frame

    bool updateShadows();       // returns whether new shapes have shadows
    bool startShadows();        // for the current camera and light. Returns false if there can't be any.
    struct Ball {
        Vec3d  center;
        double radius;
    };
    Ball ballUpTo(double distance) const; // around all that the camera sees up to there
    void setThreeLightViews(const Ball& everything); // that has shadows
    void setSixLightViews(double far); // how far they see
    void collectCasters();      // at the end of the frame
    bool updateOcclusion();     // returns whether new solid shapes have ambient occlusion
    bool startOcclusion();      // for the current camera. Returns false if there can't be any.
    void scaleHalos();          // at the end of the frame
    void showSky();             // if this part of the window doesn't have one yet
    void insertSkies();         // at the end of the frame
    void sortCastersByView();
    void addBones(CanvasInstance& instance, std::span<const BoneMatrix> bones, const std::optional<MeshBox>& box); // the box is for sortCastersByView
    std::vector<CanvasInstance>& hiddenCopies(const StaticMesh& mesh, const CanvasMesh& canvasMesh, MeshId version); // that only cast a shadow

    // Of the mesh's versions, the one with the fewest triangles that looks the same from here.
    // The box is around the mesh, or empty if it isn't known.
    MeshId versionToDraw(CanvasMesh& mesh, const std::optional<MeshBox>& box, const mat4x4& model);
    std::optional<MeshId> versionToDraw(CanvasMesh& mesh, const CopiesArea& area); // nothing if its copies need different ones
    MeshId versionToDraw(const CanvasMesh& mesh, float distance, float scale) const;
    // How far a mesh's surface can move without looking different, in the mesh's own units
    float maxErrorAt(float distance, float scale) const;
    struct Nearest { float distance, scale; };
    Nearest nearestPoint(const MeshBox& box, const mat4x4& model) const; // to the camera, and the largest scale
    float toNextShape(const CanvasMesh& mesh, MeshId version, const mat4x4& model); // for CanvasInstance

    // Whether copies are so far away that a flat picture is drawn instead. distance is to them, and scale is the one of
    // their matrices.
    // For those at the change, it's how much of the flat picture there is, and otherwise 0 or 1.
    float farPicturePart(const FarPicture& picture, float distance, float scale) const;
    // Whether none of the copies are drawn with this mesh, because all of them are too near or too far away
    bool leavesOutAll(const FarPicture& picture, const CopiesArea& area);

    struct Range { float nearest, farthest; };
    Range distancesTo(const CopiesArea& area) const; // from the camera

    // For drawMesh and drawCopies
    struct MeshKind {
        bool isOpaque;
        bool castsShadow;
        bool isOccluded;
        bool isCutOut; // only if it's opaque
        bool isFading{false}; // see CanvasInstance::fade. It's also a cut-out then.
    };
    CanvasInstance instanceWith(const MeshLook& look, const CanvasMesh& mesh) const;
    void moveWind(double seconds); // without its place and bones
    // Returns which draw copies of this version can join, or nothing if everything is clipped
    std::optional<size_t> drawFor(const StaticMesh& mesh, const CanvasMesh& canvasMesh, MeshId version, const MeshKind& kind);
    // The instance has all that they have in common
    void addCopies(const StaticMesh& mesh, CanvasMesh& canvasMesh, MeshId version, std::span<const MeshCopy> copies,
                   CanvasInstance instance, MeshKind kind, bool isHidden);

    // If the program shows them, and the mesh has more than one version
    void addDetailMarker(CanvasMesh& mesh, MeshId version, const CanvasInstance& instance);
    void drawDetailMarkers(); // call it before the camera changes

    class TriangleWriter;

    void drawImage(Vec2d center, double angle, double w, double h, const Image& img,
                   Vec2d src, double srcw, double srch, double alpha);

public:
    // The back end must outlive the canvas
    explicit CanvasRenderer(CanvasBackend& backend);
    ~CanvasRenderer();

    CanvasRenderer(const CanvasRenderer&) = delete;
    CanvasRenderer& operator=(const CanvasRenderer&) = delete;

    // Call these around each frame. The size is the window's size in its own units,
    // which are the units that mouse positions use.
    // The seconds since the last frame are for the wind
    void beginFrame(int width, int height, double seconds = 0);
    void endFrame();

    // These are for the player's settings, so they apply to all of a frame. Call them before beginFrame.
    // A smaller shadow map is faster, but the edges of shadows are rougher. With 0 there are no
    // shadows, even if the program turns them on. The size must be even.
    void setShadowMapSize(int size);
    void setSmoothEdges(bool smooth) { frame.smoothEdges = smooth; } // of everything but text and ellipses
    void setGlowAllowed(bool allowed) { hasGlow = allowed; } // without it, nothing has a halo
    void setOcclusionAllowed(bool allowed); // without it, there is no ambient occlusion
    void setFarDetail(double amount) { farDetail = amount; } // with 0.5, models get their simpler versions twice as near

    void setShowDetail(bool isShown) { showsDetail = isShown; } // with a marker above each model. See DetailMarkers.

    // Canvas2d interface
    bool isDrawable() override { return frame.width > 0 && frame.height > 0; }
    int  width() override { return frame.width; }
    int  height() override { return frame.height; }
    void setBackground(Color c) override { frame.background = c; }

    void line(Vec2d p1, Vec2d p2, Color c = WHITE) override;
    void ellipse(Vec2d center, double w, double h, Color c = WHITE, Color f = TRANSPARENT) override;
    void arc(Vec2d center, double w, double h, double a, double alen, Color c = WHITE) override;
    void chord(Vec2d center, double w, double h, double a, double alen, Color c = WHITE, Color f = TRANSPARENT) override;
    void pie(Vec2d center, double w, double h, double a, double alen, Color c = WHITE, Color f = TRANSPARENT) override;
    void rect(Vec2d corner, double w, double h, Color c = WHITE, Color f = TRANSPARENT) override;

    // The fill is only right for polygons that don't cross themselves
    void polygon(const std::vector<Vec2d>& points, Color border, Color fill = TRANSPARENT) override;
    void polygon(std::initializer_list<Vec2d> points, Color border, Color fill = TRANSPARENT) override;
    void polyline(const std::vector<Vec2d>& points, Color color) override;
    void polyline(std::initializer_list<Vec2d> points, Color color) override;
    void point(Vec2d pos, Color c) override;
    void points(const std::vector<Vec2d>& points, Color c) override;
    void points(std::initializer_list<Vec2d> points, Color c) override;

    void text(Vec2d pos, const FontInfo& sizeAndFace, const std::string& str, Color textcolor = WHITE,
              HAlign hAlign = HAlign::left, VAlign vAlign = VAlign::baseline) override;
    void textExtents(const FontInfo& sizeAndFace, const std::string& str, TextExtents& extents) override;
    double textWidth(const FontInfo& sizeAndFace, const std::string& str) override;
    std::vector<double> getCharacterXOffsets(const FontInfo& sizeAndFace, double startX, const std::string& text) override;

    // Images must come from a CanvasImageLoader with the same back end
    void image(Vec2d pos, const Image& img, double alpha = 1.0) override;
    void image(Vec2d pos, const Image& img, Vec2d src, int srcw, int srch, double alpha = 1.0) override;
    void image(Vec2d pos, double w, double h, const Image& img, double alpha = 1.0) override;
    void image(Vec2d pos, double w, double h, const Image& img, Vec2d src, int srcw, int srch, double alpha = 1.0) override;
    void imageC(Vec2d center, double angle, const Image& img, double alpha = 1.0) override;
    void imageC(Vec2d center, double angle, const Image& img, Vec2d src, int srcw, int srch, double alpha = 1.0) override;
    void imageC(Vec2d center, double angle, double w, double h, const Image& img, double alpha = 1.0) override;
    void imageC(Vec2d center, double angle, double w, double h, const Image& img, Vec2d src, int srcw, int srch, double alpha = 1.0) override;

    bool hasEffects() const override { return backend.hasEffects(); }
    std::shared_ptr<EffectInternal> createEffect(const std::string& code, const std::string& name, EffectBlend blend) override;
    void drawEffect(Vec2d corner, double w, double h, const Effect& effect, const std::vector<Image>& images, const EffectNumbers& numbers) override;

    bool isClipped(Vec2d pos) const override;
    void pushClip(int x, int y, int w, int h, bool replace) override;
    void popClip() override;
    void setClip(int x, int y, int w, int h) override;
    void resetClip() override;

    // Squeezes the whole canvas into a rectangle
    void setViewport(int x, int y, int w, int h) override;
    void resetViewport() override;

    // Canvas3d interface. A change to the camera or light affects what is drawn after it, even
    // in the same frame.
    void line3d(Vec3d p1, Vec3d p2, Color c) override;
    void polygon3d(const std::vector<Vec3d>& points, Color border, Color fill) override; // flat and convex
    void setModelMatrix(mat4x4& model) override; // for lines, polygons and triangle writers
    void resetModelMatrix() override;
    void setCameraParams(const CameraParams& params) override;
    void setCameraParams(Vec3d eye, Vec3d target, Vec3d up, double near, double far) override;
    void setLightParams(Vec3d pos, Color color) override;
    void addLight(Vec3d pos, Color color, double distance) override;
    void addSpotLight(Vec3d pos, Vec3d direction, double angle, Color color, double distance) override;
    void setShadowDistance(double distance) override;
    void setSky(const Image& panorama, double turnLeft = 0) override;
    void clearSky() override;
    void setSkyLight(double amount) override;
    void setGlow(double amount) override;
    void setBrightGlow(double amount) override;
    void setAmbientOcclusion(double distance, double amount = 1) override;
    void setExposure(double amount) override;
    void setHaze(double distance, double height = 0) override;
    void setWind(Vec3d velocity) override;

    // The mesh must come from a CanvasMeshLoader with the same back end. Nothing is sent to it
    // if the mesh and its shadow are completely out of view.
    void drawMesh(const StaticMesh& mesh, const mat4x4& modelMatrix, const MeshLook& look = {}) override;
    void drawCopies(const StaticMesh& mesh, std::span<const MeshCopy> copies, std::span<const CopiesArea> areas, const MeshLook& look = {}) override;

    // Draws when finish() is called. It must not outlive the canvas.
    std::unique_ptr<ITriWriter<Vertex3dUV>> getTriangleWriter(uint32_t triCount) override;

    void pushGroup(std::string /*groupName*/) override {}
    void popGroup() override {}
    void polygonPattern(const std::vector<Vec2d>& points, Color c = WHITE, Color f = TRANSPARENT) override { polygon(points, c, f); }
    void polygonPattern(std::initializer_list<Vec2d> points, Color c = WHITE, Color f = TRANSPARENT) override { polygon(points, c, f); }
};

} // namespace mssm

#endif // CANVASRENDERER_H
