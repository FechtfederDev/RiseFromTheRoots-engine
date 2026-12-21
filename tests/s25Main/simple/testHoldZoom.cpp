// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "driver/KeyEvent.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/zoom/HoldZoom.h"
#include "graphicsMod/zoom/SmoothZoom.h"
#include "gameData/GuiConsts.h"
#include <boost/test/unit_test.hpp>
#include <array>
#include <cmath>

namespace hz = graphicsMod::holdZoom;
namespace sz = graphicsMod::smoothZoom;
namespace reg = graphicsMod::reg;

namespace {
constexpr std::array KEYS = {reg::Key::hold_zoom,        reg::Key::hold_zoom_speed,     reg::Key::smooth_zoom,
                             reg::Key::smooth_zoom_step, reg::Key::smooth_zoom_speedup, reg::Key::smooth_zoom_glide,
                             reg::Key::smooth_zoom_near, reg::Key::smooth_zoom_ease};
/// All switches of the zoom at their defaults before and after each test
struct Defaults
{
    Defaults() { reset(); }
    ~Defaults() { reset(); }
    static void reset()
    {
        for(const reg::Key key : KEYS)
            reg::set(key, reg::entry(key).defaultValue);
    }
};

const float MIN_ZOOM = ZOOM_FACTORS.front();
const float MAX_ZOOM = ZOOM_FACTORS.back();
/// Wide limits for the tests that must not be clamped
constexpr float WIDE_MIN = 0.001f;
constexpr float WIDE_MAX = 1000.f;

/// Zoom after a press of the key in direction zoomIn from startZoom and holding it for heldS seconds at fps frames per
/// second
float holdFor(double heldS, unsigned fps, bool zoomIn = true, float startZoom = 1.f)
{
    hz::ZoomKey key;
    float zoom = key.press(startZoom, zoomIn, sz::getParams(), WIDE_MIN, WIDE_MAX);
    const auto numFrames = static_cast<unsigned>(std::lround(heldS * fps));
    for(unsigned i = 0; i < numFrames; i++)
        zoom = *key.hold(zoom, 1. / fps, hz::getParams(), WIDE_MIN, WIDE_MAX);
    return zoom;
}

/// Speed of the steady zoom after heldS seconds, in the logarithm of the zoom per second
double getSpeed(double heldS, const hz::Params& params)
{
    constexpr double dtS = 1e-4;
    return (hz::getHeldDistance(heldS + dtS, params) - hz::getHeldDistance(heldS, params)) / dtS;
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(HoldZoomSuite, Defaults)

BOOST_AUTO_TEST_CASE(OffByDefault)
{
    BOOST_TEST(reg::entry(reg::Key::hold_zoom).defaultValue == 0);
    const KeyEvent pageUp(KeyType::PageUp);
    BOOST_TEST(!hz::isActive());
    BOOST_TEST(!hz::onKeyDown(pageUp, 1.f, MIN_ZOOM, MAX_ZOOM));
    BOOST_TEST(!hz::getHeldTarget(1.f, MIN_ZOOM, MAX_ZOOM));
    BOOST_TEST(!hz::onKeyUp(pageUp));
    // Without the new look shown (no package in the tests) the switch alone does not change the original either
    reg::set(reg::Key::hold_zoom, 1);
    BOOST_TEST(!hz::isActive());
    BOOST_TEST(!hz::onKeyDown(pageUp, 1.f, MIN_ZOOM, MAX_ZOOM));
    BOOST_TEST(!hz::getHeldTarget(1.f, MIN_ZOOM, MAX_ZOOM));
    BOOST_TEST(!hz::onKeyUp(pageUp));
}

BOOST_AUTO_TEST_CASE(StagesAreFasterAndClamped)
{
    for(unsigned level = 0; level < hz::MAX_SPEED_LEVEL; level++)
        BOOST_TEST(hz::getParams(level).fastSpeed < hz::getParams(level + 1).fastSpeed);
    for(unsigned level = 0; level <= hz::MAX_SPEED_LEVEL; level++)
        BOOST_TEST(hz::getParams(level).slowSpeed < hz::getParams(level).fastSpeed);
    BOOST_TEST(hz::getParams(hz::MAX_SPEED_LEVEL + 5).fastSpeed == hz::getParams(hz::MAX_SPEED_LEVEL).fastSpeed);
    const auto defaultLevel = static_cast<unsigned>(reg::entry(reg::Key::hold_zoom_speed).defaultValue);
    BOOST_TEST(hz::getParams().fastSpeed == hz::getParams(defaultLevel).fastSpeed);
}

BOOST_AUTO_TEST_CASE(SteadyZoomStartsAfterTheDelaySlowlyAndGetsFaster)
{
    const hz::Params params = hz::getParams();
    BOOST_TEST(hz::getHeldDistance(0., params) == 0.);
    BOOST_TEST(hz::getHeldDistance(hz::HOLD_DELAY_S, params) == 0.);
    BOOST_TEST(getSpeed(hz::HOLD_DELAY_S, params) == params.slowSpeed, boost::test_tools::tolerance(0.01));
    double lastWay = 0.;
    double lastSpeed = 0.;
    for(double heldS = hz::HOLD_DELAY_S + 0.05; heldS < 3.; heldS += 0.05)
    {
        const double way = hz::getHeldDistance(heldS, params);
        const double speed = getSpeed(heldS, params);
        BOOST_TEST(way > lastWay);
        BOOST_TEST(speed >= lastSpeed - 1e-6);
        lastWay = way;
        lastSpeed = speed;
    }
    // After the ramp the speed stays fast
    BOOST_TEST(getSpeed(hz::HOLD_DELAY_S + hz::RAMP_S + 0.1, params) == params.fastSpeed,
               boost::test_tools::tolerance(1e-3));
    BOOST_TEST(getSpeed(5., params) == params.fastSpeed, boost::test_tools::tolerance(1e-3));
}

BOOST_AUTO_TEST_CASE(HoldIsTheSameAtEveryFrameRate)
{
    for(const bool zoomIn : {true, false})
    {
        const float at60 = holdFor(2., 60, zoomIn);
        BOOST_TEST(at60 != 1.f);
        BOOST_TEST(holdFor(2., 30, zoomIn) == at60, boost::test_tools::tolerance(1e-4f));
        BOOST_TEST(holdFor(2., 144, zoomIn) == at60, boost::test_tools::tolerance(1e-4f));
    }
}

BOOST_AUTO_TEST_CASE(HoldIsTheSameWithUnevenFrames)
{
    // Frames of 1/48 and 1/144 seconds by turns, 2 seconds in all: the zoom is where it is at an even 60 frames
    for(const bool zoomIn : {true, false})
    {
        hz::ZoomKey key;
        float zoom = key.press(1.f, zoomIn, sz::getParams(), WIDE_MIN, WIDE_MAX);
        for(unsigned i = 0; i < 72; i++)
        {
            zoom = *key.hold(zoom, 1. / 48, hz::getParams(), WIDE_MIN, WIDE_MAX);
            zoom = *key.hold(zoom, 1. / 144, hz::getParams(), WIDE_MIN, WIDE_MAX);
        }
        BOOST_TEST(zoom == holdFor(2., 60, zoomIn), boost::test_tools::tolerance(1e-4f));
    }
}

BOOST_AUTO_TEST_CASE(TapIsASingleTickOfTheWheel)
{
    for(const float start : {0.6f, 1.f, 1.1f, 2.2f})
    {
        for(const bool zoomIn : {true, false})
        {
            sz::WheelMomentum wheel;
            const float wheelTarget = wheel.tick(start, zoomIn, 0., sz::getParams(), MIN_ZOOM, MAX_ZOOM);
            hz::ZoomKey key;
            const float keyTarget = key.press(start, zoomIn, sz::getParams(), MIN_ZOOM, MAX_ZOOM);
            BOOST_TEST(keyTarget == wheelTarget);
            BOOST_TEST(keyTarget != start);
            // Held shorter than the delay: only the step of the press
            BOOST_TEST(*key.hold(keyTarget, hz::HOLD_DELAY_S * 0.9, hz::getParams(), MIN_ZOOM, MAX_ZOOM) == keyTarget);
            key.release(zoomIn);
            BOOST_TEST(!key.isHeld());
            BOOST_TEST(!key.hold(keyTarget, 1., hz::getParams(), MIN_ZOOM, MAX_ZOOM));
        }
    }
}

BOOST_AUTO_TEST_CASE(RepeatChangesNothingOtherDirectionStartsAgain)
{
    hz::ZoomKey key;
    const float first = key.press(1.f, true, sz::getParams(), WIDE_MIN, WIDE_MAX);
    const float held = *key.hold(first, 1., hz::getParams(), WIDE_MIN, WIDE_MAX);
    BOOST_TEST(held > first);
    // The repeat of the keyboard sends the press again
    BOOST_TEST(key.press(held, true, sz::getParams(), WIDE_MIN, WIDE_MAX) == held);
    // The release of the other key keeps this one held
    key.release(false);
    BOOST_TEST(key.isHeld());
    // The other key: a new tick out, then its own delay
    const float out = key.press(held, false, sz::getParams(), WIDE_MIN, WIDE_MAX);
    BOOST_TEST(out < held);
    BOOST_TEST(*key.hold(out, hz::HOLD_DELAY_S * 0.9, hz::getParams(), WIDE_MIN, WIDE_MAX) == out);
    BOOST_TEST(*key.hold(out, 0.5, hz::getParams(), WIDE_MIN, WIDE_MAX) < out);
    // The release of the first key now ends nothing
    key.release(true);
    BOOST_TEST(key.isHeld());
    key.release(false);
    BOOST_TEST(!key.isHeld());
}

BOOST_AUTO_TEST_CASE(ZoomStaysInTheRange)
{
    for(const bool zoomIn : {true, false})
    {
        const float limit = zoomIn ? MAX_ZOOM : MIN_ZOOM;
        hz::ZoomKey key;
        float zoom = key.press(1.f, zoomIn, sz::getParams(), MIN_ZOOM, MAX_ZOOM);
        for(unsigned i = 0; i < 600; i++)
        {
            zoom = *key.hold(zoom, 1. / 60, hz::getParams(), MIN_ZOOM, MAX_ZOOM);
            BOOST_TEST_REQUIRE(zoom >= MIN_ZOOM);
            BOOST_TEST_REQUIRE(zoom <= MAX_ZOOM);
        }
        BOOST_TEST(zoom == limit);
        key.reset();
        BOOST_TEST(key.press(limit, zoomIn, sz::getParams(), MIN_ZOOM, MAX_ZOOM) == limit);
    }
}

BOOST_AUTO_TEST_SUITE_END()
