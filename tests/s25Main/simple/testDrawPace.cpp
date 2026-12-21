// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/Register.h"
#include "graphicsMod/frame/DrawPace.h"
#include <boost/test/unit_test.hpp>

namespace pace = graphicsMod::drawPace;
namespace reg = graphicsMod::reg;
using namespace std::chrono_literals;

namespace {
/// The player used the window on a display of 60 Hz just now
WindowState activeWindow()
{
    WindowState window;
    window.refreshRate = 60;
    return window;
}

pace::Limits allLimits()
{
    pace::Limits limits;
    limits.maxFps = 60;
    limits.backgroundFps = 20;
    limits.idleFps = 30;
    limits.idleAfter = 3s;
    return limits;
}

/// Frames drawn in a second of attempts every stepTime
unsigned countFrames(const unsigned fps, const pace::Clock::duration stepTime)
{
    pace::Schedule schedule;
    auto now = pace::Clock::time_point(1h);
    const auto end = now + 1s;
    unsigned numFrames = 0;
    for(; now < end; now += stepTime)
    {
        if(schedule.getWait(now, fps) > pace::Clock::duration::zero())
            continue;
        schedule.onFrame(now, fps);
        ++numFrames;
    }
    return numFrames;
}
} // namespace

BOOST_AUTO_TEST_SUITE(DrawPaceSuite)

BOOST_AUTO_TEST_CASE(FrameRateDividesTheRefreshRateOfTheDisplay)
{
    BOOST_TEST(pace::fitToDisplay(60, 144) == 72u);
    BOOST_TEST(pace::fitToDisplay(60, 120) == 60u);
    BOOST_TEST(pace::fitToDisplay(60, 165) == 55u);
    BOOST_TEST(pace::fitToDisplay(60, 240) == 60u);
    BOOST_TEST(pace::fitToDisplay(30, 144) == 28u);
    // No even pace near 60
    BOOST_TEST(pace::fitToDisplay(60, 90) == 60u);
    BOOST_TEST(pace::fitToDisplay(60, 100) == 60u);
    BOOST_TEST(pace::fitToDisplay(60, 0) == 60u);
    BOOST_TEST(pace::fitToDisplay(0, 144) == 0u);
}

BOOST_AUTO_TEST_CASE(DisplayNearTheLimitKeepsItsOwnPace)
{
    for(const unsigned refreshRate : {50u, 59u, 60u, 75u})
        BOOST_TEST(pace::fitToDisplay(60, refreshRate) > refreshRate);
}

BOOST_AUTO_TEST_CASE(FewerFramesOnlyWhereTheyAreNotSeen)
{
    const pace::Limits limits = allLimits();
    WindowState window = activeWindow();
    BOOST_TEST(pace::getTargetFps(window, limits) > 60u);
    window.timeSinceInput = limits.idleAfter - 1ms;
    BOOST_TEST(pace::getTargetFps(window, limits) > 60u);
    window.timeSinceInput = limits.idleAfter;
    BOOST_TEST(pace::getTargetFps(window, limits) == 30u);
    window.isInBackground = true;
    BOOST_TEST(pace::getTargetFps(window, limits) == 20u);
    window.isHidden = true;
    BOOST_TEST(pace::getTargetFps(window, limits) == pace::HIDDEN_FPS);
    // Without limits the display alone sets the pace
    window.isHidden = false;
    BOOST_TEST(pace::getTargetFps(window, pace::Limits()) == 0u);
}

BOOST_AUTO_TEST_CASE(FramesAreSpacedEvenly)
{
    // Attempts every 7 ms never hit the times of the frames, the rate holds nevertheless
    BOOST_TEST(countFrames(30, 7ms) == 30u);
    BOOST_TEST(countFrames(60, 7ms) == 60u);
    // Every attempt without limit and while the game cannot keep up
    BOOST_TEST(countFrames(0, 10ms) == 100u);
    BOOST_TEST(countFrames(60, 50ms) == 20u);
}

BOOST_AUTO_TEST_CASE(ShorterPeriodIsDueAtOnce)
{
    pace::Schedule schedule;
    const auto start = pace::Clock::time_point(1h);
    schedule.onFrame(start, 5);
    const auto now = start + 20ms;
    BOOST_TEST((schedule.getWait(now, 5) > 0ms));
    BOOST_TEST((schedule.getWait(now, 60) <= 0ms));
}

BOOST_AUTO_TEST_CASE(SwitchedOffEveryFrameIsDue)
{
    WindowState window = activeWindow();
    window.isHidden = true;
    reg::set(reg::Key::power_saving, 0);
    BOOST_TEST(pace::isFrameDue(window, true));
    BOOST_TEST(pace::isFrameDue(window, true));
    reg::set(reg::Key::power_saving, 1);
    pace::isFrameDue(window, true);
    BOOST_TEST(!pace::isFrameDue(window, true));
    reg::set(reg::Key::power_saving, reg::entry(reg::Key::power_saving).defaultValue);
}

BOOST_AUTO_TEST_SUITE_END()
