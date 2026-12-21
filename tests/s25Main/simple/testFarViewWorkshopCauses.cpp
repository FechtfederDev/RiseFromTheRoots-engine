// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewWorkshopCauses.h"
#include "helpers/containerUtils.h"
#include "gameTypes/BuildingType.h"
#include <boost/test/unit_test.hpp>
#include <string>
#include <vector>

namespace causes = graphicsMod::farView::workshopCauses;
namespace reg = graphicsMod::reg;
using causes::Cause;
using causes::Symbol;

namespace {
constexpr unsigned BELOW = 50;

/// A worker at home and waiting, with nothing read yet
causes::Facts makeFacts(const BuildingType type)
{
    causes::Facts facts;
    facts.type = type;
    facts.productivity = 0;
    facts.hasWorker = true;
    facts.isWorkerHome = true;
    return facts;
}
} // namespace

BOOST_AUTO_TEST_SUITE(FarViewWorkshopCausesSuite)

BOOST_AUTO_TEST_CASE(ThePlayerSetsBelowWhichProductivityTheCausesShow)
{
    BOOST_TEST(causes::getBelowPercent() == BELOW);
    reg::set(reg::Key::far_view_workshop_cause_below_percent, 0);
    BOOST_TEST(causes::getBelowPercent() == 0u);
    reg::set(reg::Key::far_view_workshop_cause_below_percent,
             reg::entry(reg::Key::far_view_workshop_cause_below_percent).defaultValue);
}

BOOST_AUTO_TEST_CASE(AWorkshopWorkingWellOrStoppedShowsNoCause)
{
    causes::Facts facts = makeFacts(BuildingType::Sawmill);
    facts.hasWorker = false;
    facts.productivity = BELOW;
    BOOST_TEST(causes::getSymbols(facts, BELOW).empty());
    facts.productivity = 0;
    facts.isProductionStopped = true;
    BOOST_TEST(causes::getSymbols(facts, BELOW).empty());
    facts.isProductionStopped = false;
    BOOST_TEST(causes::getSymbols(facts, 0).empty());
}

BOOST_AUTO_TEST_CASE(AWorkshopWithoutAWorkerShowsItButNotWhileHeWalksToIt)
{
    causes::Facts facts = makeFacts(BuildingType::Sawmill);
    facts.hasWorker = false;
    facts.isWorkerHome = false;
    BOOST_TEST((causes::getSymbols(facts, BELOW) == std::vector<Symbol>{{Cause::NoWorker, std::nullopt}}));
    facts.hasWorker = true;
    BOOST_TEST(causes::getSymbols(facts, BELOW).empty());
}

BOOST_AUTO_TEST_CASE(AWorkerWaitingShowsEachGoodMissing)
{
    causes::Facts facts = makeFacts(BuildingType::Metalworks);
    facts.missingGoods = {GoodType::Iron, GoodType::Boards};
    // Only while he waits for them: else the goods are on their way and he works
    BOOST_TEST(causes::getSymbols(facts, BELOW).empty());
    facts.isWaitingForGoods = true;
    BOOST_TEST((causes::getSymbols(facts, BELOW)
                == std::vector<Symbol>{{Cause::MissingGood, GoodType::Iron}, {Cause::MissingGood, GoodType::Boards}}));
}

BOOST_AUTO_TEST_CASE(AWorkerFindingNothingShowsNoLandOrNoResources)
{
    causes::Facts farm = makeFacts(BuildingType::Farm);
    farm.hasWork = false;
    BOOST_TEST((causes::getSymbols(farm, BELOW) == std::vector<Symbol>{{Cause::NoLand, std::nullopt}}));
    causes::Facts mine = makeFacts(BuildingType::CoalMine);
    mine.isWaitingForGoods = true;
    mine.missingGoods = {GoodType::Fish};
    mine.hasWork = false;
    // (nothing to dig comes before the food)
    BOOST_TEST((causes::getSymbols(mine, BELOW) == std::vector<Symbol>{{Cause::NoResources, GoodType::Coal}}));
    mine.hasWork = true;
    BOOST_TEST((causes::getSymbols(mine, BELOW) == std::vector<Symbol>{{Cause::MissingGood, GoodType::Fish}}));
}

BOOST_AUTO_TEST_CASE(WhereTheGameCannotTellNoSymbolGuesses)
{
    // A hunter finding no game: the game keeps no reason
    causes::Facts hunter = makeFacts(BuildingType::Hunter);
    BOOST_TEST((causes::getNeed(BuildingType::Hunter) == causes::Need::Nothing));
    BOOST_TEST(causes::getSymbols(hunter, BELOW).empty());
    BOOST_TEST(!causes::getResourceGood(BuildingType::Hunter).has_value());
}

BOOST_AUTO_TEST_CASE(TheNeedsOfTheWorkersAreTheLandOrItsResources)
{
    for(const BuildingType type :
        {BuildingType::Forester, BuildingType::Farm, BuildingType::Charburner, BuildingType::Vineyard})
        BOOST_TEST((causes::getNeed(type) == causes::Need::Land));
    for(const BuildingType type : {BuildingType::Woodcutter, BuildingType::Quarry, BuildingType::Fishery,
                                   BuildingType::GoldMine, BuildingType::Well})
    {
        BOOST_TEST((causes::getNeed(type) == causes::Need::Resources));
        BOOST_TEST(causes::getResourceGood(type).has_value());
    }
    BOOST_TEST((causes::getNeed(BuildingType::Sawmill) == causes::Need::Nothing));
}

BOOST_AUTO_TEST_CASE(TheSymbolsStandInARowCentredOverTheBuilding)
{
    const std::vector<PointF> places = causes::getPlaces(PointF(100.f, 50.f), 3, 20.f, 22.f);
    BOOST_TEST_REQUIRE(places.size() == 3u);
    BOOST_TEST(places[0].x == 78.f);
    BOOST_TEST(places[1].x == 100.f);
    BOOST_TEST(places[2].x == 122.f);
    BOOST_TEST(places[1].y == 50.f);
    BOOST_TEST(causes::getPlaces(PointF(0.f, 0.f), 0, 20.f, 22.f).empty());
}

BOOST_AUTO_TEST_CASE(TheSymbolUnderTheMouseIsTheOneWhoseDiscHoldsIt)
{
    const std::vector<PointF> places = causes::getPlaces(PointF(100.f, 50.f), 3, 20.f, 22.f);
    BOOST_TEST((causes::getSymbolAt(places, 20.f, PointF(100.f, 50.f)) == 1u));
    BOOST_TEST((causes::getSymbolAt(places, 20.f, PointF(78.f + 9.f, 50.f)) == 0u));
    BOOST_TEST((causes::getSymbolAt(places, 20.f, PointF(122.f, 50.f + 9.f)) == 2u));
    // Between two discs, above the row and beside it nothing
    BOOST_TEST(!causes::getSymbolAt(places, 20.f, PointF(89.f, 50.f)).has_value());
    BOOST_TEST(!causes::getSymbolAt(places, 20.f, PointF(100.f, 39.f)).has_value());
    BOOST_TEST(!causes::getSymbolAt(places, 20.f, PointF(133.f, 50.f)).has_value());
    // (the corner of the square round a disc is outside of it)
    BOOST_TEST(!causes::getSymbolAt(places, 20.f, PointF(100.f + 8.f, 50.f + 8.f)).has_value());
    BOOST_TEST(!causes::getSymbolAt({}, 20.f, PointF(100.f, 50.f)).has_value());
}

BOOST_AUTO_TEST_CASE(EachSymbolTellsItsCauseInWords)
{
    const std::string missing =
      causes::getText(causes::Symbol{causes::Cause::MissingGood, GoodType::Wood}, BuildingType::Sawmill);
    BOOST_TEST(missing == "Missing: Wood");
    BOOST_TEST(causes::getText(causes::Symbol{causes::Cause::NoWorker, std::nullopt}, BuildingType::Fishery)
               == "No worker (Fisher)");
    // Each type with a need names what its worker finds none of or no room for, each in its own words
    std::vector<std::string> texts;
    for(const BuildingType type :
        {BuildingType::Forester, BuildingType::Farm, BuildingType::Charburner, BuildingType::Vineyard,
         BuildingType::Woodcutter, BuildingType::Quarry, BuildingType::Fishery, BuildingType::CoalMine,
         BuildingType::IronMine, BuildingType::GoldMine, BuildingType::GraniteMine, BuildingType::Well})
    {
        const causes::Cause cause =
          causes::getNeed(type) == causes::Need::Land ? causes::Cause::NoLand : causes::Cause::NoResources;
        const std::string text = causes::getText(causes::Symbol{cause, causes::getResourceGood(type)}, type);
        BOOST_TEST(!text.empty());
        BOOST_TEST(!helpers::contains(texts, text));
        texts.push_back(text);
    }
    BOOST_TEST(causes::getText(causes::Symbol{causes::Cause::NoResources, GoodType::Fish}, BuildingType::Fishery)
               == "No fish in reach");
}

BOOST_AUTO_TEST_CASE(APictureIsCentredOnItsVisiblePartAndFillsTheSizeWithIt)
{
    // A picture of 20 by 16 pixels whose visible part is the 8 by 6 pixels from 10,2 (as a good drawn up right)
    const causes::PictureBox box{PointF(14.f, 5.f), PointF(8.f, 6.f)};
    const causes::PicturePlace place = causes::placePicture(box, PointF(100.f, 50.f), 16.f);
    BOOST_TEST(place.scale == 2.f);
    // The middle of the visible part lies on the centre, whatever the margins
    BOOST_TEST(place.topLeft.x + box.middle.x * place.scale == 100.f);
    BOOST_TEST(place.topLeft.y + box.middle.y * place.scale == 50.f);
    // A tall picture fills the size with its height
    BOOST_TEST(
      causes::placePicture(causes::PictureBox{PointF(4.f, 8.f), PointF(4.f, 16.f)}, PointF(0.f, 0.f), 16.f).scale
      == 1.f);
}

BOOST_AUTO_TEST_SUITE_END()
