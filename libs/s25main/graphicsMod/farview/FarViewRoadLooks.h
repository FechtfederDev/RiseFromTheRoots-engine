// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/farview/FarViewBlueprint.h"
#include "graphicsMod/farview/FarViewWareTraffic.h"
#include "graphicsMod/roadtraffic/RoadTraffic.h"
#include "gameTypes/MapCoordinates.h"
#include "gameTypes/MapTypes.h"
#include <optional>
#include <vector>

class GameWorldViewer;

/// The light of the roads in the map look of the far view, piece by piece: by their traffic, in the goods and roads
/// view as a plan the gold of the chain of the chosen goods with light and width by the traffic of those goods on each
/// road, and with nothing chosen the whole network with gold, light and width by the use of each road (the busy roads
/// bright, wide and glowing, the quiet ones faint and narrow but still seen). Only the own land shows anything. Display
/// only: it reads the roads and their traffic.
namespace graphicsMod::farView::roads {

/// The values of the settings of the use of the roads in their units
struct Params
{
    float quietLight; ///< "far_view_goods_quiet_light_percent" as a share
    float quietWidth; ///< "far_view_goods_quiet_width_percent" as a share
    float busyWidth;  ///< "far_view_goods_busy_width_percent" as a share
};
Params getParams();

/// The look of a piece of road: its share of the light (and of the gold) of the roads and of the width of that light
struct Look
{
    float light;
    float width;
};
/// The look of a piece of the whole network whose road has this smoothed weight of its traffic (0 quiet to 1), from
/// that of the quiet roads up to that of the busy ones with the full light, which a road gets well before weight 1
Look getNetworkLook(const Params& params, float weight);
/// The look of a piece of the chain of the chosen goods whose road has this share of the traffic of those goods of the
/// busiest road of the chain (wareTraffic::getShare), from that of the quiet roads to that of the busy ones as in the
/// network; while the traffic is known little (certainty below 1) all roads are nearer the plain look of the chain
Look getChainLook(const Params& params, float share, float certainty);

/// The looks of the pieces of road of one frame
class FrameLooks
{
public:
    explicit FrameLooks(const GameWorldViewer& viewer);
    /// The waterways are lit as the land roads: on the gold roads, else the map shows them without a light
    bool hasWaterways() const { return gold_.isActive(); }
    /// The look of the piece of road from pt in direction dir
    Look getLook(MapPoint pt, RoadDir dir);
    /// The light of each piece of a way from node to neighbouring node, 0 where its road is not lit: outside of the
    /// own land, where the viewer sees nothing and off the gold roads
    std::vector<float> getLights(const std::vector<MapPoint>& nodes);

private:
    const GameWorldViewer& viewer_;
    roadTraffic::FrameLights traffic_;
    const blueprint::GoldRoads gold_;
    const Params params_;
    /// The traffic of the chosen goods on the chain of the goods and roads view as a plan, none for other looks
    std::optional<wareTraffic::FrameShares> wares_;
};

} // namespace graphicsMod::farView::roads
