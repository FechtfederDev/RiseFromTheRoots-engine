// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewReachHover.h"
#include "graphicsMod/farview/FarViewWorkshops.h"
#include "graphicsMod/ui/UiRadiusPreview.h"
#include <boost/test/unit_test.hpp>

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
    graphicsMod::farView::workshops::Rest rest;
    BOOST_TEST(rest.update(0, 1.) == 0.);
    BOOST_TEST(rest.update(7, 2.) == 0.);
    BOOST_TEST(rest.update(7, 2.25) == 0.25);
    BOOST_TEST(rest.update(7, 3.) == 1.);
    // Onto another workshop, off the workshops and back: the rest starts anew each time
    BOOST_TEST(rest.update(9, 3.5) == 0.);
    BOOST_TEST(rest.update(9, 4.) == 0.5);
    BOOST_TEST(rest.update(0, 4.5) == 0.);
    BOOST_TEST(rest.update(9, 5.) == 0.);
    BOOST_TEST(rest.update(9, 5.5) == 0.5);
    // A time that runs back (a new game) gives no rest from before it
    BOOST_TEST(rest.update(9, 1.) == 0.);
    BOOST_TEST(rest.update(9, 1.5) == 0.5);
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
