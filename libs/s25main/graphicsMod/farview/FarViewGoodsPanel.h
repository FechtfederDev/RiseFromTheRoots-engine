// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "Rect.h"
#include "graphicsMod/farview/FarViewChainDepth.h"
#include "graphicsMod/farview/FarViewGoods.h"
#include "graphicsMod/farview/FarViewWindowPlace.h"
#include "gameTypes/GoodTypes.h"
#include <optional>
#include <vector>

class GamePlayer;

/// The window of the goods at the left of the goods and roads view as a plan: all goods of goods::GOODS by their
/// categories with the amounts in the stock of the player, as the window of the stock shows them. A click on a good or
/// on the name of a category chooses it (goods::toggleGood, goods::toggleCategory). Display only: it reads the stock of
/// the own player and nothing else.
namespace graphicsMod::farView::goodsPanel {

/// The heading of a category
struct Heading
{
    Rect rect;
    goods::Category category;
};
/// The field of a good with its picture and its amount
struct Cell
{
    Rect rect;
    GoodType good;
};
/// A field of the buildings of the chain: a type of building with its number in the own land
struct ChainCell
{
    Rect rect;
};
/// Where the parts of the window stand on the screen, in pixels of the interface
struct Layout
{
    Rect frame;
    /// At the top the settings of the map: their heading over the control of the depth of the chain
    Rect settingsHeading;
    chainDepth::Layout depth;
    std::vector<Heading> headings;
    std::vector<Cell> cells;
    /// The buildings of the chain of the goods shown under them: the heading and the fields, two in each row (none
    /// where the screen is too low)
    Rect chainHeading;
    std::vector<ChainCell> chainCells;
    /// At the bottom the distribution of the goods: its heading (none where the screen is too low) over the buttons
    /// that open and close the window of the distribution (FarViewDistribution) and that of the transport order
    /// (FarViewSidePanel) beside this window
    std::optional<Rect> distributionHeading;
    Rect distributionButton;
    Rect transportButton;
    /// Under all the button that opens and closes the window of the statistics (FarViewStatistics)
    Rect statisticsButton;
};
/// The window for a screen of this size, floating a little off its left edge and centred in its height unless the
/// player moved it to place
Layout getLayout(const Extent& screenSize, const WindowPlace& place = WindowPlace());
/// The frame of the window on a screen of this size where it stands now, moved or not
Rect getFrame(const Extent& screenSize);

/// What a click hits: a good, a category, the window elsewhere or nothing of it
struct Hit
{
    bool isInside = false;
    std::optional<GoodType> good;
    std::optional<goods::Category> category;
    std::optional<chainDepth::Stop> depth;
    bool isDistributionButton = false;
    bool isTransportButton = false;
    bool isStatisticsButton = false;
};
Hit getHit(const Layout& layout, const Position& pos);

/// True while the window is shown: with the goods and roads view as a plan
bool isShown();
/// The amount of a good of goods::GOODS in the stock of player, a shield for those of all nations
unsigned getAmount(const GamePlayer& player, GoodType good);
/// The number of buildings of a type of the chain in the own land: of the military buildings those that take coins
unsigned getChainCount(const GamePlayer& player, BuildingType type);
/// Draws the window with the stock of player, if it is shown
void draw(const GamePlayer& player);
/// Chooses what a click hits, opens and closes the window beside it or begins to move the window by its title bar;
/// true if it is inside the window (the click is used up)
bool onLeftDown(const Position& pos);
/// Moves the window dragged by its title bar; true while it is dragged
bool onMouseMove(const Position& pos);
/// Lets go of the window; true if it was dragged
bool onLeftUp();

} // namespace graphicsMod::farView::goodsPanel
