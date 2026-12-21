// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "Rect.h"
#include "graphicsMod/farview/FarViewDiplomacy.h"
#include "graphicsMod/farview/FarViewMilitaryPlan.h"
#include "gameTypes/SettingsTypes.h"
#include <array>
#include <optional>
#include <vector>

class GameCommandFactory;
class GamePlayer;
class GameWorldViewer;
class nobMilitary;

/// The window of the military view as a plan, floating at the left of the screen (FarViewPanels): the own military
/// buildings by their types and the own soldiers by their ranks with their numbers, a click on a type or a rank
/// highlights only the buildings of it (militaryPlan::chooseType, chooseRank); under them the military settings of the
/// player and the coins of all its military buildings, changed by the commands the windows of the game send
/// (ChangeMilitary, SetCoinsAllowed). On the map table each setting tells what it does (militaryNotes) and, where the
/// game allows treaties, a tab beside the settings holds the diplomacy (diplomacy, the commands of iwDiplomacy). It
/// reads the buildings, soldiers, settings and treaties of the own player and nothing else.
namespace graphicsMod::farView::militaryPanel {

/// The military settings: rows like the window of the military settings, each a bar of its steps between the
/// pictures of fewer and more
constexpr unsigned NUM_SETTINGS = std::tuple_size_v<MilitarySettings>;

/// The section under the soldiers where the game allows treaties: the military settings or the diplomacy
enum class Tab
{
    Settings,
    Diplomacy
};

/// What the window shows besides the parts it has always
struct Extras
{
    /// A note under the bar of each setting with what it does (militaryNotes) and its meaning as a tooltip
    bool hasNotes = false;
    /// The players of the diplomacy (diplomacy::getPartners); with any the settings and the diplomacy are two tabs
    std::vector<unsigned char> partners;
    Tab tab = Tab::Settings;
};

/// Where the parts of the window stand on the screen, in pixels of the interface
struct Layout
{
    Rect frame;
    Rect buildingsHeading;
    /// The button of the statistics at the right of that heading (FarViewStatistics)
    Rect statisticsButton;
    std::array<Rect, militaryPlan::MILITARY_TYPES.size()> buildings;
    Rect soldiersHeading;
    std::array<Rect, NUM_RANKS> ranks;
    Rect settingsHeading;
    /// The row of a setting, empty for those the game hides (the defenders with their addon, the harbours without
    /// attacks over the sea)
    std::array<std::optional<Rect>, NUM_SETTINGS> settings;
    /// The note under the bar of a setting, where it has a row and the window notes
    std::array<std::optional<Rect>, NUM_SETTINGS> notes;
    /// In place of the heading of the settings the tabs of the settings and of the diplomacy, where there is diplomacy;
    /// the rows of the tab not chosen are empty
    std::optional<Rect> settingsTab, diplomacyTab;
    std::vector<diplomacy::Row> diplomacy;
    /// The button of the coins of all military buildings: the coin, struck through where they take none
    Rect coinsButton;
};
/// The window for a screen of this size with the settings shown, floating a little off its left edge and centred in
/// its height. Its width is the same whatever it shows; with the tabs it is as high as the longer of them, so it does
/// not move when the tab changes.
Layout getLayout(const Extent& screenSize, const std::array<bool, NUM_SETTINGS>& isSettingShown,
                 const Extras& extras = {});

/// The parts of the row of a setting: the picture of fewer, the bar of the steps, the picture of more
struct SettingRow
{
    Rect fewer, bar, more;
};
SettingRow getSettingRow(const Rect& row);
/// The value a click at x in the bar of a setting with the scale of steps sets: the step under it, from 1 at the
/// left to scale at the right (the picture of fewer lowers by one, down to 0)
unsigned getValueAt(const Rect& bar, int x, unsigned scale);

/// What a click hits
struct Hit
{
    bool isInside = false;
    std::optional<BuildingType> type;
    std::optional<unsigned> rank;
    /// A setting and the value the click gives it
    std::optional<unsigned> setting;
    unsigned value = 0;
    bool isCoins = false;
    bool isStatistics = false;
    std::optional<Tab> tab;
    std::optional<diplomacy::Button> pact;
};
Hit getHit(const Layout& layout, const Position& pos, const MilitarySettings& settings);

/// What the window counts of the own player
struct Counts
{
    std::array<unsigned, militaryPlan::MILITARY_TYPES.size()> buildings{};
    /// The soldiers in the military buildings and in the stores
    std::array<unsigned, NUM_RANKS> soldiers{};
};
Counts getCounts(const GamePlayer& player);

/// The coins of all military buildings of the player
enum class Coins
{
    None, ///< no military building
    On,
    Off,
    Mixed
};
/// As the windows of the buildings show it (the state the player set, before the game took it over)
Coins getCoins(const std::vector<bool>& acceptsCoins);
/// Sends to factory the command for every building that does not have the coins as wanted and shows the change in it
/// at once, as the window of the building does; returns the number of commands sent
unsigned setCoins(const std::vector<nobMilitary*>& buildings, bool accepts, GameCommandFactory& factory);

/// What the window shows of player besides its parts: the notes and the diplomacy only on the map table
Extras getExtras(const GamePlayer& player);

/// True while the window is shown: with the military view as a plan
bool isShown();
/// Draws the window of player, if it is shown
void draw(const GamePlayer& player);
/// Does what a click hits; true if it is inside the window (the click is used up). The own player of viewer is the one
/// whose settings and buildings change.
bool onClick(const Position& pos, GameWorldViewer& viewer);

} // namespace graphicsMod::farView::militaryPanel
