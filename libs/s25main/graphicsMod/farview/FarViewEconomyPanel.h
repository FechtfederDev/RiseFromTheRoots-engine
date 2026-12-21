// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

/// The tab of the workshops in the window of the economy view (FarViewEconomyWindow): the types of the window of the
/// productivities of the game, each with the number of the own buildings and their average productivity as that window
/// shows it, the buildings of the chain marked in the colour of their role. A click on a type adds it to the chosen
/// ones or takes it out again (farView::chooseWorkshop), a click on the heading chooses none again, the heading names
/// the type under the mouse. Under the types the button that shows the productivity of all workshops while none is
/// chosen. Display only: it reads the buildings of the own player and nothing else.

#pragma once

#include "Point.h"
#include "Rect.h"
#include "graphicsMod/farview/FarViewRenderer.h"
#include "gameTypes/BuildingType.h"
#include <optional>
#include <vector>

class GamePlayer;

namespace graphicsMod::farView::economyPanel {

/// Two types side by side as in the window of the productivities
constexpr int COLUMNS = 2;
/// A field: the picture of the type beside its number over the bar of its productivity
constexpr Extent CELL_SIZE(124, 32);
/// The height of a field where the window would not keep the margins of the screen at least: the bar of the
/// productivity under the line of the figures still fits (its 30 types in 15 rows fit a screen of 600 pixels)
constexpr int LOW_CELL_HEIGHT = 26;

/// The field of a type with its picture, its number and its productivity
struct Cell
{
    Rect rect;
    BuildingType type;
};
struct Layout
{
    /// The heading over the types, the line under it that tells how to choose the chain or the legend of its colours
    /// (none where the screen is too low)
    Rect heading;
    std::optional<Rect> hint;
    std::vector<Cell> cells;
    /// The button of the productivity of all workshops under the types (none where the screen is too low)
    std::optional<Rect> allButton;
    /// Height of the tab from the top of the heading to the bottom of the button
    int height = 0;
};
/// The tab for the types with its top left corner at origin, as wide as width and at most as high as maxHeight where
/// it can be: the hint and the button go first, then the fields get lower
Layout getLayout(const Position& origin, int width, int maxHeight, const std::vector<BuildingType>& types);

/// What is at a position of the tab
struct Hit
{
    std::optional<BuildingType> type = std::nullopt;
    bool isHeading = false;
    bool isAllButton = false;
};
Hit getHit(const Layout& layout, const Position& pos);

/// The types of the window of the productivities of the game, without those the game does not use
std::vector<BuildingType> getTypes(const GamePlayer& player);
/// The number of the own buildings of a type and their average productivity
struct Figures
{
    unsigned count;
    unsigned productivity;
};
Figures getFigures(const GamePlayer& player, BuildingType type);

/// Height of the button of the productivity of all workshops, in both tabs of the window
constexpr int ALL_BUTTON_HEIGHT = 24;
/// That button with the state of the productivity of all in its name, to press only while nothing is chosen
void drawAllButton(const Rect& rect, bool hasChoice);

/// A field of a type: its picture, its number, the bar of its productivity where it has one, filled while it is
/// chosen and with a stripe in the colour of its role in the chain
struct CellLook
{
    unsigned count = 0;
    std::optional<unsigned> productivity;
    bool isChosen = false;
    ChainRole role = ChainRole::None;
};
void drawCell(const Rect& rect, BuildingType type, const CellLook& look, const GamePlayer& player);

void draw(const Layout& layout, const GamePlayer& player);

} // namespace graphicsMod::farView::economyPanel
