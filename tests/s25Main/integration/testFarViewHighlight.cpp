// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "buildings/noBaseBuilding.h"
#include "factories/BuildingFactory.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewEconomy.h"
#include "graphicsMod/farview/FarViewGame.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewWorkshopChain.h"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/WorldFixture.h"
#include <boost/test/unit_test.hpp>
#include <array>
#include <utility>

namespace farView = graphicsMod::farView;
namespace reg = graphicsMod::reg;

namespace {
/// Two players, the buildings placed in the land round the headquarters of the first
struct HighlightFixture : WorldFixture<CreateEmptyWorld, 2, 40, 40>
{
    /// Every switch of the register on its default, the workshops view shown as a plan with no type chosen
    HighlightFixture()
    {
        reg::resetToDefaults();
        farView::clearChosenWorkshops();
        reg::set(reg::Key::far_view_sites, 1);
        reg::set(reg::Key::far_view_mode, static_cast<int>(farView::View::Economy));
    }
    ~HighlightFixture()
    {
        farView::clearChosenWorkshops();
        reg::resetToDefaults();
    }

    /// A building of the type dx nodes east of the headquarters of the player
    const noBaseBuilding& build(const BuildingType type, const int dx, const unsigned char player = VIEWER)
    {
        const MapPoint hq = world.getPlayer(player).getHQPos();
        const MapPoint pt(static_cast<MapCoord>(hq.x + dx), hq.y);
        const noBaseBuilding* building = BuildingFactory::createBuilding(world, type, pt, player, Nation::Romans);
        BOOST_TEST_REQUIRE(building);
        return *building;
    }

    static constexpr unsigned char VIEWER = 0;
    /// The chain of the workshops view, never updated: no partners
    const farView::workshopChain::Chain chain;
};

/// Distance of a workshop from the headquarters and the next workshop in nodes, enough for large buildings
constexpr int SPACING_NODES = 4;
/// Workshops whose buildings are of classes derived from nobUsual, and one that is a nobUsual itself, with their
/// distance east of the headquarters in nodes
constexpr std::array<std::pair<BuildingType, int>, 3> WORKSHOPS = {{{BuildingType::Temple, -SPACING_NODES},
                                                                    {BuildingType::Shipyard, SPACING_NODES},
                                                                    {BuildingType::Sawmill, 2 * SPACING_NODES}}};
} // namespace

BOOST_FIXTURE_TEST_SUITE(FarViewHighlightWorldSuite, HighlightFixture)

BOOST_AUTO_TEST_CASE(TheWorkshopsViewHighlightsEveryWorkshopWhateverItsClass)
{
    BOOST_TEST_REQUIRE(farView::showsEconomyPlan());
    for(const auto& [type, dx] : WORKSHOPS)
    {
        const noBaseBuilding& building = build(type, dx);
        BOOST_TEST_REQUIRE(farView::isWorkshop(type));
        BOOST_TEST(farView::isHighlightedBuilding(VIEWER, building, chain));
        // Chosen alone, the workshop stays highlighted
        farView::chooseWorkshop(type);
        BOOST_TEST(farView::isHighlightedBuilding(VIEWER, building, chain));
        farView::clearChosenWorkshops();
    }
}

BOOST_AUTO_TEST_CASE(AWorkshopOfAnotherTypeChosenLeavesTheTempleAndTheShipyardOut)
{
    const noBaseBuilding& temple = build(BuildingType::Temple, -SPACING_NODES);
    const noBaseBuilding& shipyard = build(BuildingType::Shipyard, SPACING_NODES);
    farView::chooseWorkshop(BuildingType::Sawmill);
    BOOST_TEST(!farView::isHighlightedBuilding(VIEWER, temple, chain));
    BOOST_TEST(!farView::isHighlightedBuilding(VIEWER, shipyard, chain));
}

BOOST_AUTO_TEST_CASE(TheTempleOfAnotherPlayerIsNotHighlighted)
{
    const noBaseBuilding& temple = build(BuildingType::Temple, SPACING_NODES, 1);
    BOOST_TEST(!farView::isHighlightedBuilding(VIEWER, temple, chain));
}

BOOST_AUTO_TEST_SUITE_END()
