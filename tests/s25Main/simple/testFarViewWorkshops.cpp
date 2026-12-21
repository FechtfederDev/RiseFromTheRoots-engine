// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewWorkshops.h"
#include <boost/test/unit_test.hpp>
#include <cmath>

namespace workshops = graphicsMod::farView::workshops;
namespace reg = graphicsMod::reg;

BOOST_AUTO_TEST_SUITE(FarViewWorkshopsSuite)

namespace {
constexpr unsigned FULL = 100;
constexpr unsigned HALF = 50;
constexpr float TOLERANCE = 1e-5f;
} // namespace

BOOST_AUTO_TEST_CASE(ThePulseIsFaintAndTakesFourSecondsAtFullProductivity)
{
    const workshops::PulseParams params = workshops::getPulseParams();
    BOOST_TEST(params.share == 0.31f, boost::test_tools::tolerance(TOLERANCE));
    BOOST_TEST(params.periodS == 4.f);
    reg::set(reg::Key::far_view_workshop_pulse_percent, 0);
    BOOST_TEST(workshops::getPulseParams().share == 0.f);
    reg::set(reg::Key::far_view_workshop_pulse_percent,
             reg::entry(reg::Key::far_view_workshop_pulse_percent).defaultValue);
}

BOOST_AUTO_TEST_CASE(AWorkshopPulsesTheSlowerTheLessItWorks)
{
    const workshops::PulseParams params{0.2f, 2.f};
    BOOST_TEST(workshops::getPeriod(params, FULL) == 2.);
    BOOST_TEST(workshops::getPeriod(params, HALF) == 4., boost::test_tools::tolerance(1e-9));
    // More than full counts as full, a standing one pulses as slowly as one working a tenth
    BOOST_TEST(workshops::getPeriod(params, 250) == 2.);
    BOOST_TEST(workshops::getPeriod(params, 0) == 20., boost::test_tools::tolerance(1e-9));
    BOOST_TEST(workshops::getPeriod(params, 10) == workshops::getPeriod(params, 0));
}

BOOST_AUTO_TEST_CASE(ThePulseRisesToTheProductivityAndFallsAgain)
{
    BOOST_TEST(workshops::getLevel(0., FULL) == 0.f, boost::test_tools::tolerance(TOLERANCE));
    BOOST_TEST(workshops::getLevel(0.5, FULL) == 1.f, boost::test_tools::tolerance(TOLERANCE));
    BOOST_TEST(workshops::getLevel(0.5, HALF) == 0.5f, boost::test_tools::tolerance(TOLERANCE));
    BOOST_TEST(workshops::getLevel(0.25, FULL) == 0.5f, boost::test_tools::tolerance(TOLERANCE));
    BOOST_TEST(workshops::getLevel(0.25, FULL) == workshops::getLevel(0.75, FULL),
               boost::test_tools::tolerance(TOLERANCE));
    // A standing workshop does not pulse at all
    for(const double phase : {0., 0.3, 0.5, 0.9})
        BOOST_TEST(workshops::getLevel(phase, 0) == 0.f);
    BOOST_TEST(workshops::getLevel(0.5, 250) == 1.f, boost::test_tools::tolerance(TOLERANCE));
}

BOOST_AUTO_TEST_CASE(APulseRunsOnWithoutAJumpWhenTheProductivityChanges)
{
    workshops::PulseClock clock;
    const double start = clock.getPhase(7, 2., 10.);
    BOOST_TEST(start >= 0.);
    BOOST_TEST(start < 1.);
    // Neighbours do not start in step
    BOOST_TEST(clock.getPhase(8, 2., 10.) != start);
    // Asked again at the same time (a second pass of the same frame): the same phase
    BOOST_TEST(clock.getPhase(7, 2., 10.) == start);
    const double quarter = clock.getPhase(7, 2., 10.5);
    BOOST_TEST(quarter == std::fmod(start + 0.25, 1.), boost::test_tools::tolerance(1e-9));
    // Half the productivity: half the speed from where it is now
    const double slower = clock.getPhase(7, 4., 11.);
    BOOST_TEST(slower == std::fmod(quarter + 0.125, 1.), boost::test_tools::tolerance(1e-9));
    // A long step (the game loaded) or the time running back moves nothing
    BOOST_TEST(clock.getPhase(7, 4., 30.) == slower);
    BOOST_TEST(clock.getPhase(7, 4., 20.) == slower);
}

BOOST_AUTO_TEST_CASE(TheClockForgetsTheWorkshopsNoLongerDrawn)
{
    workshops::PulseClock clock;
    clock.getPhase(1, 2., 10.);
    clock.getPhase(2, 2., 11.5);
    BOOST_TEST(clock.size() == 2u);
    clock.forget(11.9);
    BOOST_TEST(clock.size() == 2u);
    clock.forget(12.5);
    BOOST_TEST(clock.size() == 1u);
    // Back again it starts at the phase of its id
    workshops::PulseClock fresh;
    BOOST_TEST(clock.getPhase(1, 2., 12.5) == fresh.getPhase(1, 2., 0.));
}

BOOST_AUTO_TEST_SUITE_END()
