// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/chronicle/Chronicle.h"
#include "graphicsMod/chronicle/ChronicleEffects.h"
#include "gameTypes/BuildingType.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>

namespace chr = graphicsMod::chronicle;
namespace fx = graphicsMod::chronicleEffects;

namespace {
/// Frames the new border of the tests takes to grow
constexpr float GROW_FRAMES = 20.f;

/// A border of two points that grows at frame 100 by points near and far from a guard house finished at 90, and loses
/// one point
chr::Chronicle makeGrowingBorder()
{
    chr::Chronicle c;
    c.mapSize = MapExtent(64, 64);
    c.hq = MapPoint(10, 10);
    c.endGf = 1000;
    c.borders.push_back(chr::Sample{0, {MapPoint(8, 10), MapPoint(12, 10)}});
    c.borders.push_back(chr::Sample{100, {MapPoint(8, 10), MapPoint(21, 10), MapPoint(30, 10)}});
    chr::Building guard;
    guard.pos = MapPoint(20, 10);
    guard.type = BuildingType::Guardhouse;
    guard.siteGf = 50;
    guard.doneGf = 90;
    c.buildings.push_back(guard);
    return c;
}

float getAlpha(const std::vector<fx::BorderDot>& dots, MapPoint pt)
{
    const auto it = std::find_if(dots.begin(), dots.end(), [pt](const fx::BorderDot& d) { return d.pt == pt; });
    return it == dots.end() ? 0.f : it->alpha;
}
} // namespace

BOOST_AUTO_TEST_SUITE(ChronicleEffects)

BOOST_AUTO_TEST_CASE(NewBorderGrowsOutOfTheNewMilitaryBuilding)
{
    const chr::Chronicle c = makeGrowingBorder();
    // Before the new sample: the first border
    const auto first = fx::getGrowingBorder(c, 99.f, GROW_FRAMES);
    BOOST_TEST(first.size() == 2u);
    BOOST_TEST(getAlpha(first, MapPoint(12, 10)) == 1.f);

    // Shortly after: the point next to the guard house shows, the far one not yet, the lost one fades
    const auto early = fx::getGrowingBorder(c, 104.f, GROW_FRAMES);
    BOOST_TEST(getAlpha(early, MapPoint(8, 10)) == 1.f);
    BOOST_TEST(getAlpha(early, MapPoint(21, 10)) > 0.f);
    BOOST_TEST(getAlpha(early, MapPoint(30, 10)) == 0.f);
    BOOST_TEST(getAlpha(early, MapPoint(12, 10)) > 0.f);
    BOOST_TEST(getAlpha(early, MapPoint(12, 10)) < 1.f);

    // Grown: just the new border
    const auto grown = fx::getGrowingBorder(c, 100.f + GROW_FRAMES, GROW_FRAMES);
    BOOST_TEST(grown.size() == 3u);
    BOOST_TEST(getAlpha(grown, MapPoint(30, 10)) == 1.f);
    BOOST_TEST(getAlpha(grown, MapPoint(12, 10)) == 0.f);

    // Without time to grow the border changes at once
    BOOST_TEST(fx::getGrowingBorder(c, 100.f, 0.f).size() == 3u);
}

BOOST_AUTO_TEST_CASE(ThreadsJoinNeighbouringFlagsOnce)
{
    chr::Chronicle c;
    c.mapSize = MapExtent(64, 64);
    c.endGf = 100;
    c.flags.push_back(chr::Flag{MapPoint(10, 10), 0, chr::NEVER});
    c.flags.push_back(chr::Flag{MapPoint(12, 10), 0, chr::NEVER});
    c.flags.push_back(chr::Flag{MapPoint(11, 12), 10, chr::NEVER});
    // Far away
    c.flags.push_back(chr::Flag{MapPoint(40, 40), 0, chr::NEVER});
    // Gone
    c.flags.push_back(chr::Flag{MapPoint(10, 12), 0, 5});

    const auto beforeThird = fx::getThreadPairs(c, 6.f);
    BOOST_TEST(beforeThird.size() == 1u);
    const auto all = fx::getThreadPairs(c, 20.f);
    BOOST_TEST(all.size() == 3u);
    for(const auto& [a, b] : all)
    {
        BOOST_TEST(!(a == MapPoint(40, 40) || b == MapPoint(40, 40)));
        BOOST_TEST(!(a == b));
    }
}

BOOST_AUTO_TEST_CASE(ThreadsReachAtMostFourNodes)
{
    chr::Chronicle c;
    c.mapSize = MapExtent(64, 64);
    c.endGf = 100;
    // Three nodes apart: joined; six nodes apart: not, it would seem to be a road of the net
    c.flags.push_back(chr::Flag{MapPoint(10, 10), 0, chr::NEVER});
    c.flags.push_back(chr::Flag{MapPoint(13, 10), 0, chr::NEVER});
    c.flags.push_back(chr::Flag{MapPoint(19, 10), 0, chr::NEVER});
    const auto pairs = fx::getThreadPairs(c, 50.f);
    BOOST_TEST(pairs.size() == 1u);
}

BOOST_AUTO_TEST_CASE(StrandsComeAndGo)
{
    chr::Chronicle c;
    c.mapSize = MapExtent(64, 64);
    c.endGf = 100;
    c.flags.push_back(chr::Flag{MapPoint(10, 10), 0, chr::NEVER});
    c.flags.push_back(chr::Flag{MapPoint(12, 10), 0, chr::NEVER});
    // Over a minute the pair shows several strands at once at some time, at most one at another, and they change
    size_t most = 0, fewest = 99;
    float lowest = 1.f;
    std::vector<float> seeds;
    for(float seconds = 0.f; seconds < 60.f; seconds += 0.25f)
    {
        const auto strands = fx::getStrands(c, 50.f, seconds);
        most = std::max(most, strands.size());
        fewest = std::min(fewest, strands.size());
        for(const fx::Strand& strand : strands)
        {
            BOOST_TEST(strand.alpha > 0.f);
            BOOST_TEST(strand.alpha <= 1.f);
            lowest = std::min(lowest, strand.alpha);
            if(std::find(seeds.begin(), seeds.end(), strand.seed) == seeds.end())
                seeds.push_back(strand.seed);
        }
    }
    BOOST_TEST(most >= 2u);
    BOOST_TEST(fewest <= 1u);
    BOOST_TEST(lowest < 0.1f);
    BOOST_TEST(seeds.size() > 6u);
    // The same time gives the same strands (still frames)
    const auto a = fx::getStrands(c, 50.f, 12.5f), b = fx::getStrands(c, 50.f, 12.5f);
    BOOST_TEST_REQUIRE(a.size() == b.size());
    for(size_t i = 0; i < a.size(); ++i)
        BOOST_TEST(a[i].seed == b[i].seed);
}

BOOST_AUTO_TEST_SUITE_END()
