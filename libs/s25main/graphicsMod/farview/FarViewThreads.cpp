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
#include <unordered_map>
#include <vector>

namespace graphicsMod::farView::goods {

namespace {
    namespace tok = uiTokens;

    /// Width of the threads against those of the chronicle, so they read on the map from far away too
    constexpr float THREAD_SIZE = 2.2f;
    /// Gold of the threads
    constexpr tok::Rgba THREAD_GOLD(0xff, 0xd8, 0x8a, 0xff);

    /// A flag drawn in the frame: its node and where it is drawn
    struct DrawnFlag
    {
        MapPoint pt;
        PointF pos;
    };
    struct Frame
    {
        std::unordered_map<unsigned, DrawnFlag> flags;
    };
    Frame& frameState()
    {
        static Frame f;
        return f;
    }
} // namespace

void beginFrame()
{
    frameState().flags.clear();
}

void addFlag(const MapPoint pt, const PointF& pos)
{
    Frame& f = frameState();
    f.flags[(static_cast<unsigned>(pt.y) << 16u) | pt.x] = DrawnFlag{pt, pos};
}

void drawThreads(const frame::FrameContext& context, const GameWorldBase& world)
{
    Frame& f = frameState();
    const float opacity = getParams().threads;
    if(!showsGoodsPlan() || f.flags.empty() || opacity <= 0.f || !mapLook::isGlowing(context))
        return;
    const auto keyOf = [](const MapPoint pt) { return (static_cast<unsigned>(pt.y) << 16u) | pt.x; };
    // The way from node a to node b the short way across the edge of the map
    const Position mapSize(world.getWidth() * TR_W, world.getHeight() * TR_H);
    const auto getWay = [&](const MapPoint a, const MapPoint b) {
        Position way = world.getNodePos(b) - world.getNodePos(a);
        way.x = math::wrapShortest(way.x, mapSize.x);
        way.y = math::wrapShortest(way.y, mapSize.y);
        return PointF(static_cast<float>(way.x), static_cast<float>(way.y));
    };
    const double seconds = overlay::getSeconds();
    const auto time = static_cast<float>(std::fmod(seconds, 1000.0));
    const float scale = context.world.zoom * context.world.screenPerView;
    const chronicleEffects::Transform same = [](const PointF p) { return p; };
    glPushAttrib(GL_COLOR_BUFFER_BIT | GL_ENABLE_BIT | GL_CURRENT_BIT);
    glEnable(GL_BLEND);
    // The threads shine: their light is added to the map
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    // (the whole network has threads only on the segments with a flag on the screen, there are too many off it)
    const bool isNetwork = getGoods().empty();
    const auto isDrawn = [&](const blueprint::GoldSegment& segment) {
        return helpers::contains(f.flags, keyOf(segment.nodes.front()))
               || helpers::contains(f.flags, keyOf(segment.nodes.back()));
    };
    uiPainter::Batch batch;
    for(const blueprint::GoldSegment& segment : blueprint::getGoldSegments())
    {
        if(segment.nodes.size() < 2 || (isNetwork && !isDrawn(segment)))
            continue;
        // The first node of the way placed from a drawn flag: one of its ends, else any (those off the screen are not)
        const auto placeFirst = [&]() {
            for(const MapPoint end : {segment.nodes.front(), segment.nodes.back()})
            {
                if(const auto it = f.flags.find(keyOf(end)); it != f.flags.end())
                    return it->second.pos + getWay(end, segment.nodes.front());
            }
            const DrawnFlag& any = f.flags.begin()->second;
            return any.pos + getWay(any.pt, segment.nodes.front());
        };
        PointF pos = placeFirst();
        const std::vector<chronicleEffects::Strand> strands =
          chronicleEffects::getStrandsBetween(segment.nodes.front(), segment.nodes.back(), time);
        const uiTokens::Rgba color = tok::withAlpha(THREAD_GOLD, opacity * segment.share);
        for(const auto& [a, b] : blueprint::getThreadPieces(segment))
        {
            const PointF next = pos + getWay(a, b);
            for(const chronicleEffects::Strand& strand : strands)
                chronicleEffects::addStrand(batch, strand, pos, next, time, same, THREAD_SIZE, color, scale);
            pos = next;
        }
    }
    batch.draw();
    glPopAttrib();
}

} // namespace graphicsMod::farView::goods
