// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/stonespray/StoneSpray.h"
#include <boost/test/unit_test.hpp>
#include <cmath>

namespace ss = graphicsMod::stoneSpray;

BOOST_AUTO_TEST_SUITE(StoneSpray)

BOOST_AUTO_TEST_CASE(BurstTimeCoversTheFirstHalfOfTheCycle)
{
    // the hit is LEAD before the crest: at phase 1 - LEAD the burst starts
    BOOST_TEST(ss::getBurstTime(1.f - ss::LEAD + 0.001f, 0.f) < 0.05f);
    BOOST_TEST(ss::getBurstTime(1.f - ss::LEAD + 0.001f, 0.f) >= 0.f);
    BOOST_TEST(ss::getBurstTime(0.6f, 0.f) == -1.f);
    BOOST_TEST(ss::getBurstTime(0.3f, 0.5f) == -1.f);
    // the offset of a stone shifts it
    BOOST_TEST(ss::getBurstTime(0.f, 0.f) >= 0.f);
    BOOST_TEST(ss::getBurstTime(0.f, 0.6f) == -1.f);
}

BOOST_AUTO_TEST_CASE(DropsAreFixedToTheWorldAndStayNearTheStone)
{
    const auto a = ss::getDrops(17, 3, 0.4f, 26.f, 20.f, 0.85f);
    const auto b = ss::getDrops(17, 3, 0.4f, 26.f, 20.f, 0.85f);
    BOOST_TEST_REQUIRE(a.size() == b.size());
    BOOST_TEST(a.size() > 6u);
    for(size_t i = 0; i < a.size(); ++i)
    {
        BOOST_TEST(a[i].x == b[i].x);
        BOOST_TEST(a[i].y == b[i].y);
        BOOST_TEST(std::abs(a[i].x) <= 20.f + 26.f);
        BOOST_TEST(a[i].y >= -2.f * 26.f - 5.f);
        BOOST_TEST(a[i].y <= 4.f);
        BOOST_TEST(a[i].alpha >= 0.f);
        BOOST_TEST(a[i].alpha <= 1.f);
    }
    // another wave, other drops
    const auto c = ss::getDrops(17, 4, 0.4f, 26.f, 20.f, 0.85f);
    bool differs = c.size() != a.size();
    for(size_t i = 0; !differs && i < a.size(); ++i)
        differs = a[i].x != c[i].x;
    BOOST_TEST(differs);
}

BOOST_AUTO_TEST_CASE(NothingOutsideTheBurstAndFewerDropsWithLowDensity)
{
    BOOST_TEST(ss::getDrops(1, 1, -1.f, 26.f, 20.f, 1.f).empty());
    BOOST_TEST(ss::getDrops(1, 1, 0.5f, 0.f, 20.f, 1.f).empty());
    size_t full = 0, thin = 0;
    for(unsigned seed = 0; seed < 40; ++seed)
    {
        full += ss::getDrops(seed, 2, 0.35f, 26.f, 20.f, 1.f).size();
        thin += ss::getDrops(seed, 2, 0.35f, 26.f, 20.f, 0.3f).size();
    }
    BOOST_TEST(thin < full);
}

BOOST_AUTO_TEST_CASE(OnlyStonesCountAsStones)
{
    // the object list of a map: type, file, id -> stone or not
    struct Entry
    {
        bool granite;
        unsigned file, id;
        bool stone;
        const char* name;
    };
    const Entry list[] = {{true, 0xFFFF, 0, true, "granite"},
                          {false, 0xFFFF, 502, true, "pebble"},
                          {false, 0xFFFF, 504, true, "rock with moss"},
                          {false, 0xFFFF, 511, true, "rock formation"},
                          {false, 0xFFFF, 551, true, "heap of stones"},
                          {false, 0xFFFF, 555, true, "heap of stones"},
                          {false, 1, 8, true, "stalagmite"},
                          {false, 0xFFFF, 512, false, "cactus"},
                          {false, 0xFFFF, 513, false, "cactus"},
                          {false, 0xFFFF, 510, false, "bush"},
                          {false, 0xFFFF, 542, false, "bush"},
                          {false, 0xFFFF, 514, false, "grass"},
                          {false, 0xFFFF, 556, false, "grass"},
                          {false, 0xFFFF, 558, false, "reed"},
                          {false, 0xFFFF, 500, false, "mushroom"},
                          {false, 0xFFFF, 503, false, "flowers"},
                          {false, 0xFFFF, 505, false, "dead wood"},
                          {false, 0xFFFF, 507, false, "skeleton"},
                          {false, 0xFFFF, 531, false, "stump"},
                          {false, 1, 20, false, "dead tree"},
                          {false, 1, 30, false, "ribs"},
                          {false, 0, 0, false, "wreck"},
                          {false, 5, 4, false, "cave"}};
    for(const Entry& e : list)
        BOOST_TEST(ss::isStone(e.granite, e.file, e.id) == e.stone, e.name);
}

BOOST_AUTO_TEST_CASE(DropsAreStreaksAlongTheirFlightAndFallBack)
{
    size_t streaks = 0, longer = 0;
    for(unsigned seed = 0; seed < 20; ++seed)
        for(const float tt : {0.1f, 0.3f, 0.5f, 0.7f})
            for(const auto& d : ss::getDrops(seed, 1, tt, 26.f, 20.f, 1.f))
            {
                BOOST_TEST(std::hypot(d.dirX, d.dirY) == 1.f, boost::test_tools::tolerance(1e-3f));
                BOOST_TEST(d.halfLength >= d.size);
                BOOST_TEST(d.soft >= 0.f);
                BOOST_TEST(d.soft <= 1.f);
                if(d.soft == 0.7f)
                {
                    ++streaks;
                    longer += d.halfLength > 1.5f * d.size;
                }
            }
    BOOST_TEST(streaks > 100u);
    // most streaks are clearly longer than wide (no round blobs)
    BOOST_TEST(longer * 2 > streaks);
    // early the drops fly up, late they come down: the mean vertical direction of the streaks turns
    const auto meanDirY = [](float tt) {
        float sum = 0.f;
        unsigned n = 0;
        for(unsigned seed = 0; seed < 20; ++seed)
            for(const auto& d : ss::getDrops(seed, 1, tt, 26.f, 20.f, 1.f))
                if(d.soft == 0.7f)
                {
                    sum += d.dirY;
                    ++n;
                }
        return n ? sum / n : 0.f;
    };
    BOOST_TEST(meanDirY(0.08f) < -0.3f);
    BOOST_TEST(meanDirY(0.75f) > 0.f);
}

BOOST_AUTO_TEST_CASE(StonesAreCollectedPerFrame)
{
    ss::beginFrame();
    ss::addStone(10.f, 20.f, 1, 5);
    ss::addStone(30.f, 20.f, 3, 6);
    BOOST_TEST(ss::getNumStones() == 2u);
    ss::beginFrame();
    BOOST_TEST(ss::getNumStones() == 0u);
}

BOOST_AUTO_TEST_SUITE_END()
