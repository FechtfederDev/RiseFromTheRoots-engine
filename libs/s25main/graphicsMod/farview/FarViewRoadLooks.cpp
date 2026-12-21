// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewRoadLooks.h"
#include "RTTR_Assert.h"
#include "graphicsMod/Register.h"
#include "world/GameWorldViewer.h"
#include <algorithm>

namespace graphicsMod::farView::roads {

namespace {
    /// The look of a piece of road outside of the own land: no light, its width as that of the frame
    constexpr Look NO_LIGHT{0.f, 1.f};
    /// Weight of the traffic from which a road counts as busy and gets the full light: in a grown economy about the
    /// busiest tenth of the roads weighs more, half of them less than a third of it
    constexpr float BUSY_WEIGHT = 0.6f;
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
    RTTR_Assert(params.quietLight >= 0.f && params.quietLight <= 1.f);
    RTTR_Assert(params.quietWidth > 0.f && params.busyWidth > 0.f);
    const float busy = std::clamp(weight / BUSY_WEIGHT, 0.f, 1.f);
    return Look{params.quietLight + ((1.f - params.quietLight) * busy),
                params.quietWidth + ((params.busyWidth - params.quietWidth) * busy)};
}

FrameLooks::FrameLooks(const GameWorldViewer& viewer)
    : viewer_(viewer), traffic_(viewer), gold_(viewer), params_(getParams())
{}

Look FrameLooks::getLook(const MapPoint pt, const RoadDir dir)
{
    // (the traffic of the roads of others is not shown: only the own land)
    if(!viewer_.isOwner(pt))
        return NO_LIGHT;
    if(!gold_.isActive())
        return Look{traffic_.getShare(pt, dir), 1.f};
    const float gold = gold_.getShare(pt, dir);
    if(!gold_.isNetwork() || gold <= 0.f)
        return Look{gold, 1.f};
    const Look use = getNetworkLook(params_, traffic_.getWeight(pt, dir));
    return Look{gold * use.light, use.width};
}

} // namespace graphicsMod::farView::roads
