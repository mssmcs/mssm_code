#include <gtest/gtest.h>
#include <stdexcept>
#include <vector>

#include "offscreenimage.h"
#include "webgpu_context.h"
#include "webgpu_lasting_backend.h"

using namespace mssm;

namespace {

std::vector<CanvasVertex> rectangle(float x, float y, float width, float height, CanvasKind kind)
{
    const uint32_t kindNumber = makeKind(kind, 0);
    CanvasVertex topLeft{x, y, 0, 0, WHITE, kindNumber};
    CanvasVertex topRight{x + width, y, 1, 0, WHITE, kindNumber};
    CanvasVertex bottomLeft{x, y + height, 0, 1, WHITE, kindNumber};
    CanvasVertex bottomRight{x + width, y + height, 1, 1, WHITE, kindNumber};
    return {topLeft, bottomLeft, topRight, topRight, bottomLeft, bottomRight};
}

} // namespace

TEST(WebGpuLastingBackend, RestoresEverythingAfterTheGpuIsLost)
{
    WebGpuContext context;
    try {
        context.connect();
    }
    catch (const std::runtime_error& e) {
        GTEST_SKIP() << e.what();
    }
    WebGpuLastingBackend backend(context, OffscreenImage::Format);

    // Some are gone again, so the others' numbers have gaps
    TextureId gone = backend.createTexture(4, 4, TextureFormat::RGBA, TextureFilter::Sharp);
    TextureId picture = backend.createTexture(2, 2, TextureFormat::RGBA, TextureFilter::Sharp);
    const Color pixels[] = {RED, GREEN, BLUE, WHITE};
    backend.updateTexture(picture, {0, 0, 2, 2}, pixels, 2 * sizeof(Color));
    backend.updateTexture(picture, {1, 1, 1, 1}, &YELLOW, sizeof(Color)); // only a part
    backend.destroyTexture(gone);

    const Vec3d toCamera{0, 0, 1};
    const std::vector<Vertex3dUV> corners{
        {{0, -1, 0.5}, toCamera, PURPLE, {0, 0}}, {{1, -1, 0.5}, toCamera, PURPLE, {1, 0}},
        {{1, 0, 0.5}, toCamera, PURPLE, {1, 1}}, {{0, 0, 0.5}, toCamera, PURPLE, {0, 1}}};
    MeshId original = backend.createMesh(corners, {0, 1, 2, 0, 2, 3});
    MeshId simpler = backend.createSimplerMesh(original, {0, 1, 2});
    backend.destroyMesh(original); // the simpler one stays
    auto moved = corners;
    for (auto& corner : moved) {
        corner.pos.x -= 0.5f;
    }
    backend.setNextShape(simpler, moved);

    const std::string code = "fn effect(uv: vec2f) -> vec4f { return vec4f(uv, 0.0, 1.0); }";
    EffectId goneEffect = backend.createEffect(code, "gone", EffectBlend::over).id;
    EffectId effect = backend.createEffect(code, "effect", EffectBlend::over).id;
    backend.destroyEffect(goneEffect);

    // The picture at the top left, the effect at the top right, and the mesh at the bottom right
    CanvasFrame frame;
    frame.width = 40;
    frame.height = 40;
    frame.vertices = rectangle(0, 0, 20, 20, CanvasKind::Picture);
    auto withEffect = rectangle(20, 0, 20, 20, CanvasKind::Plain);
    frame.vertices.insert(frame.vertices.end(), withEffect.begin(), withEffect.end());
    CanvasDraw draw;
    draw.clip = {0, 0, 40, 40};
    draw.vertexCount = 6;
    draw.textures[0] = picture;
    frame.draws.push_back(draw);
    draw.textures = {};
    draw.firstVertex = 6;
    draw.effect = effect;
    frame.draws.push_back(draw);
    frame.effectNumbers.emplace_back();
    CanvasInstance instance;
    mat4x4_identity(instance.model);
    instance.glows = 1;
    frame.instances.push_back(instance);
    instance.toNextShape = 1;
    frame.instances.push_back(instance);
    CanvasDraw3d draw3d;
    draw3d.mesh = simpler;
    draw3d.clip = draw.clip;
    draw3d.instanceCount = 2;
    mat4x4_identity(draw3d.viewProjection);
    frame.draws3d.push_back(draw3d);

    auto show = [&] {
        OffscreenImage image(context, 40, 40);
        backend.setTarget(image.view(), 40, 40);
        backend.draw(frame);
        return image.read();
    };
    const auto before = show();
    EXPECT_EQ(before[5 * 40 + 5], RED);
    EXPECT_EQ(before[15 * 40 + 15], YELLOW);
    EXPECT_NE(before[10 * 40 + 30], BLACK); // the effect
    EXPECT_EQ(before[35 * 40 + 35], PURPLE);
    EXPECT_EQ(before[37 * 40 + 18], PURPLE); // the second one, in the next shape
    EXPECT_EQ(before[35 * 40 + 5], BLACK);

    wgpuDeviceDestroy(context.getDevice());
    EXPECT_TRUE(context.isLost());
    backend.updateTexture(picture, {0, 0, 1, 1}, &RED, sizeof(Color)); // does no harm
    backend.disconnect();
    context.disconnect();
    context.connect();
    backend.reconnect(context, OffscreenImage::Format);
    EXPECT_FALSE(context.isLost());
    EXPECT_EQ(show(), before);

    // New ones don't get the number of an old one
    TextureId newer = backend.createTexture(1, 1, TextureFormat::RGBA, TextureFilter::Sharp);
    EXPECT_GT(newer, picture);
    EXPECT_GT(backend.createMesh(corners, {0, 1, 2}), simpler);
    EXPECT_GT(backend.createEffect(code, "newer", EffectBlend::over).id, effect);
}
