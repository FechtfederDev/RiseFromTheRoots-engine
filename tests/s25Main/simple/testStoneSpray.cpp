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
    // (water to the right of the stone)
    const auto a = ss::getDrops(17, 3, 0.4f, 26.f, 20.f, 0.85f, 1.f, 0.f);
    const auto b = ss::getDrops(17, 3, 0.4f, 26.f, 20.f, 0.85f, 1.f, 0.f);
    BOOST_TEST_REQUIRE(a.size() == b.size());
    BOOST_TEST(a.size() > 6u);
    for(size_t i = 0; i < a.size(); ++i)
    {
        BOOST_TEST(a[i].x == b[i].x);
        BOOST_TEST(a[i].y == b[i].y);
        BOOST_TEST(std::abs(a[i].x) <= 20.f + 2.f * 26.f);
        BOOST_TEST(std::abs(a[i].y) <= 20.f + 26.f);
        BOOST_TEST(a[i].alpha >= 0.f);
        BOOST_TEST(a[i].alpha <= 1.f);
    }
    // another wave, other drops
    const auto c = ss::getDrops(17, 4, 0.4f, 26.f, 20.f, 0.85f, 1.f, 0.f);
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

BOOST_AUTO_TEST_CASE(SprayRunsOutFlatOverTheWater)
{
    // Water to the right: everything runs out to the right over the water, nothing over the land behind the stone,
    // and nothing stands up high (the oblique view: the water spreads over the surface)
    const float throwPx = 26.f, footPx = 20.f;
    size_t streaks = 0, flat = 0;
    for(unsigned seed = 0; seed < 20; ++seed)
        for(const float tt : {0.1f, 0.3f, 0.5f, 0.7f})
            for(const auto& d : ss::getDrops(seed, 1, tt, throwPx, footPx, 1.f, 1.f, 0.f))
            {
                BOOST_TEST(std::hypot(d.dirX, d.dirY) == 1.f, boost::test_tools::tolerance(1e-3f));
                BOOST_TEST(d.halfLength >= d.size);
                BOOST_TEST(d.soft >= 0.f);
                BOOST_TEST(d.soft <= 1.f);
                BOOST_TEST(d.x >= -0.3f * footPx);
                // (above the water: the low arc of a drop plus the half depth of the ground of the fan)
                BOOST_TEST(-d.y <= ss::SKIM_HEIGHT * throwPx + ss::GROUND_DEPTH * (throwPx + footPx));
                if(d.soft < 0.8f) // (a streak; mist and foam are soft)
                {
                    ++streaks;
                    flat += std::abs(d.dirX) > std::abs(d.dirY);
                }
            }
    BOOST_TEST(streaks > 50u);
    // the streaks skim along the water, most of them lie flatter than steep
    BOOST_TEST(flat * 3 > streaks * 2);
    // the crown of foam runs out: the soft pieces are farther from the stone late in the burst than early
    const auto meanOut = [&](float tt) {
        float sum = 0.f;
        unsigned n = 0;
        for(unsigned seed = 0; seed < 20; ++seed)
            for(const auto& d : ss::getDrops(seed, 1, tt, throwPx, footPx, 1.f, 1.f, 0.f))
                if(d.soft == ss::BAND_SOFT)
                {
                    sum += d.x;
                    ++n;
                }
        return n ? sum / n : 0.f;
    };
    BOOST_TEST(meanOut(0.6f) > meanOut(0.1f) + 4.f);
}

BOOST_AUTO_TEST_CASE(FootFollowsTheSprite)
{
    // A wide rock: the foot takes most of its width to the sides, as deep as it is wide on the ground to the back, to
    // the front only as far as the sprite reaches down
    const auto foot = ss::getFoot({60.f, 40.f, 10.f}, 20.f);
    BOOST_TEST(foot.left == 51);
    BOOST_TEST(foot.right == 34);
    BOOST_TEST(foot.back == std::lround(ss::GROUND_DEPTH * 51.f));
    BOOST_TEST(foot.front == 10);
    // A small stone or an unknown sprite: the least radius of the setting
    const auto small = ss::getFoot({}, 20.f);
    BOOST_TEST(small.left == 20);
    BOOST_TEST(small.right == 20);
    BOOST_TEST(small.front > 0);
    BOOST_TEST(small.front <= small.back);
    // The spray starts at its edge on the side of the water
    BOOST_TEST(ss::getFootReach(foot, 1.f, 0.f) == 34.f, boost::test_tools::tolerance(1e-3f));
    BOOST_TEST(ss::getFootReach(foot, -1.f, 0.f) == 51.f, boost::test_tools::tolerance(1e-3f));
    BOOST_TEST(ss::getFootReach(foot, 0.f, 1.f) == 10.f, boost::test_tools::tolerance(1e-3f));
    BOOST_TEST(ss::getFootReach(foot, 0.f, 0.f) == 0.f);
    // The foam at the impact lies along the face: a rock and a small stone at the shore keep the setting, a narrow
    // border stone in the water gets patches no wider than its foot
    BOOST_TEST(ss::getSprayFootPx(foot, 20.f) == 20.f);
    BOOST_TEST(ss::getSprayFootPx(small, 20.f) == 20.f);
    const auto border = ss::getFoot({6.f, 6.f, 4.f}, 5.f);
    BOOST_TEST(ss::getSprayFootPx(border, 20.f) == 0.5f * static_cast<float>(border.left + border.right));
    BOOST_TEST(ss::getSprayFootPx(border, 20.f) < 10.f);
}

BOOST_AUTO_TEST_CASE(StonesAreCollectedPerFrame)
{
    ss::beginFrame();
    ss::addObstacle({10.f, 20.f, 5});
    ss::addObstacle({30.f, 20.f, 6, 1.f, 0.f, 0.f, ss::getFoot({40.f, 40.f, 8.f}, 20.f), 0.35f});
    BOOST_TEST(ss::getNumObstacles() == 2u);
    ss::beginFrame();
    BOOST_TEST(ss::getNumObstacles() == 0u);
}

BOOST_AUTO_TEST_CASE(SprayIsStrongAtABeachFacingOpenWaterAndSmallAtCalmWater)
{
    // A beach at open water is fully exposed, calm water (a pond, a lake) not at all, a grass shore at open water
    // partly
    BOOST_TEST(ss::getExposure(1.f, 1.f) == 1.f);
    BOOST_TEST(ss::getExposure(1.f, 0.f) == 0.f);
    BOOST_TEST(ss::getExposure(0.f, 0.f) == 0.f);
    const float grass = ss::getExposure(0.f, 1.f);
    BOOST_TEST(grass > 0.2f);
    BOOST_TEST(grass < 0.8f);
    BOOST_TEST(ss::getExposure(0.5f, 1.f) > grass);
    BOOST_TEST(ss::getExposure(1.f, 0.5f) < 1.f);
    // Out of range values are clamped
    BOOST_TEST(ss::getExposure(2.f, 3.f) == 1.f);
    BOOST_TEST(ss::getExposure(-1.f, -1.f) == 0.f);

    // Full spray at full exposure, a small splash at calm water: lower, fewer drops, fainter, but not nothing
    const ss::SpraySize full = ss::getSpraySize(1.f);
    BOOST_TEST(full.throwShare == 1.f);
    BOOST_TEST(full.densityShare == 1.f);
    BOOST_TEST(full.alphaShare == 1.f);
    const ss::SpraySize calm = ss::getSpraySize(0.f);
    BOOST_TEST(calm.throwShare > 0.f);
    BOOST_TEST(calm.throwShare < 0.5f);
    BOOST_TEST(calm.densityShare > 0.f);
    BOOST_TEST(calm.densityShare < 0.5f);
    BOOST_TEST(calm.alphaShare < 1.f);
    const ss::SpraySize half = ss::getSpraySize(0.5f);
    BOOST_TEST(half.throwShare > calm.throwShare);
    BOOST_TEST(half.throwShare < full.throwShare);
    BOOST_TEST(half.densityShare > calm.densityShare);

    // Fewer drops at calm water than at a beach for the same stones and time
    const auto count = [](float density) {
        size_t n = 0;
        for(unsigned seed = 0; seed < 20; ++seed)
            n += ss::getDrops(seed, 3, 0.3f, 20.f, 10.f, density).size();
        return n;
    };
    BOOST_TEST(count(calm.densityShare) < count(full.densityShare));
}

BOOST_AUTO_TEST_SUITE_END()
