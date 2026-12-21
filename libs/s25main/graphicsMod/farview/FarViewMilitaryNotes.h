// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "buildings/nobMilitary.h"
#include "helpers/EnumArray.h"
#include "gameTypes/SettingsTypes.h"
#include "gameData/MilitaryConsts.h"
#include <array>
#include <string>

class GamePlayer;

/// What each military setting does, in words and in the numbers of the own player: the numbers the window of the
/// military view draws and a tooltip with the exact meaning of each setting. The numbers follow the rules of the game
/// (nobBaseWarehouse, nobMilitary, nofAttacker) for the settings shown, which may not have reached the game yet; the
/// notes read the buildings and stores of the own player and change nothing.
namespace graphicsMod::farView::militaryNotes {

/// The settings by their places in MilitarySettings
enum class Setting : unsigned
{
    Recruits,
    Defence,
    Defenders,
    Attackers,
    Interior,
    Centre,
    Harbours,
    Border
};
constexpr auto maxEnumValue(Setting)
{
    return Setting::Border;
}

/// The setting of the occupation of the buildings in the zone: the four last ones, in the order of FrontierDistance
Setting getZoneSetting(FrontierDistance zone);
/// The steps of the bar of the setting, as a number (the scales are bytes)
unsigned getScale(Setting setting);

/// Helpers a store must hold before it recruits at the value of the recruits (as nobBaseWarehouse::canRecruitSoldiers)
unsigned getRecruitHelpers(unsigned value);
/// The rank a building sends out against an attacker, as the place among the ranks it holds, counted from the weakest
/// (as nobMilitary::chooseSoldier)
unsigned getDefenceRank(unsigned numRanksHeld, unsigned value);
/// Soldiers of a building with numTroops in it that may join an attack close by (as
/// nobMilitary::getNumSoldiersForAttack, without the soldiers it loses for a far target)
unsigned getAttackers(unsigned numTroops, unsigned value);
/// Soldiers a military building with places for maxTroops wants at the value of its zone (as
/// nobMilitary::calcRequiredNumTroops)
unsigned getOccupation(unsigned maxTroops, unsigned value);
/// Whether tile i of numTiles in the row of the active defence shows a fight on the way: the tiles fill from the right,
/// like the bar (nothing at the left end, all at the right end)
bool isTileIntercepted(unsigned numTiles, unsigned value, unsigned i);

/// The numbers of the own player the notes tell
struct Effects
{
    /// Places for soldiers in a barracks, a guardhouse, a watchtower and a fortress of the nation of the player
    std::array<unsigned, NUM_MILITARY_BLDS> maxTroops{};
    /// Sets of a sword, a shield, a beer and a helper in the stores, the stuff of a recruit
    unsigned kits = 0;
    /// Soldiers in the military buildings
    unsigned soldiers = 0;
    /// Of them those the buildings may send to an attack close by
    unsigned attackers = 0;
    /// The military buildings in each zone and the soldiers they want together
    helpers::EnumArray<unsigned, FrontierDistance> zoneBuildings{};
    helpers::EnumArray<unsigned, FrontierDistance> zoneSoldiers{};
};
Effects getEffects(const GamePlayer& player, const MilitarySettings& settings);

/// The tooltip: what the setting does exactly. isLimitingReoccupation: the addon of the defenders limits the soldiers
/// a building under attack calls to the setting of the defenders.
std::string getTooltip(Setting setting, const MilitarySettings& settings, const Effects& effects,
                       bool isLimitingReoccupation);

} // namespace graphicsMod::farView::militaryNotes
