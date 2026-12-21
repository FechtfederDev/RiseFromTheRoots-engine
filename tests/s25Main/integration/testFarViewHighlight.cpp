// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "buildings/noBaseBuilding.h"
#include "buildings/noBuildingSite.h"
#include "buildings/nobUsual.h"
#include "factories/BuildingFactory.h"
#include "figures/nofCarrier.h"
#include "figures/nofCatapultMan.h"
#include "figures/nofFarmer.h"
#include "figures/nofMiller.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/WorldViewHook.h"
#include "graphicsMod/farview/FarViewBlueprint.h"
#include "graphicsMod/farview/FarViewChain.h"
#include "graphicsMod/farview/FarViewEconomy.h"
#include "graphicsMod/farview/FarViewGame.h"
#include "graphicsMod/farview/FarViewGoods.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/WorldFixture.h"
#include "world/GameWorldViewer.h"
#include <boost/test/unit_test.hpp>
#include <array>
#include <utility>

namespace farView = graphicsMod::farView;
namespace reg = graphicsMod::reg;

namespace {
/// Two players, the buildings placed in the land round the headquarters of the first
struct HighlightFixture : WorldFixture<CreateEmptyWorld, 2, 40, 40>
{
    /// Every switch of the register on its default, the economy view shown as a plan with its tab of the workshops, no
    /// type chosen and the productivity of all turned off
    HighlightFixture()
    {
        reg::resetToDefaults();
        farView::chain::reset();
        farView::chain::setTab(farView::chain::Tab::Workshops);
        farView::setAllProductivity(false);
        reg::set(reg::Key::ui_theme, 1); // The views need the new interface
        reg::set(reg::Key::far_view_sites, 1);
        reg::set(reg::Key::far_view_mode, static_cast<int>(farView::View::Economy));
    }
    ~HighlightFixture()
    {
        farView::chain::reset();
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

    /// Whether the building is highlighted, after the chain followed the choice (as the drawing of a frame does)
    bool isHighlighted(const noBaseBuilding& building) const
    {
        const GameWorldViewer viewer(VIEWER, world);
        const farView::blueprint::GoldRoads roads(viewer);
        return farView::isHighlightedBuilding(VIEWER, building);
    }

    static constexpr unsigned char VIEWER = 0;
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

BOOST_AUTO_TEST_CASE(WithoutAChoiceOnlyTheProductivityOfAllHighlightsTheWorkshopsWhateverTheirClass)
{
    BOOST_TEST_REQUIRE(farView::showsEconomyPlan());
    for(const auto& [type, dx] : WORKSHOPS)
    {
        const noBaseBuilding& building = build(type, dx);
        BOOST_TEST_REQUIRE(farView::isWorkshop(type));
        // Nothing chosen: the whole road network, no building
        BOOST_TEST(!isHighlighted(building));
        // The button of the productivity of all: every workshop with its gauge
        farView::setAllProductivity(true);
        BOOST_TEST(isHighlighted(building));
        farView::setAllProductivity(false);
        // Chosen alone, the workshop is the middle of its chain
        farView::chooseWorkshop(type);
        BOOST_TEST(isHighlighted(building));
        farView::clearChosenWorkshops();
    }
}

BOOST_AUTO_TEST_CASE(TheEconomyViewOpensWithAllWorkshopsHighlightedInBothTabsUntilTheyAreTurnedOff)
{
    using farView::chain::Tab;
    const noBaseBuilding& sawmill = build(BuildingType::Sawmill, SPACING_NODES);
    const noBaseBuilding& well = build(BuildingType::Well, -SPACING_NODES);
    // As the view opens: the tab of the goods, nothing chosen
    farView::chain::reset();
    BOOST_TEST_REQUIRE((farView::chain::getTab() == Tab::Goods));
    for(const Tab tab : {Tab::Goods, Tab::Workshops, Tab::Goods})
    {
        farView::chain::setTab(tab);
        BOOST_TEST(isHighlighted(sawmill));
        BOOST_TEST(isHighlighted(well));
    }
    // A good shows its chain alone, taken out again all workshops are back
    farView::goods::toggleGood(GoodType::Boards);
    BOOST_TEST(isHighlighted(sawmill));
    BOOST_TEST(!isHighlighted(well));
    farView::goods::toggleGood(GoodType::Boards);
    BOOST_TEST(isHighlighted(well));
    // Turned off in the tab of the goods, off in the other one too
    farView::setAllProductivity(false);
    for(const Tab tab : {Tab::Goods, Tab::Workshops})
    {
        farView::chain::setTab(tab);
        BOOST_TEST(!isHighlighted(sawmill));
        BOOST_TEST(!isHighlighted(well));
    }
    // On again after the view was left
    farView::chain::leave();
    BOOST_TEST(isHighlighted(sawmill));
    BOOST_TEST(isHighlighted(well));
}

BOOST_AUTO_TEST_CASE(AWorkshopOfAnotherTypeChosenLeavesTheTempleAndTheShipyardOut)
{
    const noBaseBuilding& temple = build(BuildingType::Temple, -SPACING_NODES);
    const noBaseBuilding& shipyard = build(BuildingType::Shipyard, SPACING_NODES);
    // (a fishery: its fish goes to the mines, neither to the temple nor to the shipyard)
    farView::chooseWorkshop(BuildingType::Fishery);
    BOOST_TEST(!isHighlighted(temple));
    BOOST_TEST(!isHighlighted(shipyard));
    // The shipyard needs the boards of a sawmill: a consumer of its chain, one link after it
    farView::clearChosenWorkshops();
    reg::set(reg::Key::far_view_goods_down, 1);
    farView::chooseWorkshop(BuildingType::Sawmill);
    BOOST_TEST(isHighlighted(shipyard));
}

BOOST_AUTO_TEST_CASE(AWorkerInItsBuildingIsHighlightedWithIt)
{
    const MapPoint millPos = build(BuildingType::Mill, SPACING_NODES).getPos();
    auto& mill = *world.getSpecObj<nobUsual>(millPos);
    // The sails of the mill turn only as long as the miller works, he draws them
    const nofMiller miller(millPos, VIEWER, &mill);
    const noBase& shown = farView::getShownObject(world, miller, millPos);
    BOOST_TEST(&shown == &mill);
    farView::chooseWorkshop(BuildingType::Mill);
    BOOST_TEST_REQUIRE(isHighlighted(mill));
    BOOST_TEST(farView::isHighlightedBuilding(VIEWER, shown));
    farView::clearChosenWorkshops();
    BOOST_TEST(!isHighlighted(mill));
    BOOST_TEST(!farView::isHighlightedBuilding(VIEWER, shown));
    // On his way he is a figure as any other
    BOOST_TEST(&farView::getShownObject(world, miller, MapPoint::invalid()) == &miller);

    // The catapult turns on the roof as its man draws it
    const MapPoint catapultPos = build(BuildingType::Catapult, -SPACING_NODES).getPos();
    auto& catapult = *world.getSpecObj<nobUsual>(catapultPos);
    const nofCatapultMan catapultMan(catapultPos, VIEWER, &catapult);
    BOOST_TEST(&farView::getShownObject(world, catapultMan, catapultPos) == &catapult);
}

BOOST_AUTO_TEST_CASE(FiguresOutsideTheirBuildingAreNotHighlightedWithIt)
{
    const MapPoint farmPos = build(BuildingType::Farm, SPACING_NODES).getPos();
    auto& farm = *world.getSpecObj<nobUsual>(farmPos);
    const nofFarmer farmer(farmPos, VIEWER, &farm);
    const MapPoint field(farmPos.x, static_cast<MapCoord>(farmPos.y + 2));
    BOOST_TEST(&farView::getShownObject(world, farmer, field) == &farmer);
    // Nobody else on the node of a building belongs to it, and an object of the map is itself
    const nofCarrier carrier(CarrierType::Normal, farmPos, VIEWER, nullptr, nullptr);
    BOOST_TEST(&farView::getShownObject(world, carrier, farmPos) == &carrier);
    BOOST_TEST(&farView::getShownObject(world, farm, farmPos) == &farm);
}

BOOST_AUTO_TEST_CASE(TheTempleOfAnotherPlayerIsNotHighlighted)
{
    const noBaseBuilding& temple = build(BuildingType::Temple, SPACING_NODES, 1);
    farView::chooseWorkshop(BuildingType::Temple);
    BOOST_TEST(!isHighlighted(temple));
}

BOOST_AUTO_TEST_CASE(TheChainOfTheChosenGoodHasItsProducersAndItsStores)
{
    // In the tab of the goods boards light the sawmill and the headquarters that holds boards
    farView::chain::setTab(farView::chain::Tab::Goods);
    farView::goods::toggleGood(GoodType::Boards);
    const noBaseBuilding& sawmill = build(BuildingType::Sawmill, 2 * SPACING_NODES);
    const noBaseBuilding& temple = build(BuildingType::Temple, -SPACING_NODES);
    BOOST_TEST(isHighlighted(sawmill));
    BOOST_TEST(!isHighlighted(temple));
    const auto* hq = world.getSpecObj<noBaseBuilding>(world.getPlayer(VIEWER).getHQPos());
    BOOST_TEST_REQUIRE(hq);
    BOOST_TEST(isHighlighted(*hq) == (world.getPlayer(VIEWER).getInventory()[GoodType::Boards] > 0));
    farView::goods::resetChoice();
}

BOOST_AUTO_TEST_CASE(TheViewsHideTheProductivityAndSoldiersOfTheOverlayAndNothingElse)
{
    const noBaseBuilding& sawmill = build(BuildingType::Sawmill, SPACING_NODES);
    const noBaseBuilding& barracks = build(BuildingType::Barracks, 2 * SPACING_NODES);
    const MapPoint hq = world.getPlayer(VIEWER).getHQPos();
    const MapPoint sitePos(static_cast<MapCoord>(hq.x - SPACING_NODES), hq.y);
    world.setNO(sitePos, new noBuildingSite(BuildingType::Sawmill, sitePos, VIEWER));
    const auto& site = *world.getSpecObj<noBaseBuilding>(sitePos);
    using farView::View;
    using graphicsMod::worldViewHook::drawsProductivityOf;
    // (the building sites again at the end: the overlay comes back with them)
    for(const View view : {View::Off, View::Economy, View::Military, View::Off})
    {
        reg::set(reg::Key::far_view_mode, static_cast<int>(view));
        const bool isShown = view == View::Off;
        BOOST_TEST(drawsProductivityOf(sawmill) == isShown);
        BOOST_TEST(drawsProductivityOf(barracks) == isShown);
        BOOST_TEST(drawsProductivityOf(site));
    }
    // Without the building sites no view is shown
    reg::set(reg::Key::far_view_mode, static_cast<int>(View::Military));
    reg::set(reg::Key::far_view_sites, 0);
    BOOST_TEST(drawsProductivityOf(sawmill));
    BOOST_TEST(drawsProductivityOf(barracks));
}

BOOST_AUTO_TEST_SUITE_END()
