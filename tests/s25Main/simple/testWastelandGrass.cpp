// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/TallGrass.h"
#include "graphicsMod/frame/FrameContext.h"
#include <boost/test/unit_test.hpp>
#include <array>
#include <vector>

namespace tg = graphicsMod::tallGrass;
namespace wg = graphicsMod::wastelandGrass;

BOOST_AUTO_TEST_SUITE(WastelandGrassSuite)

BOOST_AUTO_TEST_CASE(StagesDefaultOff)
{
    BOOST_TEST(wg::DEFAULT_STAGE == 0u);
    wg::setStage(0);
    BOOST_TEST(!tg::isShown(graphicsMod::frame::current(), tg::Profile::Wasteland));
    wg::setStage(7);
    BOOST_TEST(wg::getStage() == wg::MAX_STAGE);
    BOOST_TEST(tg::getStage(tg::Profile::Wasteland) == wg::MAX_STAGE);
    // (the meadows keep their own switch)
    BOOST_TEST(tg::getStage(tg::Profile::Meadow) == tg::getStage());
    wg::setStage(wg::DEFAULT_STAGE);
    BOOST_TEST(wg::getStage() == 0u);
}

BOOST_AUTO_TEST_CASE(OnPasturesNotAtTheLava)
{
    BOOST_TEST(wg::getTerrainShare(0x08) == 1.f);
    BOOST_TEST(wg::getTerrainShare(0x00) > wg::getTerrainShare(0x04));
    BOOST_TEST(wg::getTerrainShare(0x04) > 0.f);
    BOOST_TEST(wg::getTerrainShare(0x12) == 0.f); // cobbles at the lava
    BOOST_TEST(wg::getTerrainShare(0x01) == 0.f); // mountain
    BOOST_TEST(wg::getTerrainShare(0x05) == 0.f); // water (mud)
}

BOOST_AUTO_TEST_CASE(BareAtLavaAndMud)
{
    constexpr unsigned w = 16, h = 12;
    std::vector<bool> bare(w * h, false);
    bare[6 * w + 4] = true;
    const std::vector<uint8_t> steps = wg::makeSteps(w, h, bare, wg::REACH);
    BOOST_TEST_REQUIRE(steps.size() == bare.size());
    BOOST_TEST(steps[6 * w + 4] == 0u);
    BOOST_TEST(steps[6 * w + 5] == 1u);
    BOOST_TEST(steps[6 * w + 3] == 1u);
    BOOST_TEST(steps[6 * w + 7] == 3u);
    BOOST_TEST(steps[6 * w + 14] == wg::REACH); // capped
    // (the map wraps around)
    BOOST_TEST(steps[6 * w + 0] == 4u);
    // None at the lava and next to it, all from FULL_STEPS on
    BOOST_TEST(wg::getStepsFactor(0) == 0.f);
    BOOST_TEST(wg::getStepsFactor(1) == 0.f);
    BOOST_TEST(wg::getStepsFactor(3) > 0.f);
    BOOST_TEST(wg::getStepsFactor(3) < 1.f);
    BOOST_TEST(wg::getStepsFactor(wg::REACH) == 1.f);
    const std::array<float, 4> field = {{0.5f, 0.f, 0.f, 0.f}};
    BOOST_TEST(wg::getNodeGrass(0.7f, field, 0.5f, 0, 0.f).density == 0.f);
    BOOST_TEST(wg::getNodeGrass(0.7f, field, 0.5f, 1, 0.f).density == 0.f);
    BOOST_TEST(wg::getNodeGrass(0.7f, field, 0.5f, wg::REACH, 0.f).density > 0.f);
    BOOST_TEST(wg::getNodeGrass(0.f, field, 0.5f, wg::REACH, 0.f).density == 0.f);
    // Empty map, wrong size: no node bare
    BOOST_TEST(wg::makeSteps(4, 4, {}, 3) == std::vector<uint8_t>(16, 3));
}

BOOST_AUTO_TEST_CASE(MoreInHollowsThanOnRidges)
{
    BOOST_TEST(wg::getHollowFactor(0.f) == 1.f);
    BOOST_TEST(wg::getHollowFactor(wg::HOLLOW_RANGE) == wg::HOLLOW_HIGH);
    BOOST_TEST(wg::getHollowFactor(-wg::HOLLOW_RANGE) == wg::HOLLOW_LOW);
    BOOST_TEST(wg::getHollowFactor(1.f) > 1.f);
    BOOST_TEST(wg::getHollowFactor(-1.f) < 1.f);
    const std::array<float, 4> field = {{0.5f, 0.f, 0.f, 0.f}};
    BOOST_TEST(wg::getNodeGrass(0.7f, field, 0.5f, wg::REACH, 2.f).density
               > wg::getNodeGrass(0.7f, field, 0.5f, wg::REACH, -2.f).density);
}

BOOST_AUTO_TEST_CASE(StagesGrowThePatchesOutwards)
{
    // The cores of the patches at stage 1 already, the rims only at the densest stage (areas, not thinned out dots)
    const float s1 = tg::getStageFactor(1), s2 = tg::getStageFactor(2), s3 = tg::getStageFactor(3);
    for(const float r : {0.f, 0.5f, 0.999f})
    {
        BOOST_TEST(wg::getPresence(wg::PRESENCE_CORE, r) < s1);
        BOOST_TEST(wg::getPresence(tg::PATCH_LOW, r) >= s2);
        BOOST_TEST(wg::getPresence(tg::PATCH_LOW, r) < s3);
    }
    BOOST_TEST(wg::getStageShare(wg::PRESENCE_CORE, s1) == 1.f);
    BOOST_TEST(wg::getStageShare(tg::PATCH_LOW, s1) == 0.f);
    BOOST_TEST(wg::getStageShare(tg::PATCH_LOW, s3) > 0.999f);
    BOOST_TEST(wg::getStageShare(0.3f, s2) >= wg::getStageShare(0.3f, s1));
    BOOST_TEST(wg::getStageShare(0.5f, s1) >= wg::getStageShare(0.2f, s1));

    // Clumps of a triangle inside a core grow at stage 1, those in a rim not
    tg::NodeGrass core, rim;
    core.density = rim.density = 1.f;
    core.patch = 0.9f;
    rim.patch = tg::PATCH_LOW + 0.05f;
    std::vector<tg::Clump> inCore, inRim;
    for(unsigned t = 0; t < 40; t++)
    {
        tg::addClumps(inCore, t, {{core, core, core}}, tg::Profile::Wasteland);
        tg::addClumps(inRim, t, {{rim, rim, rim}}, tg::Profile::Wasteland);
    }
    BOOST_TEST_REQUIRE(!inCore.empty());
    BOOST_TEST_REQUIRE(!inRim.empty());
    for(const auto& c : inCore)
        BOOST_TEST(c.presence < s1);
    for(const auto& c : inRim)
        BOOST_TEST(c.presence >= s1);
    // (a tussock of every variant of the atlas of the wasteland)
    for(const auto& c : inCore)
        BOOST_TEST(c.variant < tg::NUM_VARIANTS);
}

BOOST_AUTO_TEST_CASE(AtlasStrawNotGreen)
{
    const tg::Atlas& atlas = tg::getAtlas(tg::Profile::Wasteland);
    BOOST_TEST_REQUIRE(!atlas.levels.empty());
    BOOST_TEST(atlas.levels[0].size() == static_cast<size_t>(tg::ATLAS_WIDTH) * tg::ATLAS_HEIGHT * 4u);
    BOOST_TEST(atlas.levels[0] != tg::getAtlas(tg::Profile::Meadow).levels[0]);
    const auto& px = atlas.levels[0];
    double r = 0., g = 0., b = 0.;
    for(size_t i = 0; i < px.size(); i += 4)
    {
        // (premultiplied: no channel above the alpha, rounding aside)
        BOOST_TEST_REQUIRE(px[i] <= px[i + 3] + 1);
        BOOST_TEST_REQUIRE(px[i + 1] <= px[i + 3] + 1);
        BOOST_TEST_REQUIRE(px[i + 2] <= px[i + 3] + 1);
        r += px[i];
        g += px[i + 1];
        b += px[i + 2];
    }
    // Straw and ochre: red above green above blue (the meadow is green)
    BOOST_TEST(r > g);
    BOOST_TEST(g > b);
    const tg::MeanClump& mean = tg::getMeanClump(tg::Profile::Wasteland);
    BOOST_TEST(mean.area > 0.f);
    BOOST_TEST(mean.color[0] > mean.color[1]);
}

BOOST_AUTO_TEST_SUITE_END()
