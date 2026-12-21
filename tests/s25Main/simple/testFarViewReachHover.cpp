// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewReachHover.h"
#include "graphicsMod/farview/FarViewReachPulse.h"
#include "graphicsMod/farview/FarViewRenderer.h"
#include "graphicsMod/ui/UiRadiusPreview.h"
#include "gameTypes/BuildingQuality.h"
#include <boost/test/unit_test.hpp>
#include <optional>

namespace hover = graphicsMod::farView::reachHover;
namespace reg = graphicsMod::reg;

BOOST_AUTO_TEST_SUITE(FarViewReachHoverSuite)

BOOST_AUTO_TEST_CASE(TheGameShowsTheReachUnderTheMouseOnlyWithoutTheNewLookOrTheLine)
{
    BOOST_TEST(graphicsMod::uiRadiusPreview::showsOutlineUnderMouse(false, 1));
    BOOST_TEST(graphicsMod::uiRadiusPreview::showsOutlineUnderMouse(true, 0));
    BOOST_TEST(!graphicsMod::uiRadiusPreview::showsOutlineUnderMouse(true, 1));
}

BOOST_AUTO_TEST_CASE(TheMouseRestsAsLongAsItStaysOnTheSameWorkshop)
{
    const DrawPoint offset(100, 50);
    hover::Rest rest;
    const auto update = [&](const unsigned objId, const double seconds) {
        return rest.update(objId, offset, 1.f, seconds);
    };
    BOOST_TEST(update(0, 1.) == 0.);
    BOOST_TEST(update(7, 2.) == 0.);
    BOOST_TEST(update(7, 2.25) == 0.25);
    BOOST_TEST(update(7, 3.) == 1.);
    // Onto another workshop, off the workshops and back: the rest starts anew each time
    BOOST_TEST(update(9, 3.5) == 0.);
    BOOST_TEST(update(9, 4.) == 0.5);
    BOOST_TEST(update(0, 4.5) == 0.);
    BOOST_TEST(update(0, 4.75) == 0.);
    BOOST_TEST(update(9, 5.) == 0.);
    BOOST_TEST(update(9, 5.5) == 0.5);
    // A time that runs back (a new game) gives no rest from before it
    BOOST_TEST(update(9, 1.) == 0.);
    BOOST_TEST(update(9, 1.5) == 0.5);
}

BOOST_AUTO_TEST_CASE(TheRestStartsAnewWhileTheMapMovesUnderTheMouse)
{
    hover::Rest rest;
    BOOST_TEST(rest.update(7, DrawPoint(100, 50), 1.f, 1.) == 0.);
    BOOST_TEST(rest.update(7, DrawPoint(100, 50), 1.f, 1.5) == 0.5);
    // Scrolled in each direction, then zoomed: from the last move on
    BOOST_TEST(rest.update(7, DrawPoint(101, 50), 1.f, 2.) == 0.);
    BOOST_TEST(rest.update(7, DrawPoint(101, 49), 1.f, 2.5) == 0.);
    BOOST_TEST(rest.update(7, DrawPoint(101, 49), 1.f, 2.75) == 0.25);
    BOOST_TEST(rest.update(7, DrawPoint(101, 49), 1.5f, 3.) == 0.);
    BOOST_TEST(rest.update(7, DrawPoint(101, 49), 1.5f, 3.5) == 0.5);
}

BOOST_AUTO_TEST_CASE(TheLineFadesInSoftlyAndOutFast)
{
    const hover::Reach reach{MapPoint(3, 4), 6};
    hover::Line line;
    line.update(std::nullopt, 10.);
    BOOST_TEST(!line.getReach());
    BOOST_TEST(line.getOpacity() == 0.f);
    line.update(reach, 10.05);
    BOOST_TEST_REQUIRE(line.getReach().has_value());
    BOOST_TEST((*line.getReach() == reach));
    const float first = line.getOpacity();
    BOOST_TEST(first > 0.f);
    BOOST_TEST(first < 0.5f);
    line.update(reach, 10.1);
    BOOST_TEST(line.getOpacity() > first);
    BOOST_TEST(line.getOpacity() < 1.f);
    line.update(reach, 10.2);
    BOOST_TEST(line.getOpacity() == 1.f);
    // It goes faster than it came, still at its place
    line.update(std::nullopt, 10.22);
    BOOST_TEST_REQUIRE(line.getReach().has_value());
    BOOST_TEST((*line.getReach() == reach));
    BOOST_TEST(line.getOpacity() < 1.f);
    line.update(std::nullopt, 10.3);
    BOOST_TEST(!line.getReach());
    BOOST_TEST(line.getOpacity() == 0.f);
}

BOOST_AUTO_TEST_CASE(TheLineOfAnotherReachWaitsUntilTheFirstIsGone)
{
    const hover::Reach first{MapPoint(3, 4), 6};
    const hover::Reach second{MapPoint(8, 4), 6};
    hover::Line line;
    line.update(first, 1.);
    line.update(first, 2.);
    line.update(second, 2.02);
    BOOST_TEST((line.getReach() == first));
    line.update(second, 2.2);
    BOOST_TEST(!line.getReach());
    line.update(second, 2.25);
    BOOST_TEST((line.getReach() == second));
    BOOST_TEST(line.getOpacity() < 1.f);
}

BOOST_AUTO_TEST_CASE(TheMouseIsOnAWorkshopOnItsPlateAndOnTheBuildingUpToItsRoof)
{
    // (the plate: 64 pixels half its width, the foot at (100, 200))
    const PointF foot(100.f, 200.f);
    const auto isOn = [&foot](const float dx, const float dy, const BuildingQuality size) {
        return hover::isOnBuilding(foot + PointF(dx, dy), foot, size, 64.f, true);
    };
    // On the plate: half as high as wide
    BOOST_TEST(isOn(0.f, 0.f, BuildingQuality::Hut));
    BOOST_TEST(isOn(-63.f, 0.f, BuildingQuality::Hut));
    BOOST_TEST(isOn(0.f, 31.f, BuildingQuality::Hut));
    BOOST_TEST(!isOn(0.f, 33.f, BuildingQuality::Hut));
    BOOST_TEST(!isOn(65.f, 0.f, BuildingQuality::Hut));
    // On the building: a node and more above its foot, where the nearest node is another one (regression)
    BOOST_TEST(isOn(0.f, -24.f, BuildingQuality::Hut));
    BOOST_TEST(isOn(20.f, -39.f, BuildingQuality::Hut));
    BOOST_TEST(!isOn(0.f, -41.f, BuildingQuality::Hut));
    BOOST_TEST(!isOn(40.f, -30.f, BuildingQuality::Hut));
    BOOST_TEST(isOn(0.f, -54.f, BuildingQuality::House));
    BOOST_TEST(!isOn(0.f, -56.f, BuildingQuality::House));
    BOOST_TEST(isOn(0.f, -74.f, BuildingQuality::Castle));
}

BOOST_AUTO_TEST_CASE(WithoutThePlateOnlyTheBuildingAndTheGroundUnderItCount)
{
    const PointF foot(100.f, 200.f);
    const auto isOn = [&foot](const float dx, const float dy) {
        return hover::isOnBuilding(foot + PointF(dx, dy), foot, BuildingQuality::Hut, 64.f, false);
    };
    BOOST_TEST(isOn(0.f, 0.f));
    BOOST_TEST(isOn(-31.f, 0.f));
    BOOST_TEST(isOn(0.f, 15.f));
    BOOST_TEST(isOn(20.f, -39.f));
    // (on the plate, but the next node beside and the one in front of the building)
    BOOST_TEST(!isOn(-56.f, 0.f));
    BOOST_TEST(!isOn(0.f, 28.f));
    BOOST_TEST(!isOn(0.f, -41.f));
}

BOOST_AUTO_TEST_CASE(ThePulseStartsAfterTheRestAndRunsRoundWithTheLoopOfTheCatapults)
{
    const graphicsMod::farView::reachPulse::Params params{1.f, 4.f};
    BOOST_TEST(!hover::getPhase(0., 500, params).has_value());
    BOOST_TEST(!hover::getPhase(0.499, 500, params).has_value());
    BOOST_TEST(hover::getPhase(0.5, 500, params).value() == 0.f);
    BOOST_TEST(hover::getPhase(2.5, 500, params).value() == 0.5f);
    BOOST_TEST(hover::getPhase(5.5, 500, params).value() == 0.25f);
    // Without a wait at once
    BOOST_TEST(hover::getPhase(0., 0, params).value() == 0.f);
}

BOOST_AUTO_TEST_CASE(ThePulseEndsAtTheLineOfTheReachAndHasNoRimOfItsOwn)
{
    const graphicsMod::farView::reachPulse::Params params{1.f, 4.f};
    const graphicsMod::farView::Spot spot = hover::getPulseSpot(params, PointF(300.f, 200.f), 6, 0.25f);
    BOOST_TEST((spot.kind == graphicsMod::farView::SpotKind::PulseFront));
    BOOST_TEST(spot.x == 300.f);
    BOOST_TEST(spot.y == 200.f);
    BOOST_TEST(spot.radius == 6.f);
    BOOST_TEST(spot.strength == graphicsMod::farView::reachPulse::packStrengthAndPhase(1.f, 0.25f));
}

BOOST_AUTO_TEST_CASE(TheWaitIsHalfASecondAndTheF6PageOfTheWorkshopsSetsIt)
{
    BOOST_TEST(hover::getRestMs() == 500u);
    // Its own brightness, whatever the pulse of the catapults, and their loop
    BOOST_TEST(hover::getPulseParams().strength == 1.f);
    BOOST_TEST(hover::getPulseParams().loopSeconds == graphicsMod::farView::reachPulse::getParams().loopSeconds);
    reg::set(reg::Key::far_view_military_pulse_percent, 15);
    BOOST_TEST(hover::getPulseParams().strength == 1.f);
    reg::set(reg::Key::far_view_military_pulse_percent,
             reg::entry(reg::Key::far_view_military_pulse_percent).defaultValue);
    reg::set(reg::Key::far_view_workshop_reach_rest_ms, 800);
    BOOST_TEST(hover::getRestMs() == 800u);
    reg::set(reg::Key::far_view_workshop_reach_rest_ms,
             reg::entry(reg::Key::far_view_workshop_reach_rest_ms).defaultValue);
}

BOOST_AUTO_TEST_SUITE_END()
