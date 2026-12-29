#include "effect.h"

#include <fstream>
#include <sstream>
#include <stdexcept>

#include "canvas2d.h"
#include "paths.h"

namespace mssm {

Effect::Effect(Canvas2d& g, const std::string& filename, EffectBlend blend)
{
    std::ifstream file(Paths::findAsset(filename), std::ios::binary);
    if (!file) {
        throw std::runtime_error("Could not open the shader " + filename + ". Is it in the assets folder?");
    }
    std::stringstream code;
    code << file.rdbuf();
    effect = g.createEffect(code.str(), filename, blend);
}

Effect Effect::fromText(Canvas2d& g, const std::string& code, EffectBlend blend)
{
    Effect result;
    result.effect = g.createEffect(code, "text", blend);
    return result;
}

std::shared_ptr<EffectInternal> Canvas2d::createEffect(const std::string& /*code*/, const std::string& /*name*/, EffectBlend /*blend*/)
{
    throw std::runtime_error("This graphics back end has no effects. mssm_graphics_webgpu does. Check hasEffects() before making an Effect.");
}

void Canvas2d::drawEffect(Vec2d /*corner*/, double /*w*/, double /*h*/, const Effect& /*effect*/, const std::vector<Image>& /*images*/,
                          const EffectNumbers& /*numbers*/)
{
    throw std::logic_error("This graphics back end has no effects");
}

} // namespace mssm
