// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewChainFlow.h"
#include "RTTR_Assert.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewOverlay.h"
#include "graphicsMod/farview/FarViewThreads.h"
#include "graphicsMod/farview/FarViewWorkshops.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/maplook/MapLook.h"
#include "graphicsMod/roadglow/RoadGlow.h"
#include "graphicsMod/ui/UiMenuTreeMotion.h"
#include "graphicsMod/ui/UiPainter.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include <glad/glad.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <tuple>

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
    /// Lights nearer than this to one already drawn of the same direction are left out (in pixels of the world): the
    /// ways of many workshops to the same partner share their roads and their lights
    constexpr float SAME_LIGHT_PX = 2.f;

    tok::Rgba scaled(const tok::Rgba color, const float opacity)
    {
        return tok::withAlpha(color, std::clamp(opacity, 0.f, 1.f));
    }

    /// The path of a way with the bends of the light of the roads rounded, and for each of its pieces whether the
    /// viewer may see the lights on it
    struct Path
    {
        std::vector<PointF> points;
        std::vector<float> lengths;
        std::vector<bool> isSeen;
    };

    Path getPath(const GameWorldViewer& viewer, const std::vector<MapPoint>& nodes, const std::vector<PointF>& points,
                 const float maxDeviation)
    {
        RTTR_Assert(nodes.size() == points.size());
        const auto isSeen = [&viewer](const MapPoint pt) {
            return viewer.getVisibility(pt) == Visibility::Visible
                   && isOwnLand(viewer.getPlayerId(), viewer.getWorld().getNode(pt).owner);
        };
        std::vector<std::array<roadGlow::Vec2, 2>> pieces;
        std::vector<bool> isPieceSeen;
        for(size_t i = 0; i + 1 < points.size(); i++)
        {
            if(points[i].x == points[i + 1].x && points[i].y == points[i + 1].y)
                continue;
            pieces.push_back({{{points[i].x, points[i].y}, {points[i + 1].x, points[i + 1].y}}});
            isPieceSeen.push_back(isSeen(nodes[i]) && isSeen(nodes[i + 1]));
        }
        Path path;
        const roadGlow::Lines lines = roadGlow::roundBends(pieces, maxDeviation);
        size_t first = 0;
        for(size_t i = 0; i < lines.ends.size(); i++)
        {
            // (each line starts where the one before it ends)
            for(size_t k = path.points.empty() ? first : first + 1; k < lines.ends[i]; k++)
            {
                if(!path.points.empty())
                    path.isSeen.push_back(isPieceSeen[i]);
                path.points.emplace_back(lines.points[k][0], lines.points[k][1]);
            }
            first = lines.ends[i];
        }
        path.lengths = motion::getArcLengths(path.points);
        return path;
    }

    /// The piece of the path a length along it lies on
    size_t getPieceAt(const Path& path, const float length)
    {
        const auto it = std::upper_bound(path.lengths.begin(), path.lengths.end(), length);
        const auto after = static_cast<size_t>(std::distance(path.lengths.begin(), it));
        return std::clamp<size_t>(after, 1, path.points.size() - 1) - 1;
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

float getSpeedPx()
{
    return static_cast<float>(reg::value(reg::Key::far_view_workshop_chain_speed_px));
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

void draw(const frame::FrameContext& context, const goods::Threads& threads, const std::vector<Flow>& flows,
          const float period)
{
    if(flows.empty() || !context.world.viewer || !mapLook::isGlowing(context))
        return;
    const GameWorldViewer& viewer = *context.world.viewer;
    const GameWorldBase& world = viewer.getWorld();
    const float perPixel = workshops::getWorldPxPerInterfacePx(context);
    const float speed = getSpeedPx() * perPixel;
    const float spacing = speed * period;
    const float maxDeviation =
      roadGlow::getMaxDeviation(static_cast<unsigned>(reg::value(reg::Key::map_look_roads_smooth)));
    const double seconds = overlay::getSeconds();
    uiPainter::Batch batch;
    std::set<std::tuple<bool, long, long>> isDrawn;
    for(const Flow& flow : flows)
    {
        if(!(flow.opacity > 0.f))
            continue;
        const std::vector<PointF> points = threads.placeWay(world, flow.nodes);
        if(points.size() < 2)
            continue;
        const Path path = getPath(viewer, flow.nodes, points, maxDeviation);
        if(path.points.size() < 2)
            continue;
        const float length = path.lengths.back();
        // (the goods arrive at a workshop when its own goods leave it)
        const float phase = flow.isSupply ? 0.f : period / 2.f;
        for(const float at : getLightPositions(length, speed, spacing, phase, seconds))
        {
            if(!path.isSeen[getPieceAt(path, at)])
                continue;
            const PointF pos = motion::getPointAt(path.points, path.lengths, at);
            if(!isDrawn.emplace(flow.isSupply, std::lround(pos.x / SAME_LIGHT_PX), std::lround(pos.y / SAME_LIGHT_PX))
                  .second)
                continue;
            addLight(batch, path, at, perPixel, getColor(flow.isSupply),
                     flow.opacity * getFade(at, length, FADE_PX * perPixel));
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
