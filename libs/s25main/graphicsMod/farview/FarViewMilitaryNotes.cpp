// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewMilitaryNotes.h"
#include "GamePlayer.h"
#include "buildings/nobBaseWarehouse.h"
#include "enum_cast.hpp"
#include "helpers/format.hpp"
#include "mygettext/mygettext.h"
#include "gameData/BuildingConsts.h"
#include "gameData/SettingTypeConv.h"
#include <algorithm>

namespace graphicsMod::farView::militaryNotes {

namespace {
    /// The first of the settings of the occupation, that of the interior (FrontierDistance::Far)
    constexpr unsigned FIRST_ZONE_SETTING = rttr::enumCast(Setting::Interior);
    /// The ranks a player may hold, all of which the note of the defence assumes
    constexpr unsigned ALL_RANKS = NUM_SOLDIER_RANKS;
    /// The helpers a store wants at the value 0 of the recruits, ten fewer for each step up, at least one
    /// (nobBaseWarehouse::canRecruitSoldiers)
    constexpr int RECRUIT_HELPERS_AT_NONE = 100;
    constexpr int RECRUIT_HELPERS_PER_STEP = 10;
    /// The military buildings by their sizes, the order of NUM_TROOPS
    constexpr std::array<BuildingType, NUM_MILITARY_BLDS> SIZES = {BuildingType::Barracks, BuildingType::Guardhouse,
                                                                   BuildingType::Watchtower, BuildingType::Fortress};

    /// What the soldier going out against an attacker is, from the weakest of all ranks to the strongest
    constexpr std::array<const char*, ALL_RANKS> DEFENCE_NOTES = {
      gettext_noop("Defence: the weakest steps out"), gettext_noop("Defence: a weak one steps out"),
      gettext_noop("Defence: a middle rank steps out"), gettext_noop("Defence: a strong one steps out"),
      gettext_noop("Defence: the strongest steps out")};
    /// The notes of the occupation of the zones in the order of FrontierDistance, with the soldiers of a fortress
    constexpr helpers::EnumArray<const char*, FrontierDistance> ZONE_NOTES = {
      {gettext_noop("Interior: fortress %1% of %2% soldiers"), gettext_noop("Centre: fortress %1% of %2% soldiers"),
       gettext_noop("Harbours: fortress %1% of %2% soldiers"), gettext_noop("Border: fortress %1% of %2% soldiers")}};
    /// Which buildings stand in a zone, as nobMilitary::lookForEnemyBuildings sorts them
    constexpr helpers::EnumArray<const char*, FrontierDistance> ZONE_MEANINGS = {
      {gettext_noop("Military buildings no enemy military building can reach with an attack."),
       gettext_noop("Military buildings in reach of an attack from an enemy military building, about 21 nodes and "
                    "more for larger buildings, but not at the border."),
       gettext_noop("Military buildings near a harbour point where enemies can land by sea, unless at the border."),
       gettext_noop("Military buildings whose land touches the land of an enemy military building.")}};

    /// The steps of the bar of the setting, as a number (the scales are bytes)
    unsigned getScale(const Setting setting) { return MILITARY_SETTINGS_SCALE[rttr::enumCast(setting)]; }

    /// Percent of the kits a store recruits at the value
    unsigned getRecruitPercent(const unsigned value)
    {
        constexpr unsigned percent = 100;
        return value * percent / getScale(Setting::Recruits);
    }

    unsigned getValue(const MilitarySettings& settings, const Setting setting)
    {
        return settings[rttr::enumCast(setting)];
    }

    unsigned getMaxTroops(const GamePlayer& player, const BuildingType type)
    {
        const auto* size = std::find(SIZES.begin(), SIZES.end(), type);
        RTTR_Assert(size != SIZES.end());
        return static_cast<unsigned>(NUM_TROOPS[player.nation][static_cast<size_t>(size - SIZES.begin())]);
    }

    std::string getOccupationTooltip(const FrontierDistance zone, const unsigned value, const Effects& effects)
    {
        std::string text = _(ZONE_MEANINGS[zone]);
        text += " ";
        text += _("Soldiers each holds:");
        const char* separator = " ";
        for(size_t i = 0; i < SIZES.size(); i++)
        {
            const unsigned places = effects.maxTroops[i];
            text += separator;
            text +=
              helpers::format(_("%1% %2% of %3%"), _(BUILDING_NAMES[SIZES[i]]), getOccupation(places, value), places);
            separator = ", ";
        }
        text += ". ";
        text +=
          helpers::format(_("Buildings there now: %1%, wanting %2% soldiers. The flag at a building shows its zone."),
                          effects.zoneBuildings[zone], effects.zoneSoldiers[zone]);
        return text;
    }
} // namespace

Setting getZoneSetting(const FrontierDistance zone)
{
    return Setting(FIRST_ZONE_SETTING + rttr::enumCast(zone));
}

unsigned getRecruitHelpers(const unsigned value)
{
    return static_cast<unsigned>(
      std::max(1, RECRUIT_HELPERS_AT_NONE - RECRUIT_HELPERS_PER_STEP * static_cast<int>(value)));
}

unsigned getDefenceRank(const unsigned numRanksHeld, const unsigned value)
{
    RTTR_Assert(numRanksHeld > 0);
    return (numRanksHeld - 1) * value / getScale(Setting::Defence);
}

unsigned getAttackers(const unsigned numTroops, const unsigned value)
{
    if(numTroops <= 1)
        return 0;
    return (numTroops - 1) * value / getScale(Setting::Attackers);
}

unsigned getOccupation(const unsigned maxTroops, const unsigned value)
{
    RTTR_Assert(maxTroops > 0);
    // (the four zones have the same scale)
    return (maxTroops - 1) * value / getScale(Setting::Interior) + 1;
}

Effects getEffects(const GamePlayer& player, const MilitarySettings& settings)
{
    Effects effects;
    for(size_t i = 0; i < SIZES.size(); i++)
        effects.maxTroops[i] = getMaxTroops(player, SIZES[i]);
    const BuildingRegister& buildings = player.getBuildingRegister();
    for(const nobBaseWarehouse* store : buildings.getStorehouses())
    {
        const Inventory& inventory = store->getInventory();
        effects.kits += std::min({inventory[GoodType::Sword], inventory[GoodType::ShieldRomans],
                                  inventory[GoodType::Beer], inventory[Job::Helper]});
    }
    const unsigned attackValue = getValue(settings, Setting::Attackers);
    for(const nobMilitary* building : buildings.getMilitaryBuildings())
    {
        const unsigned troops = building->getNumTroops();
        effects.soldiers += troops;
        effects.attackers += getAttackers(troops, attackValue);
        const FrontierDistance zone = building->getFrontierDistance();
        effects.zoneBuildings[zone]++;
        effects.zoneSoldiers[zone] +=
          getOccupation(getMaxTroops(player, building->getBuildingType()), getValue(settings, getZoneSetting(zone)));
    }
    return effects;
}

std::string getNote(const Setting setting, const MilitarySettings& settings, const Effects& effects)
{
    const unsigned value = getValue(settings, setting);
    switch(setting)
    {
        case Setting::Recruits:
            if(value == 0)
                return _("Recruits: none");
            if(effects.kits == 0)
                return helpers::format(_("Recruits: %1% %% of the kits"), getRecruitPercent(value));
            return helpers::format(_("Recruits: %1% %% of %2% kits"), getRecruitPercent(value), effects.kits);
        case Setting::Defence: return _(DEFENCE_NOTES[getDefenceRank(ALL_RANKS, value)]);
        case Setting::Defenders:
            if(value == 0)
                return _("Intercept: no attacker");
            return helpers::format(_("Intercept: %1% of %2% attackers"), value, getScale(setting));
        case Setting::Attackers:
            return helpers::format(_("Attack: up to %1% of %2% soldiers"), effects.attackers, effects.soldiers);
        case Setting::Interior:
        case Setting::Centre:
        case Setting::Harbours:
        case Setting::Border:
        {
            const auto zone = FrontierDistance(rttr::enumCast(setting) - FIRST_ZONE_SETTING);
            const unsigned fortress = effects.maxTroops.back();
            return helpers::format(_(ZONE_NOTES[zone]), getOccupation(fortress, value), fortress);
        }
    }
    return {};
}

std::string getTooltip(const Setting setting, const MilitarySettings& settings, const Effects& effects,
                       const bool isLimitingReoccupation)
{
    const unsigned value = getValue(settings, setting);
    const unsigned scale = getScale(setting);
    switch(setting)
    {
        case Setting::Recruits:
            return helpers::format(_("Each round a store makes this share of its kits into privates: a sword, a "
                                     "shield and a beer with a helper each. Helpers a store needs before it "
                                     "recruits: %1%. Kits in your stores now: %2%."),
                                   getRecruitHelpers(value), effects.kits);
        case Setting::Defence:
            return _("Who of a building steps out against an attacker: at 5 the strongest rank in it, at 0 and 1 the "
                     "weakest, in between a rank between them. From 2 on the stores send the strongest soldiers "
                     "first; from 3 on a building with too many sends its weakest home first.");
        case Setting::Defenders:
        {
            std::string text = helpers::format(
              _("When enemies march to attack you or an ally, a building near their way sends a soldier to meet "
                "them: for %1% of every %2% attackers. A building always keeps one soldier."),
              value, scale);
            if(isLimitingReoccupation)
            {
                text += " ";
                text += _("While under attack a building calls only this share of the soldiers it misses.");
            }
            return text;
        }
        case Setting::Attackers:
            return helpers::format(_("In an attack each military building in reach can send this share of its "
                                     "soldiers but one: %1% of a full fortress. From 22 nodes away one soldier "
                                     "fewer for each node. All your buildings: up to %2% of %3% soldiers."),
                                   getAttackers(effects.maxTroops.back(), value), effects.attackers, effects.soldiers);
        case Setting::Interior:
        case Setting::Centre:
        case Setting::Harbours:
        case Setting::Border:
            return getOccupationTooltip(FrontierDistance(rttr::enumCast(setting) - FIRST_ZONE_SETTING), value, effects);
    }
    return {};
}

} // namespace graphicsMod::farView::militaryNotes
