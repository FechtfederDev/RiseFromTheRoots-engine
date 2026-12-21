// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "Rect.h"
#include "graphicsMod/farview/FarViewWindowPlace.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/SettingsTypes.h"
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

class GameCommandFactory;
class GamePlayer;

/// The distribution of the goods as one large window of the goods and roads view, opened by a button of the window of
/// the goods (FarViewGoodsPanel): all groups of the distribution window of the game (iwDistribution) at once, each
/// with its picture and name over a bar per building that takes the good, the value of each bar in percent before it as
/// the distribution window writes it on its bars. A bar is set with the mouse; its release sends the new distribution
/// with the same game command as the distribution window (GameCommandFactory::ChangeDistribution), so the game, the
/// network and the replay see nothing else.
namespace graphicsMod::farView::distribution {

/// The highest value of a bar, as in the distribution window
constexpr uint8_t MAX_VALUE = 10;
/// Most columns of groups side by side
constexpr unsigned MAX_COLUMNS = 3;

/// A group of the distribution window: a good and the places of its buildings in distributionMap
struct Group
{
    GoodType good;
    std::vector<unsigned> entries;
};
/// The groups as the distribution window makes them: in the order of distributionMap, without the buildings that are
/// not used in the game and without groups left with a single building
std::vector<Group> getGroups(const std::function<bool(BuildingType)>& isUnused);

/// The first group of each column for groups of these heights in at most numColumns columns: the groups keep their
/// order down the columns and the highest column is as low as it can be
std::vector<unsigned> getColumnStarts(const std::vector<int>& heights, unsigned numColumns);

/// A group in the window: its picture and name, under them a row per building with its bar at the right and its value
/// in percent before the bar
struct Block
{
    GoodType good;
    Rect picture;
    Rect heading;
    /// The places of the buildings in distributionMap, one per row
    std::vector<unsigned> entries;
    std::vector<Rect> rows;
    std::vector<Rect> bars;
    std::vector<Rect> percents;
};
/// Where the parts of the window stand on the screen, in pixels of the interface
struct Layout
{
    Rect frame;
    /// The cross in the top left corner that closes the window, as in the windows of the game
    Rect closeButton;
    /// The name of the window, right of the cross
    Rect heading;
    std::vector<Block> blocks;
    /// The button under the groups that sets the standard distribution, as in the distribution window
    Rect standardButton;
};
/// The window for the groups on a screen of this size, right of a window of the views whose right edge is at
/// leftWindowRight (none: at the left edge of the screen), in the middle of the height, unless the player moved it to
/// place
Layout getLayout(const Extent& screenSize, const std::vector<Group>& groups, std::optional<int> leftWindowRight,
                 const WindowPlace& place = WindowPlace());

/// The bar at a place of the window: the building in distributionMap and the bar as drawn
struct BarHit
{
    unsigned entry;
    Rect bar;
};
/// The bar at pos (a little wider than it is drawn, so it is easy to hit), if any
std::optional<BarHit> getBarAt(const Layout& layout, const Position& pos);
/// The value the bar gets for the mouse at x: 0 at its left end, MAX_VALUE at its right end
uint8_t getValueAt(const Rect& bar, int x);
/// The value of a bar in percent of the full bar, as the distribution window writes it on its bars
unsigned getPercent(uint8_t value);

/// Sets the building on place `index` of distributionMap to value: if that changes the distribution, sends the new one
/// through factory and keeps it in current when the command is taken. True if a command was sent.
bool change(GameCommandFactory& factory, Distributions& current, unsigned index, uint8_t value);

/// Sends the standard distribution through factory, as the button "Default" of the distribution window does, and keeps
/// it in current when the command is taken. True if a command was sent: only if the distribution changes.
bool setStandard(GameCommandFactory& factory, Distributions& current, const Distributions& standard);

/// The window is open: shown state of the interface for the session, nothing of the game; closed at first
bool isOpen();
/// Opens or closes the window and lets go of the dragged bar; opening it closes the windows of the transport and of the
/// statistics, which stand at the same place
void setOpen(bool open);
/// True while the window is shown: while it is open, together with the window of the goods
bool isShown();
/// Draws the window for player, if it is shown
void draw(const GamePlayer& player);
/// Closes the window (its cross), begins to move it by its title bar, sets the standard distribution (the button under
/// the groups) or begins to drag the bar the press hits; true if it is inside the window (the press is used up)
bool onLeftDown(const Position& pos, const GamePlayer& player);
/// Moves the window dragged by its title bar or the dragged bar; true while one is dragged
bool onMouseMove(const Position& pos, const GamePlayer& player);
/// Lets go of the window or sets the dragged bar and sends the new distribution for the own player (not in a replay);
/// true if one was dragged
bool onLeftUp(const Position& pos, const GamePlayer& player);

} // namespace graphicsMod::farView::distribution
