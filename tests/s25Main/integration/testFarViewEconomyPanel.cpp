// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "buildings/nobUsual.h"
#include "factories/BuildingFactory.h"
#include "graphicsMod/farview/FarViewChain.h"
#include "graphicsMod/farview/FarViewEconomyPanel.h"
#include "graphicsMod/farview/FarViewGoods.h"
#include "graphicsMod/farview/FarViewGoodsPanel.h"
#include "ingameWindows/iwBuildingProductivities.h"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/WorldFixture.h"
#include "s25util/warningSuppression.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <vector>

namespace economyPanel = graphicsMod::farView::economyPanel;
namespace farView = graphicsMod::farView;

namespace {
struct SetProductivity : nobUsual
{
    using nobUsual::productivity;
};
RTTR_ATTRIBUTE_NO_UBSAN(vptr) void setProductivity(nobUsual& building, const unsigned short productivity)
{
    static_cast<SetProductivity&>(building).productivity = productivity;
}

/// Two players far enough apart for a few workshops round each headquarters
using WorkshopsFixture = WorldFixture<CreateEmptyWorld, 2, 40, 40>;

nobUsual& build(GameWorld& world, const BuildingType type, const unsigned player, const Position& offset)
{
    const MapPoint pos = world.makeMapPoint(world.getPlayer(player).getHQPos() + offset);
    return static_cast<nobUsual&>(*BuildingFactory::createBuilding(world, type, pos, player, Nation::Romans));
}
} // namespace

BOOST_AUTO_TEST_SUITE(FarViewEconomyPanelSuite)

BOOST_FIXTURE_TEST_CASE(TheWindowCountsTheOwnWorkshopsWithTheirAverageProductivity, WorkshopsFixture)
{
    const GamePlayer& own = world.getPlayer(0);
    BOOST_TEST(economyPanel::getFigures(own, BuildingType::Woodcutter).count == 0u);

    setProductivity(build(world, BuildingType::Woodcutter, 0, Position(4, 0)), 40);
    setProductivity(build(world, BuildingType::Woodcutter, 0, Position(-4, 0)), 80);
    setProductivity(build(world, BuildingType::Farm, 0, Position(0, 4)), 100);
    // The workshops of another player do not count
    setProductivity(build(world, BuildingType::Woodcutter, 1, Position(4, 0)), 0);

    const economyPanel::Figures woodcutters = economyPanel::getFigures(own, BuildingType::Woodcutter);
    BOOST_TEST(woodcutters.count == 2u);
    BOOST_TEST(woodcutters.productivity == 60u);
    // The same figure the window of the productivities of the game shows
    BOOST_TEST(woodcutters.productivity == own.getBuildingRegister().calcProductivities()[BuildingType::Woodcutter]);
    BOOST_TEST(economyPanel::getFigures(own, BuildingType::Farm).count == 1u);
    BOOST_TEST(economyPanel::getFigures(own, BuildingType::Sawmill).count == 0u);
    BOOST_TEST(economyPanel::getFigures(world.getPlayer(1), BuildingType::Woodcutter).count == 1u);
}

BOOST_FIXTURE_TEST_CASE(TheWindowListsTheWorkshopsOfTheWindowOfTheProductivities, WorkshopsFixture)
{
    const std::vector<BuildingType> types = economyPanel::getTypes(world.getPlayer(0));
    const auto& listed = iwBuildingProductivities::allIcons;
    BOOST_TEST(!types.empty());
    BOOST_TEST(types.size() <= listed.size());
    // In the order of that window
    for(size_t i = 1; i < types.size(); i++)
    {
        const auto before = std::find(listed.begin(), listed.end(), types[i - 1]);
        const auto after = std::find(listed.begin(), listed.end(), types[i]);
        BOOST_TEST((before < after));
        BOOST_TEST((after != listed.end()));
    }
    BOOST_TEST((std::find(types.begin(), types.end(), BuildingType::Catapult) == types.end()));
}

BOOST_FIXTURE_TEST_CASE(TheBuildingsOfTheChainAreOnlyThoseThePlayerHasBuilt, WorkshopsFixture)
{
    farView::chain::reset();
    farView::goods::resetChoice();
    farView::goods::toggleGood(GoodType::Boards);
    const GamePlayer& own = world.getPlayer(0);
    const auto types = [&own] {
        std::vector<BuildingType> result;
        for(const farView::goods::ChainPlace& place : farView::goodsPanel::getBuiltChainTypes(own))
            result.push_back(place.type);
        return result;
    };
    const auto has = [&types](const BuildingType type) {
        const std::vector<BuildingType> all = types();
        return std::find(all.begin(), all.end(), type) != all.end();
    };
    // No sawmill yet: the chain lists none, and no field shows a 0
    BOOST_TEST(!has(BuildingType::Sawmill));
    BOOST_TEST(!has(BuildingType::Woodcutter));
    build(world, BuildingType::Sawmill, 0, Position(4, 0));
    build(world, BuildingType::Woodcutter, 1, Position(4, 0));
    BOOST_TEST(has(BuildingType::Sawmill));
    // The woodcutter of another player does not count
    BOOST_TEST(!has(BuildingType::Woodcutter));
    // The stores: those that hold boards
    const unsigned stores = farView::goodsPanel::getStoreCount(own, {GoodType::Boards});
    BOOST_TEST(stores == (own.getInventory()[GoodType::Boards] > 0 ? 1u : 0u));
    BOOST_TEST(has(BuildingType::Storehouse) == (stores > 0));
    farView::goods::resetChoice();
    farView::chain::reset();
}

BOOST_AUTO_TEST_SUITE_END()
