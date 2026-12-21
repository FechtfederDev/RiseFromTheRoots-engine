// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GlslInterface.h"
#include "graphicsMod/CastShadow.h"
#include "graphicsMod/GroundDecoration.h"
#include "graphicsMod/TallGrass.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/terrain/ClumpScales.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <string>
#include <vector>

namespace tg = graphicsMod::tallGrass;

BOOST_AUTO_TEST_SUITE(TallGrassSuite)

BOOST_AUTO_TEST_CASE(StagesAndZoom)
{
    // Medium by default; stages clamped; more clumps from stage to stage
    BOOST_TEST(tg::DEFAULT_STAGE == 2u);
    BOOST_TEST(tg::getStage() == tg::DEFAULT_STAGE);
    tg::setStage(7);
    BOOST_TEST(tg::getStage() == tg::MAX_STAGE);
    tg::setStage(tg::DEFAULT_STAGE);
    BOOST_TEST(tg::getStageFactor(0) == 0.f);
    for(unsigned s = 1; s <= tg::MAX_STAGE; s++)
        BOOST_TEST(tg::getStageFactor(s) > tg::getStageFactor(s - 1));
    BOOST_TEST(tg::getStageFactor(tg::MAX_STAGE) == 1.f);
    // Level of detail: all clumps from zoom 1 on (the same at every zoom), far out only the tint; the clumps fade into
    // the tint as the zoom goes out, the tint takes over
    BOOST_TEST(tg::getClumpFade(0.5f) == 0.f);
    BOOST_TEST(tg::getClumpFade(tg::LOD_LOW) == 0.f);
    BOOST_TEST(tg::getClumpFade(1.f) == 1.f);
    BOOST_TEST(tg::getClumpFade(3.f) == 1.f);
    BOOST_TEST(tg::getTintShare(0.5f) == tg::TINT_FAR);
    BOOST_TEST(tg::TINT_FAR > tg::TINT_BASE);
    BOOST_TEST(tg::getTintShare(1.f) == tg::TINT_BASE);
    for(float s = 0.5f; s < 3.5f; s += 0.05f)
    {
        BOOST_TEST(tg::getClumpFade(s + 0.05f) >= tg::getClumpFade(s));
        BOOST_TEST(tg::getTintShare(s + 0.05f) <= tg::getTintShare(s));
    }
}

BOOST_AUTO_TEST_CASE(PatchesInsteadOfSingleClumps)
{
    // Inside a patch dense, in the gaps hardly any; a soft rim between
    BOOST_TEST(tg::getPatchFill(-1.f) == 0.f);
    BOOST_TEST(tg::getPatchFill(1.f) == 1.f);
    const float mid = tg::getPatchFill(0.5f * (tg::PATCH_LOW + tg::PATCH_HIGH));
    BOOST_TEST(mid > 0.3f);
    BOOST_TEST(mid < 0.7f);
    const auto grass = [](float patch) { return tg::getNodeGrass(1.f, 0.2f, {{patch, 0.f, 0.f, 0.f}}); };
    const auto count = [](const tg::NodeGrass& n) {
        std::vector<tg::Clump> clumps;
        for(unsigned t = 0; t < 400; t++)
            tg::addClumps(clumps, t, {{n, n, n}});
        return static_cast<float>(clumps.size()) / 400.f;
    };
    const float inside = count(grass(0.8f)), gap = count(grass(-0.6f)), rim = count(grass(tg::PATCH_LOW + 0.1f));
    BOOST_TEST(inside > 0.8f * tg::MAX_SHARE * tg::SLOTS_SIDE * tg::SLOTS_SIDE);
    BOOST_TEST(gap < 0.08f * inside);
    BOOST_TEST(rim > gap);
    BOOST_TEST(rim < inside);
    // The expected number per triangle (for the tint) fits the clumps, in mean clumps of density 1 inside a patch
    // (larger clumps where the grass is denser count more)
    const auto area = [](const tg::NodeGrass& n) {
        std::vector<tg::Clump> clumps;
        for(unsigned t = 0; t < 400; t++)
            tg::addClumps(clumps, t, {{n, n, n}});
        float sum = 0.f;
        for(const tg::Clump& c : clumps)
            sum += c.scale * c.scale;
        return sum / 400.f;
    };
    const tg::NodeGrass reference{1.f, 0.f, 1.f};
    const float meanArea = area(reference) / count(reference);
    BOOST_TEST(tg::getNodeAmount(grass(0.8f)) > 0.85f * area(grass(0.8f)) / meanArea);
    BOOST_TEST(tg::getNodeAmount(grass(0.8f)) < 1.15f * area(grass(0.8f)) / meanArea);
    BOOST_TEST(tg::getNodeAmount(tg::NodeGrass{}) == 0.f);
    // Coverage of the ground: none without clumps, more with more, below 1; the mean clump is green and covers a few
    // dozen world pixels
    BOOST_TEST(tg::getCoverage(0.f, 1.f) == 0.f);
    BOOST_TEST(tg::getCoverage(inside, 1.f) > tg::getCoverage(inside, 0.35f));
    BOOST_TEST(tg::getCoverage(inside, 1.f) > 0.2f);
    BOOST_TEST(tg::getCoverage(inside, 1.f) < 1.f);
    // The clumps of the meadow are drawn at about MEADOW_SCALE of the size they are painted at
    std::vector<tg::Clump> clumps;
    for(unsigned t = 0; t < 400; t++)
        tg::addClumps(clumps, t, {{grass(0.8f), grass(0.8f), grass(0.8f)}});
    BOOST_TEST_REQUIRE(!clumps.empty());
    const auto bounds = std::minmax_element(clumps.begin(), clumps.end(),
                                            [](const tg::Clump& a, const tg::Clump& b) { return a.scale < b.scale; });
    BOOST_TEST(bounds.first->scale > 0.75f * tg::MEADOW_SCALE);
    BOOST_TEST(bounds.second->scale < 1.2f * tg::MEADOW_SCALE);
    const tg::MeanClump& mean = tg::getMeanClump();
    BOOST_TEST(mean.area > 10.f);
    BOOST_TEST(mean.area < tg::CELL_PX * tg::CELL_PX);
    BOOST_TEST(mean.color[1] > mean.color[0]);
    BOOST_TEST(mean.color[1] > mean.color[2]);
}

BOOST_AUTO_TEST_CASE(FineFieldFillsLargeGaps)
{
    // Off by default, clamped
    tg::setFill(0);
    tg::setFill(9);
    BOOST_TEST(tg::getFill() == tg::MAX_FILL);
    tg::setFill(0);
    // Level 0 as before: the large scale field only, and the same node grass
    const std::array<float, 4> field = {{-0.4f, 0.2f, 0.1f, 0.3f}};
    BOOST_TEST(tg::getPatch(-0.4f, 0.9f, 0) == -0.4f);
    const tg::NodeGrass before = tg::getNodeGrass(1.f, 0.3f, field);
    const tg::NodeGrass same = tg::getNodeGrass(1.f, 0.3f, field, field[0]);
    BOOST_TEST(before.density == same.density);
    BOOST_TEST(before.herbs == same.herbs);
    BOOST_TEST(before.patch == same.patch);
    // The fine field only raises the patch field, where it is high in a gap; level 3 more
    BOOST_TEST(tg::getPatch(0.5f, 0.9f, 1) == 0.5f);
    BOOST_TEST(tg::getPatch(-0.4f, 0.9f, 1) == 0.9f - tg::FILL_OFFSET);
    BOOST_TEST(tg::getPatch(-0.4f, 0.9f, 2) == tg::getPatch(-0.4f, 0.9f, 1));
    BOOST_TEST(tg::getPatch(-0.4f, 0.9f, 3) > tg::getPatch(-0.4f, 0.9f, 1));
    BOOST_TEST(!tg::isLawnFilled(0));
    BOOST_TEST(!tg::isLawnFilled(1));
    BOOST_TEST(tg::isLawnFilled(2));
    BOOST_TEST(tg::isLawnFilled(3));
    // On a map: fewer nodes in the gaps (fill < 0.2) from level to level, but gaps stay; the fine field wraps with the
    // map and is fixed
    constexpr unsigned W = 160, H = 128;
    std::array<unsigned, tg::MAX_FILL + 1> gaps{};
    float lo = 1.f, hi = -1.f;
    for(unsigned y = 0; y < H; y++)
    {
        for(unsigned x = 0; x < W; x++)
        {
            const float field0 = graphicsMod::groundDecoration::getVariationField(x, y, W, H)[0];
            const float fine = graphicsMod::groundDecoration::getFineVariation(x, y, W, H);
            lo = std::min(lo, fine);
            hi = std::max(hi, fine);
            for(unsigned level = 0; level <= tg::MAX_FILL; level++)
                gaps[level] += tg::getPatchFill(tg::getPatch(field0, fine, level)) < 0.2f ? 1u : 0u;
        }
    }
    BOOST_TEST(lo < -0.5f);
    BOOST_TEST(hi > 0.5f);
    BOOST_TEST(gaps[1] < gaps[0]);
    BOOST_TEST(gaps[3] < gaps[1]);
    BOOST_TEST(gaps[3] > W * H / 10u);
    BOOST_TEST(graphicsMod::groundDecoration::getFineVariation(3, 5, W, H)
               == graphicsMod::groundDecoration::getFineVariation(3, 5, W, H));
}

BOOST_AUTO_TEST_CASE(LeftOutLess)
{
    // Off by default, clamped
    tg::setFree(0);
    tg::setFree(8);
    BOOST_TEST(tg::getFree() == tg::MAX_FREE);
    tg::setFree(0);
    // Boundary stones leave it out at 0 and 2; 1 and 3 not
    BOOST_TEST(tg::isLeftOutAtStones(0));
    BOOST_TEST(!tg::isLeftOutAtStones(1));
    BOOST_TEST(tg::isLeftOutAtStones(2));
    BOOST_TEST(!tg::isLeftOutAtStones(3));
    // The shift at 2 and 3 moves the ramp to FREE_LOW_OPEN..FREE_HIGH_OPEN (the same width), none at 0 and 1
    BOOST_TEST(tg::getFreeShift(0) == 0.f);
    BOOST_TEST(tg::getFreeShift(1) == 0.f);
    BOOST_TEST(tg::FREE_HIGH_OPEN - tg::FREE_LOW_OPEN == tg::FREE_HIGH - tg::FREE_LOW,
               boost::test_tools::tolerance(1e-5f));
    for(const unsigned level : {2u, 3u})
    {
        const float shift = tg::getFreeShift(level);
        BOOST_TEST(tg::getFreeFade(tg::FREE_LOW_OPEN + shift) == 0.f, boost::test_tools::tolerance(1e-5f));
        BOOST_TEST(tg::getFreeFade(tg::FREE_HIGH_OPEN + shift) == 1.f, boost::test_tools::tolerance(1e-5f));
        BOOST_TEST(tg::getFreeFade(0.5f + shift) > tg::getFreeFade(0.5f));
        // (nothing at a corner taken all around)
        BOOST_TEST(tg::getFreeFade(0.f + shift) == 0.f);
    }
}

BOOST_AUTO_TEST_CASE(OnlyOnMeadows)
{
    for(const unsigned id : {0x08u, 0x09u, 0x0Au, 0x0Fu})
    {
        BOOST_TEST(tg::getMeadowShare(true, id) == 1.f);
        BOOST_TEST(tg::getMeadowShare(false, id) == 0.f);
    }
    // Savannah, steppe, mountain meadow, desert, mountains, snow, swamp, water, lava: none
    for(const unsigned id : {0x00u, 0x0Eu, 0x12u, 0x04u, 0x07u, 0x01u, 0x0Bu, 0x02u, 0x03u, 0x05u, 0x06u, 0x10u})
        BOOST_TEST(tg::getMeadowShare(true, id) == 0.f);
    // From the ground decoration: none without grass and on bare patches, more where the grass is long
    BOOST_TEST(tg::getNodeGrass(0.f, 0.5f, {{1.f, 0.f, 0.f, 0.f}}).density == 0.f);
    BOOST_TEST(tg::getNodeGrass(1.f, 0.2f, {{0.f, 0.f, 1.f, 0.f}}).density == 0.f);
    BOOST_TEST(tg::getNodeGrass(1.f, 0.2f, {{0.8f, 0.f, 0.f, 0.f}}).density
               > tg::getNodeGrass(1.f, 0.2f, {{-0.8f, 0.f, 0.f, 0.f}}).density);
    BOOST_TEST(tg::getNodeAmount(tg::getNodeGrass(1.f, 0.2f, {{0.8f, 0.f, 0.f, 0.f}}))
               > 2.f * tg::getNodeAmount(tg::getNodeGrass(1.f, 0.2f, {{-0.8f, 0.f, 0.f, 0.f}})));
    BOOST_TEST(tg::getNodeGrass(1.f, 0.6f, {{0.f, 0.f, 0.f, 1.f}}).herbs
               > tg::getNodeGrass(1.f, 0.6f, {{0.f, 0.f, 0.f, 0.f}}).herbs);
}

BOOST_AUTO_TEST_CASE(ClumpsFixedAndInTheTriangle)
{
    const tg::NodeGrass dense{1.f, 0.4f, 1.f};
    std::vector<tg::Clump> a, b;
    for(unsigned t = 0; t < 400; t++)
    {
        tg::addClumps(a, t, {{dense, dense, dense}});
        tg::addClumps(b, t, {{dense, dense, dense}});
    }
    BOOST_TEST_REQUIRE(a.size() == b.size());
    // About MAX_SHARE of the places at density 1, all kinds, each inside its triangle, the same on every call
    const float perTriangle = static_cast<float>(a.size()) / 400.f;
    BOOST_TEST(perTriangle > 0.7f * tg::MAX_SHARE * tg::SLOTS_SIDE * tg::SLOTS_SIDE);
    BOOST_TEST(perTriangle < 1.3f * tg::MAX_SHARE * tg::SLOTS_SIDE * tg::SLOTS_SIDE);
    std::array<unsigned, 3> kinds{};
    for(unsigned i = 0; i < a.size(); i++)
    {
        BOOST_TEST(a[i].triangle == b[i].triangle);
        BOOST_TEST(a[i].b0 == b[i].b0);
        BOOST_TEST(a[i].variant == b[i].variant);
        BOOST_TEST(a[i].b0 >= 0.f);
        BOOST_TEST(a[i].b1 >= 0.f);
        BOOST_TEST(a[i].b0 + a[i].b1 <= 1.f);
        BOOST_TEST(a[i].variant < tg::NUM_VARIANTS);
        BOOST_TEST(a[i].presence < 1.f);
        BOOST_TEST(a[i].corner < 3u);
        kinds[static_cast<unsigned>(tg::getVariantKind(a[i].variant))]++;
    }
    for(const unsigned k : kinds)
        BOOST_TEST(k > 0u);
    // Stages: the clumps of a lower stage are a part of those of a higher one
    std::array<unsigned, tg::MAX_STAGE + 1> grow{};
    for(const auto& c : a)
        for(unsigned s = 0; s <= tg::MAX_STAGE; s++)
            grow[s] += c.presence < tg::getStageFactor(s) ? 1u : 0u;
    BOOST_TEST(grow[0] == 0u);
    BOOST_TEST(grow[1] < grow[2]);
    BOOST_TEST(grow[2] < grow[3]);
    // No density: no clumps
    std::vector<tg::Clump> none;
    tg::addClumps(none, 5, {{tg::NodeGrass{}, tg::NodeGrass{}, tg::NodeGrass{}}});
    BOOST_TEST(none.empty());
}

BOOST_AUTO_TEST_CASE(WindInTheRhythmOfTheTrees)
{
    // The rhythm of noTree::Draw: getGlobalAnimation(8, 7 - x % 2, 3 + y % 3, x * y * 10 * type), type 1
    BOOST_TEST((tg::getTreeRhythm(4, 3) == std::array<unsigned, 3>{{7u, 3u, 0u}}));
    BOOST_TEST((tg::getTreeRhythm(5, 7) == std::array<unsigned, 3>{{6u, 4u, (5u * 7u * 10u) % 8u}}));
    // The sway follows the phase of its rhythm, cyclic, bounded by WIND_SWAY times the strength
    std::array<float, 6> phases{};
    float lo = 1.f, hi = -1.f;
    for(unsigned k = 0; k < 64; k++)
    {
        phases.fill(static_cast<float>(k) / 64.f);
        const float s = tg::getSway(phases, 4, 3, 1.f);
        lo = std::min(lo, s);
        hi = std::max(hi, s);
        BOOST_TEST(std::abs(s) <= tg::WIND_SWAY * 1.0001f);
    }
    BOOST_TEST(hi > 0.5f * tg::WIND_SWAY);
    BOOST_TEST(lo < -0.5f * tg::WIND_SWAY);
    phases.fill(0.f);
    const float s0 = tg::getSway(phases, 4, 3, 1.f);
    phases.fill(1.f);
    BOOST_TEST(std::abs(tg::getSway(phases, 4, 3, 1.f) - s0) < 1e-4f);
    // Only the rhythm of the node counts (x % 2 = 0, y % 3 = 0 is index 0)
    phases.fill(0.f);
    phases[1] = 0.3f;
    BOOST_TEST(tg::getSway(phases, 4, 3, 1.f) == s0);
    // The bends of a frame give every node the same sway, bit for bit
    for(unsigned k = 0; k < 6; k++)
        phases[k] = 0.13f * static_cast<float>(k) + 0.05f;
    const tg::Bends bends = tg::getBends(phases);
    for(unsigned y = 0; y < 12; y++)
    {
        for(unsigned x = 0; x < 12; x++)
            BOOST_TEST(tg::getSway(bends, x, y, 0.7f) == tg::getSway(phases, x, y, 0.7f));
    }
}

BOOST_AUTO_TEST_CASE(AtlasPremultipliedLitAndShadowed)
{
    const tg::Atlas& atlas = tg::getAtlas();
    BOOST_TEST_REQUIRE(!atlas.levels.empty());
    BOOST_TEST(atlas.levels[0].size() == static_cast<size_t>(tg::ATLAS_WIDTH) * tg::ATLAS_HEIGHT * 4u);
    BOOST_TEST(atlas.levels.back().size() == 4u);
    const auto& px = atlas.levels[0];
    for(size_t i = 0; i < px.size(); i += 4)
    {
        // (premultiplied: no channel above the alpha, rounding aside)
        BOOST_TEST_REQUIRE(px[i] <= px[i + 3] + 1);
        BOOST_TEST_REQUIRE(px[i + 1] <= px[i + 3] + 1);
        BOOST_TEST_REQUIRE(px[i + 2] <= px[i + 3] + 1);
    }
    const auto at = [&](unsigned x, unsigned y, unsigned k) { return px[(y * tg::ATLAS_WIDTH + x) * 4 + k]; };
    for(unsigned v = 0; v < tg::NUM_VARIANTS; v++)
    {
        const unsigned cx = (v % tg::ATLAS_COLS) * tg::CELL_TEXELS, cy = (v / tg::ATLAS_COLS) * tg::CELL_TEXELS;
        // The border of each cell is empty (nothing bleeds into the neighbours)
        for(unsigned i = 0; i < tg::CELL_TEXELS; i++)
        {
            BOOST_TEST(at(cx + i, cy, 3) == 0u);
            BOOST_TEST(at(cx, cy + i, 3) == 0u);
            BOOST_TEST(at(cx + tg::CELL_TEXELS - 1, cy + i, 3) == 0u);
        }
        // Blades (colored) above the root, the shadow (dark, half opaque) right of them; more lit pixels on the left
        // half of the clump than dark ones (light from the front left), dark gaps near the root
        unsigned blades = 0, shadowRight = 0, shadowLeft = 0;
        double bladeLumaLow = 0., bladeLumaHigh = 0.;
        unsigned nLow = 0, nHigh = 0;
        const auto rootX = static_cast<unsigned>(tg::ROOT_PX[0] * tg::TEXELS_PER_PX);
        const auto rootY = static_cast<unsigned>(tg::ROOT_PX[1] * tg::TEXELS_PER_PX);
        for(unsigned y = 0; y < tg::CELL_TEXELS; y++)
        {
            for(unsigned x = 0; x < tg::CELL_TEXELS; x++)
            {
                const unsigned a = at(cx + x, cy + y, 3);
                if(a < 40)
                    continue;
                const float luma =
                  (0.299f * at(cx + x, cy + y, 0) + 0.587f * at(cx + x, cy + y, 1) + 0.114f * at(cx + x, cy + y, 2))
                  / static_cast<float>(a);
                if(luma < 0.04f)
                {
                    if(x > rootX + 4)
                        shadowRight++;
                    else if(x + 4 < rootX)
                        shadowLeft++;
                    continue;
                }
                if(a > 200)
                {
                    blades++;
                    if(y + 8 >= rootY && y < rootY)
                    {
                        bladeLumaLow += luma;
                        nLow++;
                    } else if(y + 24 < rootY)
                    {
                        bladeLumaHigh += luma;
                        nHigh++;
                    }
                }
            }
        }
        BOOST_TEST(blades > 60u, "variant " << v);
        BOOST_TEST(shadowRight > 3u * std::max(shadowLeft, 1u), "variant " << v);
        if(nLow > 10 && nHigh > 10)
            BOOST_TEST(bladeLumaLow / nLow < bladeLumaHigh / nHigh, "variant " << v);
    }
    // The same atlas on every call
    BOOST_TEST(&tg::getAtlas() == &atlas);
}

BOOST_AUTO_TEST_CASE(QuadsAndShaders)
{
    std::vector<tg::Clump> clumps;
    tg::addClumps(clumps, 1, {{tg::NodeGrass{1.f, 0.f}, tg::NodeGrass{1.f, 0.f}, tg::NodeGrass{1.f, 0.f}}});
    BOOST_TEST_REQUIRE(!clumps.empty());
    std::vector<tg::Vertex> v;
    tg::appendQuad(v, clumps[0], 100.f, 50.f, 0.f, 1.f, 1.f);
    BOOST_TEST_REQUIRE(v.size() == 4u);
    const float s = clumps[0].scale;
    // The root sits at ROOT_PX of the cell; the wind moves only the top
    BOOST_TEST(std::abs(v[0].x - (100.f - tg::ROOT_PX[0] * s)) < 1e-4f);
    BOOST_TEST(std::abs(v[0].y - (50.f - tg::ROOT_PX[1] * s)) < 1e-4f);
    BOOST_TEST(std::abs(v[3].x - v[0].x - tg::CELL_PX * s) < 1e-4f);
    std::vector<tg::Vertex> w;
    tg::appendQuad(w, clumps[0], 100.f, 50.f, 0.05f, 1.f, 1.f);
    BOOST_TEST(w[0].x > v[0].x);
    BOOST_TEST(w[2].x == v[2].x);
    BOOST_TEST(w[3].y == v[3].y);
    // Two programs with the same vertex shader: the clumps from the atlas and their tint on the ground
    const glslTest::Interface vs = glslTest::parse(tg::getVertexShader()),
                              fs = glslTest::parse(tg::getFragmentShader());
    const glslTest::Interface tint = glslTest::parse(tg::getTintFragmentShader());
    for(const glslTest::Interface* stage : {&vs, &fs, &tint})
        BOOST_TEST(stage->version == glslTest::MOD_VERSION);
    BOOST_TEST(glslTest::getLinkErrors(vs, fs).empty(), boost::test_tools::per_element());
    BOOST_TEST(glslTest::getLinkErrors(vs, tint).empty(), boost::test_tools::per_element());
    BOOST_TEST(fs.getUniformNames() == (std::set<std::string>{"uAtlas", "uDryTone", "uShadeScale", "uTone"}),
               boost::test_tools::per_element());
    BOOST_TEST(tint.getUniformNames() == (std::set<std::string>{"uShadeScale", "uShare", "uTintColor"}),
               boost::test_tools::per_element());
    // The tint fades near the game as the clumps do
    BOOST_TEST_REQUIRE(tint.constants.count("FREE_LOW") == 1u);
    BOOST_TEST_REQUIRE(tint.constants.count("FREE_HIGH") == 1u);
    BOOST_TEST(static_cast<float>(tint.constants.at("FREE_LOW")) == tg::FREE_LOW);
    BOOST_TEST(static_cast<float>(tint.constants.at("FREE_HIGH")) == tg::FREE_HIGH);
    BOOST_TEST(tint.uses("smoothstep"));
    BOOST_TEST(tg::getFreeFade(tg::FREE_LOW) == 0.f);
    BOOST_TEST(tg::getFreeFade(tg::FREE_HIGH) == 1.f);
    BOOST_TEST(tg::getFreeFade(0.75f) == 0.5f, boost::test_tools::tolerance(1e-5f));
    // Shown only with the ground decoration and a stage (in the tests: no world look, so never)
    tg::setStage(2);
    BOOST_TEST(!tg::isShown(graphicsMod::frame::current()));
    tg::setStage(tg::DEFAULT_STAGE);
}

BOOST_AUTO_TEST_CASE(GrowsAroundObjects)
{
    using tg::Obstacle;
    // Heights of the blades per variant from the atlas: tussocks and seed heads 9 to 19 world pixels, herbs lower; the
    // shadow on the ground to the right does not count
    for(unsigned v = 0; v < tg::NUM_VARIANTS; v++)
    {
        const auto& h = tg::getVariantHeights(v);
        const float top = *std::max_element(h.begin(), h.end());
        BOOST_TEST_INFO("variant " << v);
        BOOST_TEST(top > 6.f);
        BOOST_TEST(top < tg::ROOT_PX[1]);
        if(tg::getVariantKind(v) == tg::Kind::Tussock)
            BOOST_TEST(top > 9.f);
        // (no blade at the far right of the cell, only the shadow)
        BOOST_TEST(h.back() == 0.f);
    }
    tg::Clump clump{0, 0.3f, 0.3f, 0, 1.f, 0.f, 1.f, 0.f, 1.f, 0};
    const std::array<Obstacle, 6> kinds = {
      {Obstacle::Tree, Obstacle::Small, Obstacle::Medium, Obstacle::Large, Obstacle::Stone, Obstacle::Field}};
    // No object: as it is
    BOOST_TEST(tg::getScaleAtObstacle(clump, Obstacle::None, 0.f, 1.f) == 1.f);
    for(const Obstacle kind : kinds)
    {
        const tg::Footprint f = tg::getFootprint(kind);
        BOOST_TEST_INFO("kind " << static_cast<unsigned>(kind));
        // On the foot: none
        BOOST_TEST(tg::getScaleAtObstacle(clump, kind, 0.f, 0.f) == 0.f);
        BOOST_TEST(tg::getScaleAtObstacle(clump, kind, 0.f, f.ry - 0.1f) == 0.f);
        // Right in front of the foot: none, far in front, beside or behind it: as it is
        BOOST_TEST(tg::getScaleAtObstacle(clump, kind, 0.f, f.ry + 1.f) == 0.f);
        BOOST_TEST(tg::getScaleAtObstacle(clump, kind, 0.f, f.ry + tg::CELL_PX) == 1.f);
        BOOST_TEST(tg::getScaleAtObstacle(clump, kind, f.rx + f.bodyHalfWidth + tg::CELL_PX, 3.f) == 1.f);
        BOOST_TEST(tg::getScaleAtObstacle(clump, kind, 0.f, -f.ry - 1.f) == 1.f);
        // Taller the further in front
        float last = 0.f;
        for(float dy = f.ry; dy < f.ry + tg::CELL_PX; dy += 0.5f)
        {
            const float s = tg::getScaleAtObstacle(clump, kind, 0.f, dy);
            BOOST_TEST(s >= last);
            last = s;
        }
        // Wherever it grows in front of the object, the top of its blades stays below the outline of the object
        for(unsigned v : {0u, 5u, 9u, 13u})
        {
            clump.variant = v;
            const auto& h = tg::getVariantHeights(v);
            for(float dy = 0.25f; dy < 30.f; dy += 0.5f)
            {
                for(float dx = -40.f; dx < 40.f; dx += 0.5f)
                {
                    const float s = tg::getScaleAtObstacle(clump, kind, dx, dy);
                    if(s <= 0.f)
                        continue;
                    BOOST_TEST(s >= tg::OBSTACLE_MIN_SHARE);
                    for(unsigned c = 0; c < tg::CELL_COLUMNS; c++)
                    {
                        const float x = dx + s * (static_cast<float>(c) + 0.5f - tg::ROOT_PX[0]);
                        float bottom;
                        if(std::abs(x) < f.rx)
                            bottom = f.ry * std::sqrt(1.f - (x / f.rx) * (x / f.rx));
                        else if(std::abs(x) < f.bodyHalfWidth)
                            bottom = -f.bodyHeight;
                        else
                            continue;
                        if(h[c] > 0.f && dy > bottom)
                            BOOST_TEST(dy - s * h[c] >= bottom,
                                       "v " << v << " dx " << dx << " dy " << dy << " c " << c);
                    }
                }
            }
        }
        clump.variant = 0;
    }
}

BOOST_AUTO_TEST_CASE(ScalesAtObjectsKeptOverFrames)
{
    using tg::Obstacle;
    // The smallest scale over the objects on the corners, none without objects
    const tg::Clump clump{0, 0.3f, 0.3f, 0, 1.f, 0.f, 1.f, 0.f, 1.f, 0};
    const float ry = tg::getFootprint(Obstacle::Tree).ry;
    tg::CornerObstacles at{};
    BOOST_TEST(tg::getScaleAtCorners(clump, at) == 1.f);
    at.obstacles = {{Obstacle::None, Obstacle::Tree, Obstacle::Tree}};
    at.dy = {{0.f, ry + 3.f, ry + tg::CELL_PX}};
    const float inFront = tg::getScaleAtObstacle(clump, Obstacle::Tree, 0.f, ry + 3.f);
    BOOST_TEST(inFront < 1.f);
    BOOST_TEST(tg::getScaleAtCorners(clump, at) == inFront);
    // Kept: the same as fitted in every frame, fitted again when an object or a distance changed
    graphicsMod::clumpScales::ClumpScales scales(2, tg::Profile::Meadow);
    for(unsigned frame = 0; frame < 3; frame++)
        BOOST_TEST(scales.get(1, clump, at) == inFront);
    tg::CornerObstacles moved = at;
    moved.dy[1] = ry + 1.f;
    BOOST_TEST(!moved.isSame(at));
    BOOST_TEST(scales.get(1, clump, moved) == tg::getScaleAtCorners(clump, moved));
    tg::CornerObstacles felled = at;
    felled.obstacles[1] = Obstacle::None;
    BOOST_TEST(scales.get(1, clump, felled) == 1.f);
    BOOST_TEST(scales.get(1, clump, at) == inFront);
    // Each clump keeps its own
    BOOST_TEST(scales.get(0, clump, felled) == 1.f);
    BOOST_TEST(scales.get(1, clump, at) == inFront);
}

BOOST_AUTO_TEST_SUITE_END()
