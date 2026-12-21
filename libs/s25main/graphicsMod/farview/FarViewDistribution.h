// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "Rect.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/SettingsTypes.h"
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

class GameCommandFactory;
class GamePlayer;

/// The distribution of the goods as a tab of the window at the right (FarViewSidePanel): the groups of goods of the
/// distribution window (iwDistribution) as pictures, and for the chosen group a bar per building that takes the good.
/// A bar is set with the mouse; its release sends the new distribution with the same game command as the distribution
/// window (GameCommandFactory::ChangeDistribution), so the game, the network and the replay see nothing else.
namespace graphicsMod::farView::distribution {

/// The highest value of a bar, as in the distribution window
constexpr uint8_t MAX_VALUE = 10;

/// A group of the distribution window: a good and the places of its buildings in distributionMap
struct Group
{
    GoodType good;
    std::vector<unsigned> entries;
};
/// The groups as the distribution window makes them: in the order of distributionMap, without the buildings that are
/// not used in the game and without groups left with a single building
std::vector<Group> getGroups(const std::function<bool(BuildingType)>& isUnused);

/// Where the parts of the tab stand on the screen, in pixels of the interface
struct Layout
{
    /// One field per group with its picture, side by side
    std::vector<Rect> groupBoxes;
    /// The name of the chosen group
    Rect heading;
    /// One row per building of the chosen group, from the top down, each with its bar at the right and its value in
    /// percent before the bar
    std::vector<Rect> rows;
    std::vector<Rect> bars;
    std::vector<Rect> percents;
};
/// The height of the tab for groups of at most mostEntries buildings
unsigned getHeight(unsigned mostEntries);
/// The tab with numGroups groups and numEntries buildings in the chosen group in the room for the content of the window
Layout getLayout(const Rect& content, unsigned numGroups, unsigned numEntries);
/// The group whose field is at pos, if any
std::optional<unsigned> getGroupAt(const Layout& layout, const Position& pos);
/// The bar at pos (a little wider than it is drawn, so it is easy to hit), if any
std::optional<unsigned> getBarAt(const Layout& layout, const Position& pos);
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

/// The height of the tab for player
unsigned getHeight(const GamePlayer& player);
/// Lets go of the dragged bar without sending anything
void cancelDrag();
/// Draws the tab in the room for the content of the window at the right
void draw(const GamePlayer& player, const Rect& content);
/// Chooses the group or begins to drag the bar the press hits; true if it hits one of them
bool onLeftDown(const Position& pos, const GamePlayer& player, const Rect& content);
/// Moves the dragged bar; true while one is dragged
bool onMouseMove(const Position& pos, const GamePlayer& player, const Rect& content);
/// Sets the dragged bar and sends the new distribution for the own player (not in a replay); true if one was dragged
bool onLeftUp(const Position& pos, const GamePlayer& player, const Rect& content);

} // namespace graphicsMod::farView::distribution
