// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewChainFlow.h"
#include "RTTR_Assert.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/farview/FarViewBlueprint.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewOverlay.h"
#include "graphicsMod/farview/FarViewRoadLooks.h"
#include "graphicsMod/farview/FarViewThreads.h"
#include "graphicsMod/farview/FarViewWorkshops.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/maplook/MapLook.h"
#include "graphicsMod/roadglow/RoadGlow.h"
#include "graphicsMod/ui/UiMenuTreeMotion.h"
#include "graphicsMod/ui/UiPainter.h"
#include "world/GameWorldViewer.h"
#include <glad/glad.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace graphicsMod::farView::chainFlow {

namespace {
    namespace tok = uiTokens;
    namespace motion = uiMenuTree::motion;

    /// The goods go to the workshops of the chosen types in amber and away from them in turquoise: warm against cold,
    /// both bright on the slate blue and apart from the copper of the roads
    constexpr tok::Rgba SUPPLY(0xff, 0xb0, 0x40, 0xff);
    constexpr tok::Rgba DELIVERY(0x50, 0xe0, 0xe0, 0xff);
    /// Radius of the soft halo and of the core of a light in pixels of the interface, the opacity of the halo
    constexpr float HALO_PX = 11.f;
    constexpr float CORE_PX = 4.5f;
    constexpr float HALO_SHARE = 0.35f;
    /// A light draws a short trail of this many fainter and smaller cores behind it, this far apart
    constexpr unsigned TRAIL_CORES = 3;
    constexpr float TRAIL_STEP_PX = 4.f;
    /// Each core of the trail is this much smaller and fainter than the one before
    constexpr float TRAIL_SHRINK = 0.18f;
    constexpr float TRAIL_FADE = 0.28f;
    /// A light fades in and out over this length at the ends of a way
    constexpr float FADE_PX = 24.f;
    /// Share of the lights of the flow over the gold roads and their threads: a hint of the way the goods go, under
    /// the roads of the chain
    constexpr float FLOW_SHARE = 0.5f;

    tok::Rgba scaled(const tok::Rgba color, const float opacity)
    {
        return tok::withAlpha(color, std::clamp(opacity, 0.f, 1.f));
    }

    /// The path of a way with the bends of the light of the roads rounded, and the opacity of the lights at each of its
    /// points
    struct Path
    {
        std::vector<PointF> points;
        std::vector<float> lengths;
        std::vector<float> opacities;
    };

    Path getPath(const std::vector<PointF>& points, const std::vector<float>& opacities, const float maxDeviation)
    {
        RTTR_Assert(opacities.size() == points.size());
        std::vector<std::array<roadGlow::Vec2, 2>> pieces;
        for(size_t i = 0; i + 1 < points.size(); i++)
            pieces.push_back({{{points[i].x, points[i].y}, {points[i + 1].x, points[i + 1].y}}});
        Path path;
        const roadGlow::Lines lines = roadGlow::roundBends(pieces, maxDeviation);
        RTTR_Assert(lines.ends.size() == pieces.size());
        size_t first = 0;
        for(size_t i = 0; i < lines.ends.size(); i++)
        {
            const size_t last = lines.ends[i] - 1;
            // (each line starts where the one before it ends)
            for(size_t k = path.points.empty() ? first : first + 1; k <= last; k++)
            {
                const float share = static_cast<float>(k - first) / static_cast<float>(last - first);
                path.opacities.push_back(opacities[i] + ((opacities[i + 1] - opacities[i]) * share));
                path.points.emplace_back(lines.points[k][0], lines.points[k][1]);
            }
            first = lines.ends[i];
        }
        path.lengths = motion::getArcLengths(path.points);
        return path;
    }

    /// The opacity of the lights at a length along the path
    float getOpacityAt(const Path& path, const float length)
    {
        const auto it = std::upper_bound(path.lengths.begin(), path.lengths.end(), length);
        const auto after =
          std::clamp<size_t>(static_cast<size_t>(std::distance(path.lengths.begin(), it)), 1, path.points.size() - 1);
        const float start = path.lengths[after - 1], piece = path.lengths[after] - start;
        const float share = piece > 0.f ? std::clamp((length - start) / piece, 0.f, 1.f) : 0.f;
        return path.opacities[after - 1] + ((path.opacities[after] - path.opacities[after - 1]) * share);
    }

    void addLight(uiPainter::Batch& batch, const Path& path, const float at, const float perPixel,
                  const tok::Rgba color, const float opacity)
    {
        const PointF pos = motion::getPointAt(path.points, path.lengths, at);
        batch.glow(pos, HALO_PX * perPixel, scaled(color, opacity * HALO_SHARE));
        batch.glow(pos, CORE_PX * perPixel, scaled(color, opacity));
        for(unsigned i = 1; i <= TRAIL_CORES; i++)
        {
            const float back = at - static_cast<float>(i) * TRAIL_STEP_PX * perPixel;
            if(back <= 0.f)
                break;
            const auto step = static_cast<float>(i);
            batch.glow(motion::getPointAt(path.points, path.lengths, back),
                       CORE_PX * perPixel * (1.f - TRAIL_SHRINK * step),
                       scaled(color, opacity * (1.f - TRAIL_FADE * step)));
        }
    }
} // namespace

Params getParams()
{
    const auto share = [](const reg::Key key) { return static_cast<float>(reg::value(key)) / 100.f; };
    return Params{FLOW_SHARE * share(reg::Key::far_view_workshop_chain_percent)
                    * share(reg::Key::far_view_workshop_chain_pulse_percent),
                  static_cast<float>(std::max(1, reg::value(reg::Key::far_view_workshop_chain_period_s))),
                  static_cast<float>(reg::value(reg::Key::far_view_workshop_chain_speed_px))};
}

tok::Rgba getColor(const bool isSupply)
{
    return isSupply ? SUPPLY : DELIVERY;
}

std::vector<float> getLightPositions(const float length, const float speed, const float spacing, const float phase,
                                     const double seconds)
{
    if(!(speed > 0.f) || !(spacing > 0.f) || !(length > 0.f))
        return {};
    // (in double: the seconds run on for hours)
    const double travelled = (seconds - static_cast<double>(phase)) * static_cast<double>(speed);
    double first = std::fmod(travelled, static_cast<double>(spacing));
    if(first < 0.)
        first += static_cast<double>(spacing);
    std::vector<float> positions;
    for(unsigned i = 0;; i++)
    {
        const double at = first + static_cast<double>(i) * static_cast<double>(spacing);
        if(at >= static_cast<double>(length))
            break;
        positions.push_back(static_cast<float>(at));
    }
    return positions;
}

float getFade(const float position, const float length, const float fade)
{
    if(!(fade > 0.f))
        return 1.f;
    return std::min(math::smoothstep(0.f, fade, position), math::smoothstep(0.f, fade, length - position));
}

std::vector<float> getNodeOpacities(const std::vector<float>& lights)
{
    if(lights.empty())
        return {};
    std::vector<float> opacities{lights.front()};
    for(size_t i = 1; i < lights.size(); i++)
        opacities.push_back(std::min(lights[i - 1], lights[i]));
    opacities.push_back(lights.back());
    return opacities;
}

void draw(const frame::FrameContext& context, const goods::Threads& threads)
{
    const Params params = getParams();
    const std::vector<blueprint::GoldWay>& ways = blueprint::getGoldWays();
    if(!showsEconomyPlan() || !(params.opacity > 0.f) || ways.empty() || !context.world.viewer
       || !mapLook::isGlowing(context))
        return;
    const GameWorldViewer& viewer = *context.world.viewer;
    roads::FrameLooks looks(viewer);
    const float perPixel = workshops::getWorldPxPerInterfacePx(context);
    const float speed = params.speedPx * perPixel;
    const float spacing = speed * params.period;
    const float maxDeviation =
      roadGlow::getMaxDeviation(static_cast<unsigned>(reg::value(reg::Key::map_look_roads_smooth)));
    const double seconds = overlay::getSeconds();
    uiPainter::Batch batch;
    for(const blueprint::GoldWay& way : ways)
    {
        const std::vector<PointF> points = threads.placeWay(viewer.getWorld(), way.nodes);
        if(points.size() < 2)
            continue;
        const Path path = getPath(points, getNodeOpacities(looks.getLights(way.nodes)), maxDeviation);
        const float length = path.lengths.back();
        // (the goods arrive at a workshop when its own goods leave it)
        const float phase = way.isSupply ? 0.f : params.period / 2.f;
        for(const float at : getLightPositions(length, speed, spacing, phase, seconds))
        {
            const float light = getOpacityAt(path, at) * getFade(at, length, FADE_PX * perPixel);
            if(light > 0.f)
                addLight(batch, path, at, perPixel, getColor(way.isSupply), params.opacity * way.share * light);
        }
    }
    glPushAttrib(GL_COLOR_BUFFER_BIT | GL_ENABLE_BIT | GL_CURRENT_BIT);
    glEnable(GL_BLEND);
    // The lights shine: they are added to the map
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    batch.draw();
    glPopAttrib();
}

} // namespace graphicsMod::farView::chainFlow
