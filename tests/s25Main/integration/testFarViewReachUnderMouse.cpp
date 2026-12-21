// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "WindowManager.h"
#include "buildings/noBuildingSite.h"
#include "buildings/nobBaseWarehouse.h"
#include "desktops/dskGameInterface.h"
#include "drivers/VideoDriverWrapper.h"
#include "factories/BuildingFactory.h"
#include "graphicsMod/NewLook.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/WorldViewHook.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewReachHover.h"
#include "graphicsMod/farview/FarViewSwitcher.h"
#include "graphicsMod/ui/UiTheme.h"
#include "ingameWindows/IngameWindow.h"
#include "uiHelper/uiHelpers.hpp"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/WorldFixture.h"
#include "world/GameWorldView.h"
#include "world/GameWorldViewer.h"
#include "gameData/JobConsts.h"
#include "gameData/MilitaryConsts.h"
#include <boost/test/unit_test.hpp>
#include <array>
#include <memory>
#include <utility>

namespace farView = graphicsMod::farView;
namespace hover = graphicsMod::farView::reachHover;
namespace reg = graphicsMod::reg;

namespace {
struct MapDesktop : dskGameInterface
{
    explicit MapDesktop(std::shared_ptr<Game> game)
        : dskGameInterface(std::move(game), std::shared_ptr<NWFInfo>(), VIEWER, false)
    {}
    void msgPaintBefore() override {}
    void msgPaintAfter() override {}

    static constexpr unsigned VIEWER = 0;
};

/// The map of a game of two players with the view on the land of the first, every switch of the register on its default
struct ReachFixture : uiHelper::Fixture
{
    WorldFixture<CreateEmptyWorld, 2, 40, 40> game;
    MapDesktop* desktop;
    GameWorldView* view;
    hover::Hover state;

    ReachFixture()
    {
        reg::resetToDefaults();
        // (the new look is on with the interface theme, no package of graphics is loaded here)
        reg::set(reg::Key::ui_theme, 1);
        graphicsMod::uiTheme::setShown(true);
        farView::switcher::startGame(false);
        desktop = static_cast<MapDesktop*>(WINDOWMANAGER.switchTo(std::make_unique<MapDesktop>(game.game)));
        WINDOWMANAGER.draw();
        view = &desktop->getWorldView();
        view->setZoomFactor(1.f, false);
        view->moveToMapPt(getPos(0));
        BOOST_TEST_REQUIRE(graphicsMod::newLook::isOn());
    }
    ~ReachFixture() { reg::resetToDefaults(); }

    /// The node dx nodes east and dy rows south of the headquarters of the player
    MapPoint getPos(const int dx, const unsigned player = MapDesktop::VIEWER, const int dy = 0) const
    {
        const MapPoint hq = game.world.getPlayer(player).getHQPos();
        return game.world.makeMapPoint(Position(hq.x + dx, hq.y + dy));
    }
    const noBaseBuilding& build(const BuildingType type, const MapPoint pt, const unsigned char player)
    {
        const noBaseBuilding* building = BuildingFactory::createBuilding(game.world, type, pt, player, Nation::Romans);
        BOOST_TEST_REQUIRE(building);
        return *building;
    }
    const noBaseBuilding& build(const BuildingType type, const int dx, const unsigned char player = MapDesktop::VIEWER)
    {
        return build(type, getPos(dx, player), player);
    }
    /// Puts the mouse onto the wall of the building, a little above its foot
    void pointAt(const noBaseBuilding& building) const
    {
        const Position foot(game.world.getNodePos(building.getPos()) - view->getOffset());
        VIDEODRIVER.setMousePos(foot - Position(0, 10));
    }
    const noBaseBuilding* getFound(const noBaseBuilding& under) const
    {
        const PointF mouse(game.world.getNodePos(under.getPos()) - view->getOffset() - DrawPoint(0, 10));
        return hover::findBuilding(*view, under.getPos(), mouse, false);
    }
    /// A frame at seconds as the adapter runs it, the node nearest to the mouse that of the building
    void runFrame(const noBaseBuilding& under, const double seconds)
    {
        const auto mouse = hover::getMouse(*view);
        state.update(*view, mouse ? hover::findBuilding(*view, under.getPos(), *mouse, false) : nullptr, seconds);
    }
    bool isLineShown() const { return state.getLine().getReach().has_value(); }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(FarViewReachUnderMouseSuite, ReachFixture)

BOOST_AUTO_TEST_CASE(EveryOwnBuildingWithAReachIsFound)
{
    const auto* hq = game.world.getPlayer(0).getFirstWH();
    BOOST_TEST(getFound(*hq) == hq);
    // In two rows round the headquarters: the radius is the one the game knows
    const std::array<std::pair<BuildingType, unsigned>, 8> reaches = {
      {{BuildingType::Barracks, MILITARY_RADIUS[0]},
       {BuildingType::Guardhouse, MILITARY_RADIUS[1]},
       {BuildingType::Watchtower, MILITARY_RADIUS[2]},
       {BuildingType::Fortress, MILITARY_RADIUS[3]},
       {BuildingType::HarborBuilding, HARBOR_RADIUS},
       {BuildingType::LookoutTower, VISUALRANGE_LOOKOUTTOWER},
       {BuildingType::Catapult, CATAPULT_MAX_TARGET_RANGE},
       {BuildingType::Woodcutter, view->getBuildingRadius(BuildingType::Woodcutter)}}};
    double seconds = 0.;
    int i = 0;
    for(const auto& [type, radius] : reaches)
    {
        const MapPoint pt = getPos(-6 + (i % 4) * 4, MapDesktop::VIEWER, i < 4 ? -4 : 4);
        ++i;
        BOOST_TEST_CONTEXT("type " << static_cast<unsigned>(type))
        {
            const noBaseBuilding& building = build(type, pt, MapDesktop::VIEWER);
            view->moveToMapPt(pt);
            BOOST_TEST(getFound(building) == &building);
            pointAt(building);
            runFrame(building, seconds += 1.);
            runFrame(building, seconds += 0.6);
            BOOST_TEST_REQUIRE(isLineShown());
            BOOST_TEST((state.getLine().getReach()->center == building.getPos()));
            BOOST_TEST(state.getLine().getReach()->radius == radius);
            state.update(*view, nullptr, seconds += 1.);
            BOOST_TEST(!isLineShown());
        }
    }
}

BOOST_AUTO_TEST_CASE(NoReachNoLineNorOnABuildingSiteNorOfAnotherPlayer)
{
    BOOST_TEST(!getFound(build(BuildingType::Sawmill, -4)));
    for(const BuildingType type : {BuildingType::Woodcutter, BuildingType::Watchtower})
    {
        // (the game allows no military building within four nodes of the headquarters)
        const int dy = type == BuildingType::Woodcutter ? 4 : -6;
        const MapPoint sitePt = getPos(0, MapDesktop::VIEWER, dy);
        game.world.SetBuildingSite(type, sitePt, MapDesktop::VIEWER);
        const auto* site = game.world.getSpecObj<noBuildingSite>(sitePt);
        BOOST_TEST_REQUIRE(site);
        BOOST_TEST(!getFound(*site));
    }
    // Never of another player
    BOOST_TEST(!getFound(build(BuildingType::Woodcutter, 4, 1)));
    BOOST_TEST(!getFound(build(BuildingType::Watchtower, -4, 1)));
    BOOST_TEST(!getFound(*game.world.getPlayer(1).getFirstWH()));
}

BOOST_AUTO_TEST_CASE(TheBuildingIsFoundFromTheNodeAboveItToo)
{
    // (the mouse on the roof: the nearest node is the one above the building)
    const noBaseBuilding& woodcutter = build(BuildingType::Woodcutter, 4);
    const PointF roof(game.world.getNodePos(woodcutter.getPos()) - view->getOffset() - DrawPoint(0, 36));
    const MapPoint above = game.world.getNeighbour(woodcutter.getPos(), Direction::NorthEast);
    BOOST_TEST(hover::findBuilding(*view, above, roof, false) == &woodcutter);
}

BOOST_AUTO_TEST_CASE(TheLineShowsAfterTheMouseHasRestedAndGoesWithIt)
{
    const noBaseBuilding& woodcutter = build(BuildingType::Woodcutter, 4);
    const noBaseBuilding& fishery = build(BuildingType::Fishery, -4);
    pointAt(woodcutter);
    runFrame(woodcutter, 1.);
    runFrame(woodcutter, 1.49);
    BOOST_TEST(!isLineShown());
    runFrame(woodcutter, 1.51);
    BOOST_TEST_REQUIRE(isLineShown());
    BOOST_TEST((state.getLine().getReach()->center == woodcutter.getPos()));
    BOOST_TEST(state.getLine().getReach()->radius == view->getBuildingRadius(BuildingType::Woodcutter));
    // Onto another one: gone, and its line only after the wait there
    pointAt(fishery);
    runFrame(fishery, 2.);
    runFrame(fishery, 2.45);
    BOOST_TEST(!isLineShown());
    runFrame(fishery, 2.55);
    BOOST_TEST_REQUIRE(isLineShown());
    BOOST_TEST((state.getLine().getReach()->center == fishery.getPos()));
    // The wait is the one setting of the economy view
    reg::set(reg::Key::far_view_workshop_reach_rest_ms, 1000);
    pointAt(woodcutter);
    runFrame(woodcutter, 3.);
    runFrame(woodcutter, 3.9);
    BOOST_TEST(!isLineShown());
    runFrame(woodcutter, 4.1);
    BOOST_TEST(isLineShown());
}

BOOST_AUTO_TEST_CASE(ScrollingAndZoomingStartTheWaitAnew)
{
    const noBaseBuilding& woodcutter = build(BuildingType::Woodcutter, 4);
    pointAt(woodcutter);
    runFrame(woodcutter, 1.);
    // (a little, the mouse stays on the workshop)
    view->moveBy(DrawPoint(2, 1));
    runFrame(woodcutter, 1.4);
    runFrame(woodcutter, 1.8);
    BOOST_TEST(!isLineShown());
    runFrame(woodcutter, 2.);
    BOOST_TEST(isLineShown());
    // The mouse in the middle of the view stays where it is as the view zooms
    const Position middle(view->getSize() / 2u);
    view->moveBy(DrawPoint(game.world.getNodePos(woodcutter.getPos()) - view->getOffset()) - DrawPoint(middle));
    VIDEODRIVER.setMousePos(middle);
    runFrame(woodcutter, 3.);
    runFrame(woodcutter, 3.6);
    BOOST_TEST_REQUIRE(isLineShown());
    view->setZoomFactor(1.1f, false);
    runFrame(woodcutter, 3.7);
    runFrame(woodcutter, 4.1);
    BOOST_TEST(!isLineShown());
    runFrame(woodcutter, 4.3);
    BOOST_TEST(isLineShown());
}

BOOST_AUTO_TEST_CASE(TheMilitaryViewHasTheLineOnlyOfTheBuildingsThatHoldLand)
{
    const noBaseBuilding& woodcutter = build(BuildingType::Woodcutter, 4);
    const noBaseBuilding& watchtower = build(BuildingType::Watchtower, -4);
    const noBaseBuilding& catapult = build(BuildingType::Catapult, 8);
    const noBaseBuilding& lookout = build(BuildingType::LookoutTower, -8);
    const noBaseBuilding& foreign = build(BuildingType::Watchtower, 4, 1);
    const auto* hq = game.world.getPlayer(0).getFirstWH();
    reg::set(reg::Key::far_view_sites, 1);
    for(const farView::View shown : {farView::View::Off, farView::View::Economy, farView::View::Military})
    {
        reg::set(reg::Key::far_view_mode, static_cast<int>(shown));
        BOOST_TEST_REQUIRE((farView::current() == shown));
        pointAt(watchtower);
        BOOST_TEST(hover::getMouse(*view).has_value());
        BOOST_TEST(getFound(watchtower) == &watchtower);
        BOOST_TEST(getFound(*hq) == hq);
        BOOST_TEST(!getFound(foreign));
        // (the catapults have their own pulse in the military view)
        const bool isMilitary = shown == farView::View::Military;
        BOOST_TEST((getFound(woodcutter) == nullptr) == isMilitary);
        BOOST_TEST((getFound(catapult) == nullptr) == isMilitary);
        BOOST_TEST((getFound(lookout) == nullptr) == isMilitary);
        BOOST_TEST(hover::showsReachIn(shown, BuildingType::HarborBuilding));
    }
}

BOOST_AUTO_TEST_CASE(NothingOnAWindowNorWhileARoadIsBuilt)
{
    pointAt(build(BuildingType::Woodcutter, 4));
    BOOST_TEST_REQUIRE(hover::getMouse(*view).has_value());
    const Position mouse = VIDEODRIVER.getMousePos();
    auto& window =
      WINDOWMANAGER.show(std::make_unique<IngameWindow>(0, mouse - Position(20, 20), Extent(100, 100), "", nullptr));
    BOOST_TEST(!hover::getMouse(*view).has_value());
    window.close();
    WINDOWMANAGER.draw();
    BOOST_TEST_REQUIRE(hover::getMouse(*view).has_value());
    desktop->GI_StartRoadBuilding(game.world.getPlayer(0).getFirstWH()->getFlagPos(), false);
    BOOST_TEST(!hover::getMouse(*view).has_value());
    desktop->GI_CancelRoadBuilding();
    BOOST_TEST(hover::getMouse(*view).has_value());
}

BOOST_AUTO_TEST_CASE(NothingInAViewThatIsNotTheMapOfTheGame)
{
    pointAt(build(BuildingType::Woodcutter, 4));
    const GameWorldView other(view->getViewer(), Position(0, 0), view->getSize());
    BOOST_TEST(hover::isMainView(*view));
    BOOST_TEST(!hover::isMainView(other));
    BOOST_TEST(!hover::getMouse(other).has_value());
}

BOOST_AUTO_TEST_CASE(OneLineWithTheAddonOfTheGameOnOrOff)
{
    const noBaseBuilding& woodcutter = build(BuildingType::Woodcutter, 4);
    pointAt(woodcutter);
    for(const unsigned addon : {0u, 1u})
    {
        game.ggs.setSelection(AddonId::BUILDING_RADIUS, addon);
        BOOST_TEST(hover::getMouse(*view).has_value());
        // The reach of the game under the mouse counts as drawn: no second line and no red squares of the original
        view->showRadiusPreview(woodcutter.getPos(), view->getBuildingRadius(BuildingType::Woodcutter));
        BOOST_TEST(graphicsMod::worldViewHook::drawRadiusPreview(*view));
    }
    // With the original look of the reach the game shows it as it does without the mod, and the mod none
    reg::set(reg::Key::radius_preview, 0);
    BOOST_TEST(!hover::getMouse(*view).has_value());
    BOOST_TEST(!graphicsMod::worldViewHook::drawRadiusPreview(*view));
}

BOOST_AUTO_TEST_SUITE_END()
