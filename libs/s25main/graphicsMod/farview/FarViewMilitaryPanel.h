// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "Rect.h"
#include "graphicsMod/farview/FarViewDiplomacy.h"
#include "graphicsMod/farview/FarViewMilitaryPlan.h"
#include "graphicsMod/farview/FarViewWindowPlace.h"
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
/// highlights only the buildings of it (militaryPlan::chooseType, chooseRank), beside the soldiers the coins of all
/// military buildings. Under them two tabs: the military settings of the player drawn as what they do (the occupation
/// of a fortress in each zone, the soldiers that attack and stay, the attackers intercepted, the rank that defends
/// first) and the diplomacy (diplomacy, the commands of iwDiplomacy); at the bottom the button of the statistics. The
/// settings change by the commands the windows of the game send (ChangeMilitary, SetCoinsAllowed). It reads the
/// buildings, soldiers, settings and treaties of the own player and nothing else.
namespace graphicsMod::farView::militaryPanel {

/// The military settings of the game (MilitarySettings, militaryNotes::Setting)
constexpr unsigned NUM_SETTINGS = std::tuple_size_v<MilitarySettings>;

/// The parts under the soldiers: the military settings or the diplomacy
enum class Tab
{
    Settings,
    Diplomacy
};

/// The lines the notes of the settings break into, more than one where the language needs it
struct NoteLines
{
    unsigned intercept = 1, defence = 1;
};

/// What the window shows besides the parts it has always
struct Extras
{
    /// The players of the diplomacy (diplomacy::getPartners)
    std::vector<unsigned char> partners;
    Tab tab = Tab::Settings;
    NoteLines noteLines;
};

/// A slider of a setting: a click in its area sets the setting to the step under it on the track
struct Slider
{
    unsigned setting = 0;
    Rect area, track;
};

/// The occupation of a zone: its symbol and name, the places of a fortress over the slider and their number
struct ZoneRow
{
    Rect symbol, name, figures, amount;
    Slider slider;
};

/// The attackers intercepted by soldiers of buildings nearby, where the game shows that setting
struct InterceptPart
{
    Rect heading, note, tiles, labels;
    Slider slider;
};

/// The tab of the settings, from the top: occupation, attack, active defence, primary defender
struct SettingsPart
{
    Rect occupationHeading;
    /// From the border to the interior, the harbours where the game shows them
    std::vector<ZoneRow> zones;
    Rect attackHeading, attackFigures, attackLabels;
    Slider attack;
    std::optional<InterceptPart> intercept;
    Rect defenceHeading, defenceNote;
    std::array<Rect, NUM_RANKS> defenceRanks;
};

/// Where the parts of the window stand on the screen, in pixels of the interface
struct Layout
{
    Rect frame;
    Rect buildingsHeading;
    std::array<Rect, militaryPlan::MILITARY_TYPES.size()> buildings;
    Rect soldiersHeading;
    std::array<Rect, NUM_RANKS> ranks;
    /// The coins of all military buildings beside the soldiers: the coin, struck through where they take none, and
    /// under it what they do
    Rect coinsHeading, coinsButton, coinsState;
    Rect settingsTab, diplomacyTab;
    /// The parts of the tab chosen; the other is empty
    std::optional<SettingsPart> settings;
    std::vector<diplomacy::Row> diplomacy;
    /// The button of the statistics of the views (FarViewStatistics) at the bottom
    Rect statisticsButton;
};
/// The window for a screen of this size with the settings shown, floating a little off its left edge and centred in
/// its height unless the player moved it to place. It is as high as the longer of its tabs, so it does not move when
/// the tab changes.
Layout getLayout(const Extent& screenSize, const std::array<bool, NUM_SETTINGS>& isSettingShown,
                 const Extras& extras = {}, const WindowPlace& place = WindowPlace());
/// The frame of the window with all settings shown on a screen of this size where it stands now, moved or not
Rect getFrame(const Extent& screenSize);

/// The step of a slider on the track nearest to x, from 0 at its left to scale at its right
unsigned getStepAt(const Rect& track, int x, unsigned scale);
/// The value of the setting of the defence that makes the rank the first defender where a building holds soldiers of
/// all ranks (the game chooses among the ranks a building holds, militaryNotes::getDefenceRank)
unsigned getDefenceValue(unsigned rank);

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
Hit getHit(const Layout& layout, const Position& pos);
/// Sends to factory the command of the window of the military settings (iwMilitary, ChangeMilitary) with the setting
/// of the hit at its value, if that changes settings, and shows the change in settings at once as that window does;
/// true if sent
bool changeSetting(const Hit& hit, MilitarySettings& settings, GameCommandFactory& factory);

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

/// What the window shows of player besides its parts: the treaties it may make and the tab chosen
Extras getExtras(const GamePlayer& player);

/// True while the window is shown: with the military view as a plan
bool isShown();
/// Draws the window of player, if it is shown
void draw(const GamePlayer& player);
/// Does what a click hits or begins to move the window by its title bar; true if it is inside the window (the click is
/// used up). The own player of viewer is the one whose settings and buildings change.
bool onLeftDown(const Position& pos, GameWorldViewer& viewer);
/// Moves the window dragged by its title bar; true while it is dragged
bool onMouseMove(const Position& pos);
/// Lets go of the window; true if it was dragged
bool onLeftUp();

} // namespace graphicsMod::farView::militaryPanel
