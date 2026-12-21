// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewRoadLooks.h"
#include "RTTR_Assert.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewChain.h"
#include "graphicsMod/farview/FarViewGoods.h"
#include "helpers/EnumRange.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include <algorithm>
#include <vector>

namespace graphicsMod::farView::roads {

namespace {
    /// The look of a piece of road outside of the own land: no light, its width as that of the frame
    constexpr Look NO_LIGHT{0.f, 1.f};
    /// Weight of the traffic from which a road counts as busy and gets the full light: in a grown economy about the
    /// busiest tenth of the roads weighs more, half of them less than a third of it
    constexpr float BUSY_WEIGHT = 0.6f;
    /// The plain look of a road of the chain of the chosen goods, all alike
    constexpr Look PLAIN{1.f, 1.f};

    /// The look of a road from that of the quiet roads (busy 0) to that of the busy ones (busy 1)
    Look getUseLook(const Params& params, const float busy)
    {
        RTTR_Assert(params.quietLight >= 0.f && params.quietLight <= 1.f);
        RTTR_Assert(params.quietWidth > 0.f && params.busyWidth > 0.f);
        return Look{params.quietLight + ((1.f - params.quietLight) * busy),
                    params.quietWidth + ((params.busyWidth - params.quietWidth) * busy)};
    }
} // namespace

Params getParams()
{
    const auto share = [](const reg::Key key) { return static_cast<float>(reg::value(key)) / 100.f; };
    return Params{share(reg::Key::far_view_goods_quiet_light_percent),
                  share(reg::Key::far_view_goods_quiet_width_percent),
                  share(reg::Key::far_view_goods_busy_width_percent)};
}

Look getNetworkLook(const Params& params, const float weight)
{
    return getUseLook(params, std::clamp(weight / BUSY_WEIGHT, 0.f, 1.f));
}

Look getChainLook(const Params& params, const float share, const float certainty)
{
    const Look use = getUseLook(params, std::clamp(share, 0.f, 1.f));
    const float known = std::clamp(certainty, 0.f, 1.f);
    return Look{PLAIN.light + ((use.light - PLAIN.light) * known), PLAIN.width + ((use.width - PLAIN.width) * known)};
}

FrameLooks::FrameLooks(const GameWorldViewer& viewer)
    : viewer_(viewer), traffic_(viewer), gold_(viewer), params_(getParams())
{
    if(!gold_.isGoodsChain())
        return;
    std::vector<wareTraffic::RoadStart> roads;
    for(const blueprint::GoldSegment& segment : blueprint::getGoldSegments())
    {
        RTTR_Assert(!segment.nodes.empty());
        roads.push_back(wareTraffic::RoadStart{segment.nodes.front(), segment.start});
    }
    wares_.emplace(viewer.getWorld(), blueprint::getChoice().goods, roads, blueprint::getWareHistory());
}

Look FrameLooks::getLook(const MapPoint pt, const RoadDir dir)
{
    // (the traffic of the roads of others is not shown: only the own land)
    if(!viewer_.isOwner(pt))
        return NO_LIGHT;
    if(!gold_.isActive())
        return Look{traffic_.getShare(pt, dir), 1.f};
    const float gold = gold_.getShare(pt, dir);
    if(gold <= 0.f)
        return Look{gold, 1.f};
    if(gold_.isNetwork())
    {
        const Look use = getNetworkLook(params_, traffic_.getWeight(pt, dir));
        return Look{gold * use.light, use.width};
    }
    const std::optional<size_t> segment = wares_ ? gold_.getSegment(pt, dir) : std::nullopt;
    if(!segment)
        return Look{gold, 1.f};
    const Look use = getChainLook(params_, wares_->getShare(*segment), wares_->getCertainty());
    return Look{gold * use.light, use.width};
}

std::vector<float> FrameLooks::getLights(const std::vector<MapPoint>& nodes)
{
    const GameWorldBase& world = viewer_.getWorld();
    const auto isSeen = [this](const MapPoint pt) { return viewer_.getVisibility(pt) == Visibility::Visible; };
    std::vector<float> lights;
    for(size_t i = 1; i < nodes.size(); i++)
    {
        float light = 0.f;
        for(const Direction dir : helpers::EnumRange<Direction>{})
        {
            if(world.getNeighbour(nodes[i - 1], dir) != nodes[i])
                continue;
            MapPoint pt = nodes[i - 1];
            const RoadDir roadDir = world.toRoadDir(pt, dir);
            if(isSeen(nodes[i - 1]) && isSeen(nodes[i]))
                light = getLook(pt, roadDir).light;
            break;
        }
        lights.push_back(light);
    }
    return lights;
}

} // namespace graphicsMod::farView::roads
