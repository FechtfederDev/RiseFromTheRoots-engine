// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/ShipWake.h"
#include "graphicsMod/frame/FrameContext.h"
#include <boost/test/unit_test.hpp>
#include <array>

using namespace graphicsMod;

BOOST_AUTO_TEST_SUITE(ShipWakeSuite)

namespace {
struct Reset
{
    Reset() { shipWake::clear(); }
    ~Reset()
    {
        shipWake::setLevel(0);
        shipWake::clear();
    }
};
} // namespace

// Off: nothing is recorded, no points for the shader
BOOST_FIXTURE_TEST_CASE(OffRecordsNothing, Reset)
{
    shipWake::setLevel(0);
    BOOST_TEST(shipWake::getLevel() == 0u);
    shipWake::observeShip(1, PointF(100.f, 100.f), true, PointF(1.f, 0.f), 1.);
    std::array<float, 4 * shipWake::MAX_POINTS> pts{};
    BOOST_TEST(shipWake::getPoints(pts, PointF(1000.f, 1000.f), 1.f, 1.) == 0u);
}

// A sailing ship leaves a trail from its bow backwards: the bow starts it (distance 0), the distance grows along it,
// the age grows with it; at anchor the wake runs out
BOOST_FIXTURE_TEST_CASE(SailingShipLeavesTrailThatRunsOut, Reset)
{
    shipWake::setLevel(1);
    for(unsigned i = 0; i <= 10; i++)
    {
        const double t = i * 1.;
        shipWake::observeShip(7, PointF(100.f + 10.f * i, 200.f), true, PointF(1.f, 0.f), t);
    }
    std::array<float, 4 * shipWake::MAX_POINTS> pts{};
    const unsigned n = shipWake::getPoints(pts, PointF(1000.f, 1000.f), 1.f, 10.);
    BOOST_TEST_REQUIRE(n >= 3u);
    BOOST_TEST(n <= shipWake::POINTS_PER_SHIP);
    // Bow ahead of the ship along its course
    BOOST_TEST(pts[0] == 200.f + shipWake::BOW_PX);
    BOOST_TEST(pts[1] == 200.f);
    BOOST_TEST(pts[2] == 0.f);
    BOOST_TEST(pts[3] == 0.f);
    for(unsigned i = 1; i + 1 < n; i++)
    {
        BOOST_TEST(pts[4 * (i + 1) + 2] > pts[4 * i + 2]);
        BOOST_TEST(pts[4 * (i + 1) + 3] >= pts[4 * i + 3]);
    }
    // At anchor: no new points, the wake ages faster and has run out within STOP_FADE_S, not after LIFE_S
    const float bowAge = pts[3];
    shipWake::observeShip(7, PointF(200.f, 200.f), false, PointF(1.f, 0.f), 11.);
    BOOST_TEST_REQUIRE(shipWake::getPoints(pts, PointF(1000.f, 1000.f), 1.f, 11.) > 0u);
    BOOST_TEST(pts[3] > bowAge + 1.f);
    const double gone = 10. + shipWake::STOP_GRACE_S + shipWake::STOP_FADE_S;
    shipWake::observeShip(7, PointF(200.f, 200.f), false, PointF(1.f, 0.f), gone);
    BOOST_TEST(shipWake::getPoints(pts, PointF(1000.f, 1000.f), 1.f, gone) == 0u);
}

// A ship no longer drawn (out of view) leaves no V standing on the water: its wake runs out as fast as at anchor
BOOST_FIXTURE_TEST_CASE(WakeOfShipOutOfViewRunsOut, Reset)
{
    shipWake::setLevel(1);
    for(unsigned i = 0; i <= 4; i++)
        shipWake::observeShip(2, PointF(100.f + 10.f * i, 200.f), true, PointF(1.f, 0.f), i * 1.);
    std::array<float, 4 * shipWake::MAX_POINTS> pts{};
    const double lastSailed = 4.;
    BOOST_TEST(shipWake::getPoints(pts, PointF(1000.f, 1000.f), 1.f, lastSailed + shipWake::STOP_GRACE_S) > 0u);
    const double gone = lastSailed + shipWake::STOP_GRACE_S + shipWake::STOP_FADE_S;
    BOOST_TEST(shipWake::getPoints(pts, PointF(1000.f, 1000.f), 1.f, gone) == 0u);
}

// Sailing on after the wake ran out starts a new trail instead of joining the old one where it stopped
BOOST_FIXTURE_TEST_CASE(SailingOnStartsNewTrail, Reset)
{
    shipWake::setLevel(1);
    for(unsigned i = 0; i <= 4; i++)
        shipWake::observeShip(5, PointF(100.f + 10.f * i, 200.f), true, PointF(1.f, 0.f), i * 2.);
    const double later = 8. + shipWake::STOP_GRACE_S + shipWake::STOP_FADE_S + 1.;
    shipWake::observeShip(5, PointF(150.f, 200.f), true, PointF(1.f, 0.f), later);
    std::array<float, 4 * shipWake::MAX_POINTS> pts{};
    // Only the bow and the ship at the new position, nothing of the old trail
    BOOST_TEST_REQUIRE(shipWake::getPoints(pts, PointF(1000.f, 1000.f), 1.f, later) == 2u);
    BOOST_TEST(pts[0] == 150.f + shipWake::BOW_PX);
    BOOST_TEST(pts[4] == 150.f);
    BOOST_TEST(pts[7] == 0.f);
}

// Positions wrap into the map, the distance along the trail is measured across the seam
BOOST_FIXTURE_TEST_CASE(TrailWrapsWithTheMap, Reset)
{
    shipWake::setLevel(1);
    shipWake::observeShip(3, PointF(990.f, 50.f), true, PointF(1.f, 0.f), 0.);
    shipWake::observeShip(3, PointF(1010.f, 50.f), true, PointF(1.f, 0.f), shipWake::TRAIL_STEP_S);
    std::array<float, 4 * shipWake::MAX_POINTS> pts{};
    const unsigned n = shipWake::getPoints(pts, PointF(1000.f, 1000.f), 1.f, shipWake::TRAIL_STEP_S);
    BOOST_TEST_REQUIRE(n == 3u);
    BOOST_TEST(pts[4] == 10.f);
    BOOST_TEST(pts[8] == 990.f);
    BOOST_TEST(pts[10] == shipWake::BOW_PX + 20.f, boost::test_tools::tolerance(1e-3f));
}

// At a high frame rate a ship stays on one (whole) pixel for a few frames: the point stored then and the ship a frame
// later lie on the same spot. No segment of length 0 goes to the shader (it has no direction, the wake would cover the
// whole screen)
BOOST_FIXTURE_TEST_CASE(NoSegmentWithoutLength, Reset)
{
    shipWake::setLevel(1);
    // (a diagonal course; stored at 0, the head moves on, stored again at 2, a frame later still on that pixel)
    const PointF course(0.7071f, 0.7071f);
    shipWake::observeShip(3, PointF(100.f, 100.f), true, course, 0.);
    shipWake::observeShip(3, PointF(110.f, 110.f), true, course, 1.);
    shipWake::observeShip(3, PointF(120.f, 120.f), true, course, 2.);
    shipWake::observeShip(3, PointF(120.f, 120.f), true, course, 2.004);
    std::array<float, 4 * shipWake::MAX_POINTS> pts{};
    const unsigned n = shipWake::getPoints(pts, PointF(1000.f, 1000.f), graphicsMod::frame::GROUND_Y_SCALE, 2.004);
    // Bow, the ship, the point stored at 0 (not the one at 2 on the ship's pixel)
    BOOST_TEST_REQUIRE(n == 3u);
    for(unsigned i = 0; i + 1 < n; i++)
    {
        const float dx = pts[4 * (i + 1)] - pts[4 * i];
        const float dy = pts[4 * (i + 1) + 1] - pts[4 * i + 1];
        BOOST_TEST(dx * dx + dy * dy >= shipWake::MIN_SEGMENT_PX * shipWake::MIN_SEGMENT_PX);
    }
    BOOST_TEST(pts[4 * 2 + 3] == 2.004f);
}

// A ship sailing out of the view keeps its trail: it is not handed to the shader while far outside,
// and scrolling to the ship shows the whole wake at once, with the points from the time it was out of the view
BOOST_FIXTURE_TEST_CASE(ShipOutOfViewKeepsItsTrail, Reset)
{
    shipWake::setLevel(1);
    const PointF period(10000.f, 10000.f);
    std::array<float, 4 * shipWake::MAX_POINTS> pts{};
    // (the view far away from the ship)
    shipWake::setView(PointF(5000.f, 5000.f), PointF(1000.f, 600.f));
    for(unsigned i = 0; i <= 20; i++)
    {
        const double t = i * 0.5;
        shipWake::observeShip(4, PointF(100.f + 5.f * i, 200.f), true, PointF(1.f, 0.f), t);
        BOOST_TEST(shipWake::getPoints(pts, period, 1.f, t) == 0u);
    }
    // Scrolled to the ship: the bow, the ship and the points of the 10 seconds out of the view
    shipWake::setView(PointF(0.f, 0.f), PointF(1000.f, 600.f));
    const unsigned n = shipWake::getPoints(pts, period, 1.f, 10.);
    // (stored at 0, 2, ..., 8 s; the one at 10 s is the ship itself)
    BOOST_TEST_REQUIRE(n == 7u);
    BOOST_TEST(pts[0] == 200.f + shipWake::BOW_PX);
    BOOST_TEST(pts[3] == 0.f);
    BOOST_TEST(pts[4 * (n - 1)] == 100.f);
    BOOST_TEST(pts[4 * (n - 1) + 3] == 10.f);
    // A trail just outside the view still reaches into it with its wake, one farther away does not
    shipWake::setView(PointF(200.f + shipWake::VIEW_MARGIN_PX - 1.f, 0.f), PointF(1000.f, 600.f));
    BOOST_TEST(shipWake::getPoints(pts, period, 1.f, 10.) == n);
    shipWake::setView(PointF(200.f + shipWake::VIEW_MARGIN_PX + 1.f, 0.f), PointF(1000.f, 600.f));
    BOOST_TEST(shipWake::getPoints(pts, period, 1.f, 10.) == 0u);
}

// The view and the trail meet across the seam of the map
BOOST_FIXTURE_TEST_CASE(ViewAcrossTheSeam, Reset)
{
    shipWake::setLevel(1);
    shipWake::observeShip(6, PointF(-20.f, 50.f), true, PointF(1.f, 0.f), 0.);
    shipWake::observeShip(6, PointF(10.f, 50.f), true, PointF(1.f, 0.f), shipWake::TRAIL_STEP_S);
    std::array<float, 4 * shipWake::MAX_POINTS> pts{};
    // (the view left of the seam, the ship right of it)
    shipWake::setView(PointF(820.f, 0.f), PointF(150.f, 200.f));
    BOOST_TEST(shipWake::getPoints(pts, PointF(1000.f, 1000.f), 1.f, shipWake::TRAIL_STEP_S) == 3u);
    shipWake::setView(PointF(400.f, 0.f), PointF(200.f, 200.f));
    BOOST_TEST(shipWake::getPoints(pts, PointF(1000.f, 1000.f), 1.f, shipWake::TRAIL_STEP_S) == 0u);
}

// The ships in the view go first: more ships with a wake than the shader takes, the ones out of the view are left out
BOOST_FIXTURE_TEST_CASE(ShipsInViewFirst, Reset)
{
    shipWake::setLevel(1);
    for(unsigned id = 0; id < 2 * shipWake::MAX_SHIPS; id++)
    {
        // (the first half far away, the second in the view)
        const float x = id < shipWake::MAX_SHIPS ? 5000.f : 100.f;
        const PointF pos(x, 20.f + 30.f * id);
        shipWake::observeShip(id, pos, true, PointF(1.f, 0.f), 0.);
        shipWake::observeShip(id, pos + PointF(10.f, 0.f), true, PointF(1.f, 0.f), shipWake::TRAIL_STEP_S);
    }
    shipWake::setView(PointF(0.f, 0.f), PointF(1000.f, 2000.f));
    std::array<float, 4 * shipWake::MAX_POINTS> pts{};
    const unsigned n = shipWake::getPoints(pts, PointF(10000.f, 10000.f), 1.f, shipWake::TRAIL_STEP_S);
    BOOST_TEST_REQUIRE(n == 3u * shipWake::MAX_SHIPS);
    for(unsigned i = 0; i < n; i++)
        BOOST_TEST(pts[4 * i] < 200.f);
}

BOOST_AUTO_TEST_SUITE_END()
