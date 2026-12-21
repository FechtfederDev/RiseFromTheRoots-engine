// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/Register.h"
#include "graphicsMod/roadtraffic/RoadTraffic.h"
#include <boost/test/unit_test.hpp>
#include <cmath>

namespace reg = graphicsMod::reg;
namespace roadTraffic = graphicsMod::roadTraffic;

namespace {
/// Productivity of a carrier that hardly carries and of one that carries most of the time
constexpr float IDLE = 0.1f;
constexpr float BUSY = 0.9f;
/// A road that carries nothing
constexpr roadTraffic::RoadLoad QUIET{};
/// Game frames of a minute at the normal speed of the game and the largest change of a weight per game frame without
/// a visible jump
constexpr unsigned MINUTE_GF = 1200;
constexpr float MAX_STEP_PER_GF = 0.01f;
constexpr unsigned ROAD_ID = 7;
} // namespace

BOOST_AUTO_TEST_SUITE(RoadTrafficSuite)

BOOST_AUTO_TEST_CASE(BusyRoadsWeighMore)
{
    BOOST_TEST(roadTraffic::getWeight(QUIET) == 0.f);
    const roadTraffic::RoadLoad idle{.carrierProductivity = IDLE};
    const roadTraffic::RoadLoad busy{.carrierProductivity = BUSY};
    BOOST_TEST(roadTraffic::getWeight(busy) > roadTraffic::getWeight(idle));
    // A donkey and waiting wares lift the weight, it never goes beyond 1
    const roadTraffic::RoadLoad donkey{.carrierProductivity = BUSY, .isDonkeyRoad = true};
    BOOST_TEST(roadTraffic::getWeight(donkey) > roadTraffic::getWeight(busy));
    const roadTraffic::RoadLoad waiting{.carrierProductivity = IDLE, .numWaresWaiting = 4};
    BOOST_TEST(roadTraffic::getWeight(waiting) > roadTraffic::getWeight(idle));
    const roadTraffic::RoadLoad full{.carrierProductivity = 1.f, .isDonkeyRoad = true, .numWaresWaiting = 16};
    BOOST_TEST(roadTraffic::getWeight(full) == 1.f);
}

BOOST_AUTO_TEST_CASE(QuietRoadsKeepAFaintLightBusyOnesShineBrighter)
{
    // Stage 0 lights every road fully, as without the traffic
    for(const float weight : {0.f, 0.5f, 1.f})
        BOOST_TEST(roadTraffic::getLightShare(0, weight) == 1.f);
    BOOST_TEST(roadTraffic::getLightScale(0) == 1.f);
    for(unsigned stage = 1; stage <= roadTraffic::MAX_STAGE; stage++)
    {
        // Quiet roads get less light, never none, the busiest more, never more than the scale of the map look
        BOOST_TEST(roadTraffic::getLightShare(stage, 0.f) > 0.f);
        BOOST_TEST(roadTraffic::getLightShare(stage, 0.f) < 1.f);
        BOOST_TEST(roadTraffic::getLightShare(stage, 0.f) < roadTraffic::getLightShare(stage, 0.5f));
        BOOST_TEST(roadTraffic::getLightShare(stage, 1.f) > 1.f);
        BOOST_TEST(roadTraffic::getLightShare(stage, 1.f) <= roadTraffic::getLightScale(stage));
        // A higher stage shows a stronger difference
        BOOST_TEST(roadTraffic::getLightShare(stage, 0.f) < roadTraffic::getLightShare(stage - 1, 0.f));
        BOOST_TEST(roadTraffic::getLightShare(stage, 1.f) > roadTraffic::getLightShare(stage - 1, 1.f));
    }
    BOOST_TEST(roadTraffic::getLightShare(roadTraffic::MAX_STAGE + 1, 0.f)
               == roadTraffic::getLightShare(roadTraffic::MAX_STAGE, 0.f));
    // At the default stage a road of middling traffic shines a little less than without the traffic, the busiest
    // about as much as one or two stages of map_look_roads more (0.6 and 0.85 against 0.4 of the stage 2)
    const unsigned stage = static_cast<unsigned>(reg::entry(reg::Key::map_look_traffic).defaultValue);
    const roadTraffic::RoadLoad middling{.carrierProductivity = 0.4f};
    BOOST_TEST(roadTraffic::getLightShare(stage, roadTraffic::getWeight(middling)) < 1.f);
    BOOST_TEST(roadTraffic::getLightShare(stage, 1.f) * 0.4f >= 0.6f);
    BOOST_TEST(roadTraffic::getLightShare(stage, 1.f) * 0.4f <= 0.85f);
}

BOOST_AUTO_TEST_CASE(WeightsChangeSmoothly)
{
    roadTraffic::SmoothedWeights weights;
    // A road seen the first time starts at its weight, the same frame changes nothing
    BOOST_TEST(weights.update(ROAD_ID, 0.2f, 100) == 0.2f);
    BOOST_TEST(weights.update(ROAD_ID, 1.f, 100) == 0.2f);
    // Its traffic jumps: the weight follows without a jump and comes close within a minute
    float last = 0.2f;
    for(unsigned gf = 101; gf <= 100 + MINUTE_GF; gf++)
    {
        const float weight = weights.update(ROAD_ID, 1.f, gf);
        BOOST_TEST(weight >= last);
        BOOST_TEST(weight - last <= MAX_STEP_PER_GF);
        last = weight;
    }
    BOOST_TEST(last > 0.95f);
    BOOST_TEST(last <= 1.f);
    // Back in time (another game loaded): it starts again at the weight
    BOOST_TEST(weights.update(ROAD_ID, 0.f, 50) == 0.f);
    // The same steps at another rate of updates reach the same weight
    roadTraffic::SmoothedWeights everyFrame, everyTenth;
    everyFrame.update(ROAD_ID, 0.f, 0);
    everyTenth.update(ROAD_ID, 0.f, 0);
    float a = 0.f, b = 0.f;
    for(unsigned gf = 1; gf <= 300; gf++)
    {
        a = everyFrame.update(ROAD_ID, 1.f, gf);
        if(gf % 10 == 0)
            b = everyTenth.update(ROAD_ID, 1.f, gf);
    }
    BOOST_TEST(std::abs(a - b) < 1e-4f);
}

BOOST_AUTO_TEST_CASE(OldRoadsAreForgotten)
{
    roadTraffic::SmoothedWeights weights;
    weights.update(1, 0.5f, 0);
    weights.update(2, 0.5f, 10 * MINUTE_GF);
    weights.forgetOld(10 * MINUTE_GF);
    BOOST_TEST(weights.size() == 1u);
    // The road forgotten starts again at its weight
    BOOST_TEST(weights.update(1, 0.9f, 10 * MINUTE_GF) == 0.9f);
}

BOOST_AUTO_TEST_SUITE_END()
