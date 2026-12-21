// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "Rect.h"
#include "graphicsMod/farview/FarViewChainDepth.h"
#include "graphicsMod/farview/FarViewWindowPlace.h"
#include "gameTypes/BuildingType.h"
#include <optional>
#include <vector>

class GamePlayer;

/// The window of the workshops at the left of the workshops view as a plan (FarViewPanels): the types of the window of
/// the productivities of the game, each with the number of the own buildings and their average productivity as that
/// window shows it. A click on a type adds it to the highlighted ones and to the chain or takes it out again
/// (farView::chooseWorkshop), a click on a heading highlights all again, the heading names the type under the mouse.
/// Above the types the chain of the chosen types (FarViewWorkshopChain): how to choose it or the legend of its lights,
/// and the depth of its links back to the suppliers and on to the consumers. Display only: it reads the buildings of
/// the own player and nothing else.
namespace graphicsMod::farView::economyPanel {

/// The field of a type with its picture, its number and its productivity
struct Cell
{
    Rect rect;
    BuildingType type;
};
/// Where the parts of the window stand on the screen, in pixels of the interface
struct Layout
{
    Rect frame;
    /// At the top the chain: its heading, how to choose it (none where the screen is too low) and its depth
    Rect chainHeading;
    std::optional<Rect> chainHint;
    chainDepth::Layout depth;
    /// Under it the types: their heading over their fields
    Rect heading;
    std::vector<Cell> cells;
    /// Under all the button that opens and closes the window of the statistics (FarViewStatistics)
    Rect statisticsButton;
};
/// The window with the types for a screen of this size, floating a little off its left edge and centred in its height
/// unless the player moved it to place
Layout getLayout(const Extent& screenSize, const std::vector<BuildingType>& types,
                 const WindowPlace& place = WindowPlace());
/// The frame of the window without types on a screen of this size where it stands now, moved or not: as wide as with
/// them
Rect getFrame(const Extent& screenSize);

/// What a click hits: a type, the heading, the window elsewhere or nothing of it
struct Hit
{
    bool isInside = false;
    std::optional<BuildingType> type = std::nullopt;
    bool isHeading = false;
    bool isStatistics = false;
    std::optional<chainDepth::Stop> depth = std::nullopt;
};
Hit getHit(const Layout& layout, const Position& pos);

/// The types the window lists for player: the workshops in the order of the window of the productivities, without
/// those the addons of the game leave out
std::vector<BuildingType> getTypes(const GamePlayer& player);

/// What the window shows of a type: the finished buildings of player and their average productivity in per cent
struct Figures
{
    unsigned count;
    unsigned productivity;
};
Figures getFigures(const GamePlayer& player, BuildingType type);

/// True while the window is shown: with the workshops view as a plan
bool isShown();
/// The type under the mouse in the window with the types of player, none if it is not shown or the mouse is elsewhere
std::optional<BuildingType> getHovered(const GamePlayer& player);
/// Draws the window with the buildings of player, if it is shown
void draw(const GamePlayer& player);
/// Chooses what a click hits or begins to move the window by its title bar; true if it is inside the window (the click
/// is used up). The heading of the chain in the title bar highlights all again when it is let go without a move.
bool onLeftDown(const Position& pos, const GamePlayer& player);
/// Moves the window dragged by its title bar; true while it is dragged
bool onMouseMove(const Position& pos);
/// Lets go of the window; true if it was dragged
bool onLeftUp();

} // namespace graphicsMod::farView::economyPanel
