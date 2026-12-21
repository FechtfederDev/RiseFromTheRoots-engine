// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/FloatingAid.h"
#include "RTTR_Assert.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/frame/FrameContext.h"
#include "hd/HdAssets.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "s25util/colors.h"
#include <algorithm>
#include <cmath>

namespace graphicsMod::floatingAid {

namespace {
    constexpr float MS_PER_S = 1000.f;
    /// A shadow that answers the pulse fully gets this many times fainter than it gets smaller: an object rising from
    /// the ground leaves a fainter shadow sooner than a much smaller one
    constexpr float SHADOW_FADE_PER_SIZE = 2.f;
    /// A symbol is scaled about the point at this share of the way from its foot (the origin of the bitmap) to the
    /// top of the bitmap: its middle, so it grows to all sides and its foot stays over the shadow
    constexpr float PIVOT_SHARE = 0.5f;
    /// The phases of the nodes: a stream of hashes of its own (the salt keeps it apart from other features with the
    /// same keys)
    constexpr math::GridHash PHASE_HASH(math::HASH_KEYS_C);
    constexpr uint32_t PHASE_SALT = 0x464c4f54u;
} // namespace

Params getParams()
{
    Params params;
    params.pulse = static_cast<float>(reg::value(reg::Key::construction_aid_pulse_percent)) / math::PERCENT;
    params.periodS = static_cast<float>(reg::value(reg::Key::construction_aid_period_ms)) / MS_PER_S;
    params.heightPx = static_cast<float>(reg::value(reg::Key::construction_aid_height_px));
    params.shadowAnswer = static_cast<float>(reg::value(reg::Key::construction_aid_shadow_percent)) / math::PERCENT;
    params.phaseSpread = static_cast<float>(reg::value(reg::Key::construction_aid_phase_percent)) / math::PERCENT;
    params.shadowOpacity =
      static_cast<float>(reg::value(reg::Key::construction_aid_shadow_opacity_percent)) / math::PERCENT;
    return params;
}

float getPhase(const MapPoint pt, const float phaseSpread)
{
    RTTR_Assert(phaseSpread >= 0.f && phaseSpread <= 1.f);
    return phaseSpread * PHASE_HASH.unit(pt.x, pt.y, PHASE_SALT);
}

Pose getPose(const double seconds, const float phase, const Params& params)
{
    RTTR_Assert(params.periodS > 0.f);
    const double turns = seconds / static_cast<double>(params.periodS) + static_cast<double>(phase);
    const auto wave = static_cast<float>(std::sin(math::TWO_PI * (turns - std::floor(turns))));
    const float growth = params.pulse * wave;
    const float shadowShrink = params.shadowAnswer * growth;
    Pose pose;
    pose.symbolScale = 1.f + growth;
    pose.liftPx = params.heightPx;
    pose.shadowScale = 1.f - shadowShrink;
    pose.shadowAlpha = params.shadowOpacity * std::clamp(1.f - SHADOW_FADE_PER_SIZE * shadowShrink, 0.f, 1.f);
    return pose;
}

Layer makeLayer(const unsigned texture, const Placement& placement, const PointF& pivot, const float scale,
                const float liftPx, const unsigned color)
{
    RTTR_Assert(placement.texSize.x > 0.f && placement.texSize.y > 0.f);
    const auto margin = static_cast<float>(placement.margin);
    const PointF size = PointF(placement.size) + PointF::all(2.f * margin);
    const PointF topLeft = PointF(placement.origin - placement.bitmapOrigin) - PointF::all(margin);
    const PointF texEnd = size / placement.texSize;
    const std::array<PointF, QUAD_CORNERS> corners = {topLeft, topLeft + PointF(0.f, size.y), topLeft + size,
                                                      topLeft + PointF(size.x, 0.f)};
    Layer layer;
    layer.texture = texture;
    layer.texCoords = {PointF(0.f, 0.f), PointF(0.f, texEnd.y), texEnd, PointF(texEnd.x, 0.f)};
    for(unsigned i = 0; i < QUAD_CORNERS; i++)
        layer.vertices[i] = pivot + (corners[i] - pivot) * scale - PointF(0.f, liftPx);
    layer.color = color;
    return layer;
}

std::optional<Symbol> getSymbol(const glArchivItem_Bitmap& bmp, const MapPoint pt, const Position& origin,
                                const unsigned color)
{
    if(reg::value(reg::Key::construction_aid_float) == 0 || !hdAssets::isActive())
        return std::nullopt;
    const hdAssets::DirectTexture* hdTex = hdAssets::getDirectTexture(bmp);
    if(!hdTex || !hdTex->patch.texture || !hdTex->patch.body)
        return std::nullopt;
    const Params params = getParams();
    const Pose pose = getPose(frame::getWindSeconds(), getPhase(pt, params.phaseSpread), params);
    const Placement placement{bmp.getSize(), bmp.getOrigin(), hdTex->margin, hdTex->texSize, origin};
    const PointF foot(origin);
    const PointF middle(foot.x, foot.y - static_cast<float>(bmp.getOrigin().y) * PIVOT_SHARE);
    const auto shadowAlpha = static_cast<unsigned>(std::lround(static_cast<float>(getAlpha(color)) * pose.shadowAlpha));
    Symbol symbol;
    symbol.shadow =
      makeLayer(hdTex->patch.texture, placement, foot, pose.shadowScale, 0.f, setAlpha(color, shadowAlpha));
    symbol.body = makeLayer(hdTex->patch.body, placement, middle, pose.symbolScale, pose.liftPx, color);
    return symbol;
}

frame::SpriteArrays getArrays(const Layer& layer)
{
    frame::SpriteArrays arrays;
    arrays.vertices = &layer.vertices[0].x;
    arrays.texCoords = &layer.texCoords[0].x;
    arrays.color = {static_cast<GLubyte>(getRed(layer.color)), static_cast<GLubyte>(getGreen(layer.color)),
                    static_cast<GLubyte>(getBlue(layer.color)), static_cast<GLubyte>(getAlpha(layer.color))};
    return arrays;
}

SymbolChoiceScope::SymbolChoiceScope() : wasHdEnabled_(hdAssets::isAreaEnabled(hdAssets::Area::World))
{
    if(reg::value(reg::Key::construction_aid_hd) == 0)
        hdAssets::setAreaEnabled(hdAssets::Area::World, false);
}

SymbolChoiceScope::~SymbolChoiceScope()
{
    hdAssets::setAreaEnabled(hdAssets::Area::World, wasHdEnabled_);
}

} // namespace graphicsMod::floatingAid
