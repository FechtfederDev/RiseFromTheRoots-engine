// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

/// The window at the left of the economy view as a plan (FarViewPanels): at the top the chain with its depth and the
/// engraving of its building, under it the tabs of the goods and of the workshops (chain::Tab) with the content of the
/// one shown (goodsPanel, economyPanel), at the bottom for both the buttons of the distribution, of the transport order
/// and of the statistics. A click on the heading of the chain chooses nothing in the tab shown. Display only.

#pragma once

#include "Point.h"
#include "Rect.h"
#include "graphicsMod/farview/FarViewChain.h"
#include "graphicsMod/farview/FarViewChainDepth.h"
#include "graphicsMod/farview/FarViewEconomyPanel.h"
#include "graphicsMod/farview/FarViewGoodsPanel.h"
#include "graphicsMod/farview/FarViewPanels.h"
#include "graphicsMod/farview/FarViewWindowPlace.h"
#include "gameTypes/BuildingType.h"
#include <array>
#include <optional>
#include <vector>

class GamePlayer;

namespace graphicsMod::farView::economyWindow {

/// Width of the window: the two fields of the workshops side by side and the free space round them
constexpr int WIDTH = 2 * 10 + economyPanel::COLUMNS * static_cast<int>(economyPanel::CELL_SIZE.x);

struct Layout
{
    Rect frame;
    /// The title bar: the heading of the chain over the control of its depth
    Rect heading;
    chainDepth::Layout depth;
    /// The tabs of the goods and of the workshops side by side
    std::array<Rect, 2> tabs;
    /// The content of the tab shown (the other one empty)
    chain::Tab tab = chain::Tab::Goods;
    goodsPanel::Layout goods;
    economyPanel::Layout workshops;
    /// The buttons of the windows beside it and under them the button of the statistics
    Rect distributionButton;
    Rect transportButton;
    Rect statisticsButton;
};
/// The window on a screen of this size with the tab shown, the types of the workshops and the buildings of the chain
/// of the goods: at the top it opened with (openTop, else in the middle of the height) unless the player moved it to
/// place
Layout getLayout(const Extent& screenSize, chain::Tab tab, const std::vector<BuildingType>& types,
                 const std::vector<goods::ChainPlace>& chainTypes, const WindowPlace& place = WindowPlace(),
                 const panels::OpenTop& openTop = panels::OpenTop());
/// The frame of the window as it is shown now
Rect getFrame(const Extent& screenSize);

/// What is at a position of the window
struct Hit
{
    bool isInside = false;
    bool isHeading = false;
    std::optional<chainDepth::Stop> depth;
    std::optional<chain::Tab> tab;
    goodsPanel::Hit goods;
    economyPanel::Hit workshops;
    bool isDistributionButton = false;
    bool isTransportButton = false;
    bool isStatisticsButton = false;
};
Hit getHit(const Layout& layout, const Position& pos);

/// The window is shown: in the economy view as a plan
bool isShown();
/// The type of building under the mouse in the window (in the list of the workshops or among the buildings of the
/// chain), whose work areas the map shows
std::optional<BuildingType> getHovered(const GamePlayer& player);

void draw(const GamePlayer& player);
/// The window is shown no more: it opens in the middle of the height of the screen again
void close();
bool onLeftDown(const Position& pos, const GamePlayer& player);
bool onMouseMove(const Position& pos);
bool onLeftUp();

} // namespace graphicsMod::farView::economyWindow
