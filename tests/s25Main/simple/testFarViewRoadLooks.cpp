// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewRoadLooks.h"
#include "graphicsMod/farview/FarViewWareTraffic.h"
#include <boost/test/unit_test.hpp>
#include <array>

namespace reg = graphicsMod::reg;
namespace roads = graphicsMod::farView::roads;
namespace wareTraffic = graphicsMod::farView::wareTraffic;

namespace {
/// The looks of the chain are mixed from that of the plain chain in floats
constexpr float TOLERANCE = 1e-6f;

struct DefaultSettings
{
    DefaultSettings() { reg::resetToDefaults(); }
    ~DefaultSettings() { reg::resetToDefaults(); }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(FarViewRoadLooksSuite, DefaultSettings)

BOOST_AUTO_TEST_CASE(BusyRoadsOfTheNetworkAreBrighterAndWiderThanQuietOnes)
{
    const roads::Params params = roads::getParams();
    const roads::Look quiet = roads::getNetworkLook(params, 0.f);
    const roads::Look busy = roads::getNetworkLook(params, 1.f);
    // The quiet roads keep a faint light, the busy ones get the full light
    BOOST_TEST(quiet.light == params.quietLight);
    BOOST_TEST(quiet.light > 0.f);
    BOOST_TEST(busy.light == 1.f);
    BOOST_TEST(quiet.width == params.quietWidth);
    BOOST_TEST(busy.width == params.busyWidth);
    BOOST_TEST(busy.width > quiet.width);
    // In between the look grows with the traffic
    roads::Look before = quiet;
    for(const float weight : std::array<float, 3>{0.25f, 0.5f, 0.75f})
    {
        const roads::Look look = roads::getNetworkLook(params, weight);
        BOOST_TEST(look.light > before.light);
        BOOST_TEST(look.width > before.width);
        before = look;
    }
    // Weights out of their range give the looks of their ends
    BOOST_TEST(roads::getNetworkLook(params, -1.f).light == quiet.light);
    BOOST_TEST(roads::getNetworkLook(params, 2.f).width == busy.width);
}

BOOST_AUTO_TEST_CASE(TheSettingsAreShares)
{
    reg::set(reg::Key::far_view_goods_quiet_light_percent, 100);
    reg::set(reg::Key::far_view_goods_quiet_width_percent, 100);
    reg::set(reg::Key::far_view_goods_busy_width_percent, 100);
    const roads::Params params = roads::getParams();
    BOOST_TEST(params.quietLight == 1.f);
    BOOST_TEST(params.quietWidth == 1.f);
    BOOST_TEST(params.busyWidth == 1.f);
    // At their full values all roads of the network look alike, as without their use
    for(const float weight : std::array<float, 3>{0.f, 0.5f, 1.f})
    {
        const roads::Look look = roads::getNetworkLook(params, weight);
        BOOST_TEST(look.light == 1.f);
        BOOST_TEST(look.width == 1.f);
    }
    // So do those of a chain
    BOOST_TEST(roads::getChainLook(params, 0.f, 1.f).light == 1.f);
    BOOST_TEST(roads::getChainLook(params, 0.f, 1.f).width == 1.f);
    // The quiet roads are never without light
    BOOST_TEST(reg::entry(reg::Key::far_view_goods_quiet_light_percent).minValue > 0);
}

BOOST_AUTO_TEST_CASE(TheChainOfAGoodShowsItsTrafficOnceItIsKnown)
{
    const roads::Params params = roads::getParams();
    // Known, the busiest road of the chain looks as a busy road of the network, one without the goods as a quiet one
    const roads::Look busiest = roads::getChainLook(params, 1.f, 1.f);
    const roads::Look quiet = roads::getChainLook(params, 0.f, 1.f);
    BOOST_TEST(busiest.light == 1.f);
    BOOST_TEST(busiest.width == params.busyWidth, boost::test_tools::tolerance(TOLERANCE));
    BOOST_TEST(quiet.light == params.quietLight, boost::test_tools::tolerance(TOLERANCE));
    BOOST_TEST(quiet.width == params.quietWidth, boost::test_tools::tolerance(TOLERANCE));
    const roads::Look middling = roads::getChainLook(params, 0.5f, 1.f);
    BOOST_TEST(middling.light > quiet.light);
    BOOST_TEST(middling.light < busiest.light);
    // Just chosen, all roads look alike as the plain chain, and they part as the traffic gets known
    for(const float share : std::array<float, 3>{0.f, 0.5f, 1.f})
    {
        const roads::Look look = roads::getChainLook(params, share, 0.f);
        BOOST_TEST(look.light == 1.f);
        BOOST_TEST(look.width == 1.f);
    }
    const roads::Look half = roads::getChainLook(params, 0.f, 0.5f);
    BOOST_TEST(half.light < 1.f);
    BOOST_TEST(half.light > quiet.light);
}

BOOST_AUTO_TEST_CASE(TheTrafficOfAGoodIsAShareOfThatOfTheBusiestRoad)
{
    BOOST_TEST(wareTraffic::getShare(0.4f, 0.8f) == 0.5f);
    BOOST_TEST(wareTraffic::getShare(0.8f, 0.8f) == 1.f);
    BOOST_TEST(wareTraffic::getShare(0.f, 0.8f) == 0.f);
    // A chain that carries next to nothing does not make its roads busy
    BOOST_TEST(wareTraffic::getShare(0.001f, 0.001f) < 0.1f);
    BOOST_TEST(wareTraffic::getShare(0.f, 0.f) == 0.f);
    // The traffic is known more and more after the choice, never fully at once
    constexpr unsigned chosenGF = 1000;
    BOOST_TEST(wareTraffic::getCertainty(chosenGF, chosenGF) == 0.f);
    BOOST_TEST(wareTraffic::getCertainty(chosenGF, chosenGF - 1) == 0.f);
    float before = 0.f;
    for(const unsigned afterGF : std::array<unsigned, 3>{20, 200, 2000})
    {
        const float certainty = wareTraffic::getCertainty(chosenGF, chosenGF + afterGF);
        BOOST_TEST(certainty > before);
        BOOST_TEST(certainty <= 1.f);
        before = certainty;
    }
    BOOST_TEST(before > 0.99f);
}

BOOST_AUTO_TEST_SUITE_END()
