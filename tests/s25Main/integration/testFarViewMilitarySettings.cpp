// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobMilitary.h"
#include "factories/BuildingFactory.h"
#include "factories/GameCommandFactory.h"
#include "figures/nofPassiveSoldier.h"
#include "graphicsMod/farview/FarViewDiplomacy.h"
#include "graphicsMod/farview/FarViewMilitaryNotes.h"
#include "graphicsMod/farview/FarViewMilitaryPanel.h"
#include "postSystem/PostManager.h"
#include "worldFixtures/WorldWithGCExecution.h"
#include "gameData/MilitaryConsts.h"
#include "gameData/SettingTypeConv.h"
#include "s25util/Serializer.h"
#include <boost/test/unit_test.hpp>
#include <memory>
#include <vector>

namespace diplomacy = graphicsMod::farView::diplomacy;
namespace militaryNotes = graphicsMod::farView::militaryNotes;
namespace militaryPanel = graphicsMod::farView::militaryPanel;

namespace {
/// The commands sent to it, serialized, instead of running them
class CommandRecorder : public GameCommandFactory
{
public:
    std::vector<std::vector<uint8_t>> sent;

protected:
    bool addGC(gc::GameCommandPtr gc) override
    {
        Serializer ser;
        gc->serialize(ser);
        sent.emplace_back(ser.getData(), ser.getData() + ser.getLength());
        return true;
    }
};

/// A fortress of player 0 beside its headquarters with soldiers of the rank, as if they walked in
nobMilitary& buildFortress(GameWorld& world, const unsigned numSoldiers)
{
    const MapPoint pt = world.makeMapPoint(world.getPlayer(0).getHQPos() + Position(4, 0));
    auto* fortress =
      dynamic_cast<nobMilitary*>(BuildingFactory::createBuilding(world, BuildingType::Fortress, pt, 0, Nation::Romans));
    BOOST_TEST_REQUIRE(fortress);
    for(unsigned i = 0; i < numSoldiers; i++)
    {
        auto& soldier = world.addFigure(pt, std::make_unique<nofPassiveSoldier>(pt, 0, fortress, fortress, 0));
        world.getPlayer(0).increaseInventoryJob(soldier.getJobType(), 1);
        soldier.walkToGoal();
    }
    BOOST_TEST_REQUIRE(fortress->getNumTroops() == numSoldiers);
    return *fortress;
}

MilitarySettings getSettings(const GamePlayer& player)
{
    MilitarySettings settings{};
    for(unsigned i = 0; i < settings.size(); i++)
        settings[i] = player.getMilitarySetting(i);
    return settings;
}

std::array<bool, militaryPanel::NUM_SETTINGS> allSettings()
{
    std::array<bool, militaryPanel::NUM_SETTINGS> all{};
    all.fill(true);
    return all;
}

const Extent SCREEN(1280, 800);
} // namespace

BOOST_AUTO_TEST_SUITE(FarViewMilitarySettings)

BOOST_FIXTURE_TEST_CASE(TheNotesCountTheSoldiersAsTheGameDoes, WorldWithGCExecution2P)
{
    constexpr unsigned soldiers = 7;
    nobMilitary& fortress = buildFortress(world, soldiers);
    const unsigned places = fortress.getMaxTroopsCt();
    for(const FrontierDistance zone : helpers::enumRange<FrontierDistance>())
    {
        const unsigned scale = MILITARY_SETTINGS_SCALE[rttr::enumCast(militaryNotes::getZoneSetting(zone))];
        for(unsigned value = 0; value <= scale; value++)
            BOOST_TEST(militaryNotes::getOccupation(places, value) == fortress.calcRequiredNumTroops(zone, value));
    }
    // Close to the fortress, so no soldier stays back for the distance
    const MapPoint target = world.makeMapPoint(fortress.getPos() + Position(6, 0));
    GamePlayer& player = world.getPlayer(0);
    for(unsigned value = 0; value <= MILITARY_SETTINGS_SCALE[3]; value++)
    {
        MilitarySettings settings = getSettings(player);
        settings[3] = static_cast<uint8_t>(value);
        player.changeMilitarySettings(settings);
        BOOST_TEST(militaryNotes::getAttackers(soldiers, value) == fortress.getNumSoldiersForAttack(target));
        const militaryNotes::Effects effects = militaryNotes::getEffects(player, settings);
        BOOST_TEST(effects.soldiers == soldiers);
        BOOST_TEST(effects.attackers == fortress.getNumSoldiersForAttack(target));
    }
    // The zone of the fortress and the soldiers it wants there; the stuff of the recruits in the headquarters
    const MilitarySettings settings = getSettings(player);
    const militaryNotes::Effects effects = militaryNotes::getEffects(player, settings);
    const FrontierDistance zone = fortress.getFrontierDistance();
    BOOST_TEST(effects.zoneBuildings[zone] == 1u);
    BOOST_TEST(effects.zoneSoldiers[zone] == fortress.calcRequiredNumTroops());
    BOOST_TEST(effects.maxTroops.back() == places);
    const Inventory& stuff = player.getFirstWH()->getInventory();
    BOOST_TEST(
      effects.kits
      == std::min({stuff[GoodType::Sword], stuff[GoodType::ShieldRomans], stuff[GoodType::Beer], stuff[Job::Helper]}));
}

BOOST_AUTO_TEST_CASE(TheNotesFollowTheRulesOfTheRecruitsAndTheDefence)
{
    // A store recruits only with ten helpers fewer for each step, at least one
    BOOST_TEST(militaryNotes::getRecruitHelpers(0) == 100u);
    BOOST_TEST(militaryNotes::getRecruitHelpers(5) == 50u);
    BOOST_TEST(militaryNotes::getRecruitHelpers(10) == 1u);
    // With all five ranks 0 and 1 send the weakest, only 5 the strongest
    BOOST_TEST(militaryNotes::getDefenceRank(5, 0) == 0u);
    BOOST_TEST(militaryNotes::getDefenceRank(5, 1) == 0u);
    BOOST_TEST(militaryNotes::getDefenceRank(5, 3) == 2u);
    BOOST_TEST(militaryNotes::getDefenceRank(5, 5) == 4u);
    BOOST_TEST(militaryNotes::getDefenceRank(2, 4) == 0u);
    BOOST_TEST(militaryNotes::getDefenceRank(2, 5) == 1u);
    // A building with one soldier keeps him
    BOOST_TEST(militaryNotes::getAttackers(1, 5) == 0u);
}

BOOST_AUTO_TEST_CASE(TheTilesOfTheActiveDefenceFillFromTheRightLikeTheBar)
{
    for(unsigned value = 0; value <= 5; value++)
        for(unsigned i = 0; i < 5; i++)
            BOOST_TEST(militaryNotes::isTileIntercepted(5, value, i) == (i >= 5 - value));
    // Nobody goes out at the left end of the bar, all at the right end
    BOOST_TEST(!militaryNotes::isTileIntercepted(5, 0, 4));
    BOOST_TEST(militaryNotes::isTileIntercepted(5, 5, 0));
}

BOOST_AUTO_TEST_CASE(TheDiplomacyListsAllOthersAndNobodyWhileTheTeamsAreLocked)
{
    using Partners = std::vector<unsigned char>;
    diplomacy::Facts facts;
    facts.others = {1, 2, 3};
    // All others as in the window of the diplomacy of the game, AIs too
    BOOST_TEST((diplomacy::getPartners(facts) == Partners({1, 2, 3})));
    // Locked teams allow no treaties at all, as the window of the game says
    facts.isLocked = true;
    BOOST_TEST(diplomacy::getPartners(facts).empty());
    BOOST_TEST(diplomacy::getPartners(diplomacy::Facts{}).empty());
}

BOOST_FIXTURE_TEST_CASE(TheFactsOfTheDiplomacyAreThoseOfTheGame, WorldWithGCExecution3P)
{
    using Partners = std::vector<unsigned char>;
    BOOST_TEST((diplomacy::getPartners(diplomacy::getFacts(world, 0)) == Partners({1, 2})));
    // A game against an AI has diplomacy too: the AI says it does not answer
    world.getPlayer(2).ps = PlayerState::AI;
    BOOST_TEST((diplomacy::getPartners(diplomacy::getFacts(world, 0)) == Partners({1, 2})));
    BOOST_TEST((diplomacy::getPartners(diplomacy::getFacts(world, 1)) == Partners({0, 2})));
    const GamePlayer& own = world.getPlayer(0);
    BOOST_TEST(diplomacy::getStatus(own, 2) != diplomacy::getStatus(own, 1));
    ggs.lockedTeams = true;
    BOOST_TEST(diplomacy::getPartners(diplomacy::getFacts(world, 0)).empty());
    ggs.lockedTeams = false;
    world.getPlayer(1).ps = PlayerState::Locked;
    world.getPlayer(2).ps = PlayerState::Locked;
    BOOST_TEST(diplomacy::getPartners(diplomacy::getFacts(world, 0)).empty());
}

BOOST_AUTO_TEST_CASE(TheDiplomacyIsATabBesideTheSettings)
{
    militaryPanel::Extras extras;
    extras.tab = militaryPanel::Tab::Diplomacy;
    const militaryPanel::Layout noPartners = militaryPanel::getLayout(SCREEN, allSettings(), extras);
    // Without partners the tab is there but empty
    BOOST_TEST(!noPartners.settings.has_value());
    BOOST_TEST(noPartners.diplomacy.empty());
    BOOST_TEST(noPartners.settingsTab.right == noPartners.diplomacyTab.left);
    extras.tab = militaryPanel::Tab::Settings;
    extras.partners = {1, 2, 3};
    const militaryPanel::Layout settingsTab = militaryPanel::getLayout(SCREEN, allSettings(), extras);
    extras.tab = militaryPanel::Tab::Diplomacy;
    const militaryPanel::Layout diplomacyTab = militaryPanel::getLayout(SCREEN, allSettings(), extras);
    for(const militaryPanel::Layout* layout : {&settingsTab, &diplomacyTab})
    {
        BOOST_TEST(layout->settingsTab.right == layout->diplomacyTab.left);
        // The window stays where it is when the tab changes
        BOOST_TEST((layout->frame == settingsTab.frame));
        const auto centre = [](const Rect& r) { return r.getOrigin() + Position(r.getSize() / 2u); };
        const militaryPanel::Hit hit = militaryPanel::getHit(*layout, centre(layout->diplomacyTab));
        BOOST_TEST_REQUIRE(hit.tab.has_value());
        BOOST_TEST((*hit.tab == militaryPanel::Tab::Diplomacy));
    }
    BOOST_TEST(settingsTab.diplomacy.empty());
    BOOST_TEST(settingsTab.settings.has_value());
    BOOST_TEST_REQUIRE(diplomacyTab.diplomacy.size() == 3u);
    BOOST_TEST(!diplomacyTab.settings.has_value());
    BOOST_TEST((noPartners.frame == diplomacyTab.frame));
    for(size_t i = 0; i < diplomacyTab.diplomacy.size(); i++)
    {
        const diplomacy::Row& row = diplomacyTab.diplomacy[i];
        BOOST_TEST(row.player == extras.partners[i]);
        BOOST_TEST(
          (row.nonAggression.right <= diplomacyTab.frame.right && row.status.bottom < diplomacyTab.frame.bottom));
        BOOST_TEST(row.status.bottom < diplomacyTab.statisticsButton.top);
        const Position inAlliance = row.alliance.getOrigin() + Position(row.alliance.getSize() / 2u);
        const militaryPanel::Hit hit = militaryPanel::getHit(diplomacyTab, inAlliance);
        BOOST_TEST_REQUIRE(hit.pact.has_value());
        BOOST_TEST(hit.pact->player == row.player);
        BOOST_TEST((hit.pact->pact == PactType::TreatyOfAlliance));
    }
}

BOOST_FIXTURE_TEST_CASE(EachSliderAndRankSendsTheCommandOfTheWindowOfTheMilitarySettings, WorldWithGCExecution2P)
{
    const militaryPanel::Layout layout = militaryPanel::getLayout(SCREEN, allSettings());
    BOOST_TEST_REQUIRE(layout.settings.has_value());
    const militaryPanel::SettingsPart& part = *layout.settings;
    std::vector<militaryPanel::Slider> sliders = {part.attack};
    for(const militaryPanel::ZoneRow& row : part.zones)
        sliders.push_back(row.slider);
    BOOST_TEST_REQUIRE(part.intercept.has_value());
    sliders.push_back(part.intercept->slider);
    // Clicks along each slider from the left to the right and on each rank
    std::vector<Position> clicks;
    for(const militaryPanel::Slider& slider : sliders)
    {
        for(int x = slider.area.left; x < slider.area.right; x += 3)
            clicks.emplace_back(x, slider.track.top + 1);
    }
    for(const Rect& tile : part.defenceRanks)
        clicks.push_back(tile.getOrigin() + Position(tile.getSize() / 2u));
    curPlayer = 0;
    MilitarySettings shown = getSettings(world.getPlayer(0));
    unsigned numSent = 0;
    for(const Position& click : clicks)
    {
        const militaryPanel::Hit hit = militaryPanel::getHit(layout, click);
        BOOST_TEST_REQUIRE(hit.setting.has_value());
        // The very command the window of the game sends for these settings
        MilitarySettings wanted = shown;
        wanted[*hit.setting] = static_cast<uint8_t>(hit.value);
        CommandRecorder fromPanel, fromWindow;
        MilitarySettings recorded = shown;
        const bool isSent = militaryPanel::changeSetting(hit, recorded, fromPanel);
        BOOST_TEST(isSent == (wanted != shown));
        if(isSent)
        {
            fromWindow.ChangeMilitary(wanted);
            BOOST_TEST((fromPanel.sent == fromWindow.sent));
        }
        // In the game the player has the settings the window shows
        if(militaryPanel::changeSetting(hit, shown, *this))
            numSent++;
        BOOST_TEST((shown == wanted));
        BOOST_TEST((getSettings(world.getPlayer(0)) == shown));
    }
    BOOST_TEST(numSent > sliders.size());
}

BOOST_FIXTURE_TEST_CASE(TheButtonsOfTheTreatiesSendWhatTheWindowOfTheDiplomacySends, WorldWithGCExecution2P)
{
    for(unsigned i = 0; i < world.getNumPlayers(); i++)
        world.getPostMgr().addPostBox(i);
    // As iwDiplomacy: without a treaty its window of the suggestion, else the cancellation
    BOOST_TEST((diplomacy::getAction(PactState::None) == diplomacy::Action::Suggest));
    BOOST_TEST((diplomacy::getAction(PactState::InProgress) == diplomacy::Action::Cancel));
    BOOST_TEST((diplomacy::getAction(PactState::Accepted) == diplomacy::Action::Cancel));

    curPlayer = 0;
    this->SuggestPact(1, PactType::TreatyOfAlliance, DURATION_INFINITE);
    curPlayer = 1;
    this->AcceptPact(0, PactType::TreatyOfAlliance, 0);
    BOOST_TEST_REQUIRE((world.getPlayer(0).getPactState(PactType::TreatyOfAlliance, 1) == PactState::Accepted));

    // The very command the window of the game sends
    CommandRecorder fromButton, fromWindow;
    diplomacy::press(diplomacy::Button{1, PactType::TreatyOfAlliance}, world.getPlayer(0), fromButton);
    fromWindow.CancelPact(PactType::TreatyOfAlliance, 1);
    BOOST_TEST_REQUIRE(fromButton.sent.size() == 1u);
    BOOST_TEST((fromButton.sent == fromWindow.sent));

    // In the game: the alliance ends when both cancel it
    curPlayer = 0;
    diplomacy::press(diplomacy::Button{1, PactType::TreatyOfAlliance}, world.getPlayer(0), *this);
    BOOST_TEST((world.getPlayer(0).getPactState(PactType::TreatyOfAlliance, 1) == PactState::Accepted));
    curPlayer = 1;
    diplomacy::press(diplomacy::Button{0, PactType::TreatyOfAlliance}, world.getPlayer(1), *this);
    BOOST_TEST((world.getPlayer(0).getPactState(PactType::TreatyOfAlliance, 1) == PactState::None));
}

BOOST_AUTO_TEST_SUITE_END()
