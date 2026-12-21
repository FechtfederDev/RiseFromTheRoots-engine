// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "Rect.h"
#include "graphicsMod/farview/FarViewGoods.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/Nation.h"
#include <cstdint>
#include <optional>
#include <vector>

/// The control of the depth of the chain in the window of the goods (FarViewGoodsPanel): a line with stops, the shape
/// of a building in the middle for the producers, at its left the stops of the links before them (-2, -1, 0), at its
/// right those after them (0, 1, 2). A triangle over a stop marks the depth chosen on each side, a click on a stop
/// chooses it (registers far_view_goods_up and far_view_goods_down). Display only.
namespace graphicsMod::farView::chainDepth {

/// Height of the control: the triangle over the stops, the stops and the shape of the building round them
constexpr int HEIGHT = 44;

/// A stop of the line: a depth of the links before the producers (isUp) or after them
struct Stop
{
    Rect rect;
    bool isUp;
    unsigned links;
};
/// Where the parts of the control stand on the screen, in pixels of the interface
struct Layout
{
    /// The stops from the left: before the producers from the farthest to none, after them from none to the farthest
    std::vector<Stop> stops;
    /// The room of the shape of the building between them
    Rect building;
};
/// The control in the row area of the window
Layout getLayout(const Rect& area);
/// The number a stop shows: the links before the producers count negative
int getNumber(const Stop& stop);
/// The stop at pos, if any
std::optional<Stop> getStopAt(const Layout& layout, const Position& pos);
/// The stop is the depth chosen on its side
bool isChosen(const Stop& stop, goods::Depth depth);
/// The opacity of the engraving of a building in the middle for the opacity of its shape (chronicleGhosts::Picture):
/// none in its dark parts, full in its bright ones
uint8_t getEngravingAlpha(uint8_t shapeAlpha);
/// The building in the middle: the first producer of the types of the chain, a storehouse where there is none
BuildingType getBaseBuilding(const std::vector<goods::ChainPlace>& types);

/// Draws the control with the shape of the base building of the nation
void draw(const Layout& layout, Nation nation, BuildingType base);
/// Draws the tooltip of the stop under the mouse, if any (after the rest, so it lies on top)
void drawTooltip(const Layout& layout);
/// Chooses the depth of the stop
void choose(const Stop& stop);

} // namespace graphicsMod::farView::chainDepth
