// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewThreads.h"
#include "graphicsMod/chronicle/ChronicleEffects.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/farview/FarViewBlueprint.h"
#include "graphicsMod/farview/FarViewGoods.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewOverlay.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/maplook/MapLook.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTokens.h"
#include "helpers/containerUtils.h"
#include "world/GameWorldBase.h"
#include "gameData/MapConsts.h"
#include <glad/glad.h>
#include <cmath>
#include <map>
#include <vector>

namespace graphicsMod::farView::goods {

namespace {
    namespace tok = uiTokens;

    /// Width of the threads against those of the chronicle, so they read on the map from far away too
    constexpr float THREAD_SIZE = 2.2f;
    /// Gold of the threads, their copper in the workshops view (the bright middle of the copper of its roads)
    constexpr tok::Rgba THREAD_GOLD(0xff, 0xd8, 0x8a, 0xff);
    constexpr tok::Rgba THREAD_COPPER(0xff, 0xc0, 0x96, 0xff);

    /// A flag drawn in the frame: its node and where it is drawn
    struct DrawnFlag
    {
        MapPoint pt;
        PointF pos;
    };
    struct Frame
    {
        std::map<MapPoint, DrawnFlag, MapPointLess> flags;
    };
    Frame& frameState()
    {
        static Frame f;
        return f;
    }

    /// The way from node a to node b in pixels of the world, the short way across the edge of the map
    PointF getWay(const GameWorldBase& world, const MapPoint a, const MapPoint b)
    {
        const Position mapSize(world.getWidth() * TR_W, world.getHeight() * TR_H);
        Position way = world.getNodePos(b) - world.getNodePos(a);
        way.x = math::wrapShortest(way.x, mapSize.x);
        way.y = math::wrapShortest(way.y, mapSize.y);
        return PointF(static_cast<float>(way.x), static_cast<float>(way.y));
    }
} // namespace

void beginFrame()
{
    frameState().flags.clear();
}

void addFlag(const MapPoint pt, const PointF& pos)
{
    Frame& f = frameState();
    f.flags[pt] = DrawnFlag{pt, pos};
}

std::vector<PointF> placeWay(const GameWorldBase& world, const std::vector<MapPoint>& nodes)
{
    const Frame& f = frameState();
    if(nodes.empty() || f.flags.empty())
        return {};
    const auto findDrawn = [&]() -> const DrawnFlag& {
        for(const MapPoint end : {nodes.front(), nodes.back()})
        {
            if(const auto it = f.flags.find(end); it != f.flags.end())
                return it->second;
        }
        for(const MapPoint pt : nodes)
        {
            if(const auto it = f.flags.find(pt); it != f.flags.end())
                return it->second;
        }
        return f.flags.begin()->second;
    };
    const DrawnFlag& drawn = findDrawn();
    std::vector<PointF> points;
    points.reserve(nodes.size());
    points.push_back(drawn.pos + getWay(world, drawn.pt, nodes.front()));
    for(size_t i = 1; i < nodes.size(); i++)
        points.push_back(points.back() + getWay(world, nodes[i - 1], nodes[i]));
    return points;
}

void drawThreads(const frame::FrameContext& context, const GameWorldBase& world)
{
    Frame& f = frameState();
    const float opacity = getParams().threads;
    if((!showsGoodsPlan() && !showsEconomyPlan()) || f.flags.empty() || opacity <= 0.f || !mapLook::isGlowing(context))
        return;
    const tok::Rgba threadColor = showsEconomyPlan() ? THREAD_COPPER : THREAD_GOLD;
    const double seconds = overlay::getSeconds();
    const auto time = static_cast<float>(std::fmod(seconds, 1000.0));
    const float scale = context.world.zoom * context.world.screenPerView;
    const chronicleEffects::Transform same = [](const PointF p) { return p; };
    glPushAttrib(GL_COLOR_BUFFER_BIT | GL_ENABLE_BIT | GL_CURRENT_BIT);
    glEnable(GL_BLEND);
    // The threads shine: their light is added to the map
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    // (the whole network has threads only on the segments with a flag on the screen, there are too many off it)
    const bool isNetwork = showsGoodsPlan() && getGoods().empty();
    const auto isDrawn = [&](const blueprint::GoldSegment& segment) {
        return helpers::contains(f.flags, segment.nodes.front()) || helpers::contains(f.flags, segment.nodes.back());
    };
    uiPainter::Batch batch;
    for(const blueprint::GoldSegment& segment : blueprint::getGoldSegments())
    {
        if(segment.nodes.size() < 2 || (isNetwork && !isDrawn(segment)))
            continue;
        const std::vector<PointF> points = placeWay(world, segment.nodes);
        const std::vector<chronicleEffects::Strand> strands =
          chronicleEffects::getStrandsBetween(segment.nodes.front(), segment.nodes.back(), time);
        const uiTokens::Rgba color = tok::withAlpha(threadColor, opacity * segment.share);
        // (a thread runs along the road from one node to the next, never across to a flag farther off)
        for(size_t i = 0; i + 1 < points.size(); i++)
        {
            for(const chronicleEffects::Strand& strand : strands)
                chronicleEffects::addStrand(batch, strand, points[i], points[i + 1], time, same, THREAD_SIZE, color,
                                            scale);
        }
    }
    batch.draw();
    glPopAttrib();
}

} // namespace graphicsMod::farView::goods
