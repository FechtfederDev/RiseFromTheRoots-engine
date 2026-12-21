// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/Register.h"
#include "graphicsMod/zoom/WheelSteps.h"
#include "gameData/GuiConsts.h"
#include <boost/test/unit_test.hpp>

namespace ws = graphicsMod::wheelSteps;
namespace reg = graphicsMod::reg;

namespace {
/// The switch on for a test, back at its default afterwards
struct SwitchOn
{
    explicit SwitchOn(int value = 1) { reg::set(reg::Key::wheel_zoom_steps, value); }
    ~SwitchOn()
    {
        for(const reg::Key key : {reg::Key::wheel_zoom_steps, reg::Key::wheel_zoom_steps_gap_ms})
            reg::set(key, reg::entry(key).defaultValue);
    }
};
} // namespace

BOOST_AUTO_TEST_SUITE(WheelSteps)

BOOST_AUTO_TEST_CASE(IsOffByDefault)
{
    BOOST_TEST(reg::entry(reg::Key::wheel_zoom_steps).defaultValue == 0);
    BOOST_TEST(!ws::getWheelTarget(1.f, true, ZOOM_FACTORS, 1000));
}

BOOST_AUTO_TEST_CASE(NextLevelGoesToTheNeighbour)
{
    BOOST_TEST(ws::getNextLevel(ZOOM_FACTORS.data(), ZOOM_FACTORS.size(), 1.f, true) == 1.25f);
    BOOST_TEST(ws::getNextLevel(ZOOM_FACTORS.data(), ZOOM_FACTORS.size(), 1.f, false) == 0.75f);
    // Between levels (the original wheel leaves the zoom there): the level in the direction
    BOOST_TEST(ws::getNextLevel(ZOOM_FACTORS.data(), ZOOM_FACTORS.size(), 1.09f, true) == 1.25f);
    BOOST_TEST(ws::getNextLevel(ZOOM_FACTORS.data(), ZOOM_FACTORS.size(), 1.09f, false) == 1.f);
    // A tick in and a tick out end where they began
    const float in = ws::getNextLevel(ZOOM_FACTORS.data(), ZOOM_FACTORS.size(), 1.5f, true);
    BOOST_TEST(ws::getNextLevel(ZOOM_FACTORS.data(), ZOOM_FACTORS.size(), in, false) == 1.5f);
}

BOOST_AUTO_TEST_CASE(NextLevelStopsAtTheEnds)
{
    BOOST_TEST(ws::getNextLevel(ZOOM_FACTORS.data(), ZOOM_FACTORS.size(), ZOOM_FACTORS.back(), true)
               == ZOOM_FACTORS.back());
    BOOST_TEST(ws::getNextLevel(ZOOM_FACTORS.data(), ZOOM_FACTORS.size(), ZOOM_FACTORS.front(), false)
               == ZOOM_FACTORS.front());
}

BOOST_AUTO_TEST_CASE(TicksOfOneFrameCountOnce)
{
    const SwitchOn on;
    // Three events of one fast turn read together: one level
    float target = 1.f;
    for(const unsigned timeMs : {1000u, 1004u, 1009u})
        target = *ws::getWheelTarget(target, true, ZOOM_FACTORS, timeMs);
    BOOST_TEST(target == 1.25f);
    // The next tick of its own, or one in the other direction, counts
    target = *ws::getWheelTarget(target, true, ZOOM_FACTORS, 1060);
    BOOST_TEST(target == 1.5f);
    target = *ws::getWheelTarget(target, false, ZOOM_FACTORS, 1064);
    BOOST_TEST(target == 1.25f);
}

BOOST_AUTO_TEST_CASE(GapComesFromTheSetting)
{
    const SwitchOn on;
    reg::set(reg::Key::wheel_zoom_steps_gap_ms, 0);
    // Without a gap every event is a tick of its own
    float target = 1.f;
    for(const unsigned timeMs : {2000u, 2001u, 2002u})
        target = *ws::getWheelTarget(target, true, ZOOM_FACTORS, timeMs);
    BOOST_TEST(target == 2.f);
}

BOOST_AUTO_TEST_SUITE_END()
