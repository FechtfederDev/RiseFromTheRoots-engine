// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Loader.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/wind/TreePace.h"
#include "network/GameClient.h"
#include "ogl/glSmartBitmap.h"
#include "s25util/colors.h"
#include <boost/test/unit_test.hpp>
#include <array>
#include <cmath>

namespace treePace = graphicsMod::treePace;
namespace reg = graphicsMod::reg;
using treePace::NUM_FRAMES;
using treePace::NUM_STEPS;
using treePace::STEPS_PER_FRAME;

namespace {
/// Tolerance of a position in the sway in frames
constexpr float TOLERANCE = 1e-4f;
/// Most in-between images of a frame (hdAssets::MAX_IN_BETWEEN + 1)
constexpr unsigned MAX_NUM_IN_BETWEEN = 8;
/// Nodes and tree types to compare with the original
constexpr unsigned NUM_NODES = 8;
constexpr unsigned NUM_TREE_TYPES = 9;

/// Position in the sway the blend shows in frames (0 .. NUM_FRAMES): the frame below moved by the share of the one
/// above towards it
float positionOf(const treePace::Blend& blend)
{
    const bool isAboveNext = blend.above == (blend.below + 1) % NUM_FRAMES;
    const float position = static_cast<float>(blend.below) + (isAboveNext ? blend.aboveShare : -blend.aboveShare);
    return position < 0.f ? position + static_cast<float>(NUM_FRAMES) : position;
}

struct SwitchFixture
{
    SwitchFixture() { reg::resetToDefaults(); }
    ~SwitchFixture() { reg::resetToDefaults(); }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(TreePaceSuite, SwitchFixture)

BOOST_AUTO_TEST_CASE(TheSharesOfTheCrossfadeNeverJump)
{
    // (the blend itself changes the places of its frames at the half share)
    constexpr float STEP_SHARE = 1.f / static_cast<float>(STEPS_PER_FRAME);
    for(unsigned step = 0; step < NUM_STEPS; step++)
    {
        const treePace::Blend now = treePace::getBlend(step), next = treePace::getBlend((step + 1) % NUM_STEPS);
        float sum = 0.f;
        for(unsigned frame = 0; frame < NUM_FRAMES; frame++)
        {
            const float share = treePace::getFadeShare(now, frame);
            BOOST_TEST_REQUIRE(std::abs(treePace::getFadeShare(next, frame) - share) < STEP_SHARE + TOLERANCE, step);
            sum += share;
        }
        BOOST_TEST_REQUIRE(std::abs(sum - 1.f) < TOLERANCE, step);
    }
}

BOOST_AUTO_TEST_CASE(BlendFollowsTheSwayWithoutJumps)
{
    for(unsigned step = 0; step < NUM_STEPS; step++)
    {
        const treePace::Blend blend = treePace::getBlend(step);
        BOOST_TEST_REQUIRE((blend.below < NUM_FRAMES && blend.above < NUM_FRAMES));
        BOOST_TEST((blend.aboveShare >= 0.f && blend.aboveShare <= 0.5f), step);
        // The frames are neighbours, the frame of the step is one of them
        const unsigned frame = step / STEPS_PER_FRAME;
        BOOST_TEST(((blend.below == frame) != (blend.above == frame)), step);
        const float expected = static_cast<float>(step) / static_cast<float>(STEPS_PER_FRAME);
        BOOST_TEST(std::abs(positionOf(blend) - expected) < TOLERANCE, step);
    }
}

BOOST_AUTO_TEST_CASE(FrameOfTheOriginalIsShownAloneAtItsStart)
{
    for(unsigned frame = 0; frame < NUM_FRAMES; frame++)
    {
        const treePace::Blend blend = treePace::getBlend(frame * STEPS_PER_FRAME);
        BOOST_TEST(blend.below == frame);
        BOOST_TEST(blend.aboveShare == 0.f);
        for(unsigned numInBetween = 1; numInBetween <= MAX_NUM_IN_BETWEEN; numInBetween++)
            BOOST_TEST(treePace::getInBetween(frame * STEPS_PER_FRAME, numInBetween) == 0u);
    }
}

BOOST_AUTO_TEST_CASE(InBetweenImagesShareTheWayEvenly)
{
    for(unsigned numInBetween = 1; numInBetween <= MAX_NUM_IN_BETWEEN; numInBetween++)
    {
        std::array<unsigned, MAX_NUM_IN_BETWEEN> stepsPerImage{};
        unsigned last = 0;
        for(unsigned step = 0; step < STEPS_PER_FRAME; step++)
        {
            const unsigned inBetween = treePace::getInBetween(step, numInBetween);
            BOOST_TEST_REQUIRE(inBetween < numInBetween);
            // The images come in their order
            BOOST_TEST(inBetween >= last);
            last = inBetween;
            stepsPerImage[inBetween]++;
            // Every frame the same
            BOOST_TEST(treePace::getInBetween(step + (3 * STEPS_PER_FRAME), numInBetween) == inBetween);
        }
        for(unsigned inBetween = 0; inBetween < numInBetween; inBetween++)
            BOOST_TEST(stepsPerImage[inBetween] == STEPS_PER_FRAME / numInBetween);
    }
}

BOOST_AUTO_TEST_CASE(FrameOfTheStepIsThatOfTheOriginal)
{
    for(unsigned type = 0; type < NUM_TREE_TYPES; type++)
    {
        for(unsigned y = 0; y < NUM_NODES; y++)
        {
            for(unsigned x = 0; x < NUM_NODES; x++)
            {
                // As noTree::Draw chooses the frame
                const unsigned original =
                  GAMECLIENT.getGlobalAnimation(NUM_FRAMES, static_cast<unsigned char>(7 - x % 2),
                                                static_cast<unsigned char>(3 + y % 3), x * y * 10 * type);
                const unsigned step = treePace::getStep(x, y, type);
                BOOST_TEST_REQUIRE(step < NUM_STEPS);
                BOOST_TEST(step / STEPS_PER_FRAME == original);
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(TreesWithoutHdImagesAreDrawnAsInTheOriginal)
{
    reg::set(reg::Key::tree_smooth, 1);
    glSmartBitmap& frame = LOADER.tree_cache[0][3];
    glSmartBitmap other;
    // Outside of a tree nothing changes
    BOOST_TEST(!treePace::draw(frame, DrawPoint(0, 0), COLOR_WHITE, 0));
    // Without HD graphics neither
    const treePace::TreeScope tree(MapPoint(2, 3));
    BOOST_TEST(!treePace::isOn());
    BOOST_TEST(!treePace::draw(frame, DrawPoint(0, 0), COLOR_WHITE, 0));
    BOOST_TEST(!treePace::draw(other, DrawPoint(0, 0), COLOR_WHITE, 0));
}

BOOST_AUTO_TEST_CASE(OnlyTheFrameBelowShowsTheShadowOfTheOriginal)
{
    // Drawn alone or as the frame below of a blend, a frame shows its shadow
    BOOST_TEST(treePace::showsOriginalShadow(1.f));
    // The frame above never does at any step of the sway: no second shadow over the first
    for(unsigned step = 0; step < NUM_STEPS; step++)
    {
        const treePace::Blend blend = treePace::getBlend(step);
        if(blend.aboveShare > 0.f)
            BOOST_TEST(!treePace::showsOriginalShadow(blend.aboveShare), step);
    }
}

BOOST_AUTO_TEST_SUITE_END()
