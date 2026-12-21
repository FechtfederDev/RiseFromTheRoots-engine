// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/Register.h"
#include "graphicsMod/millsails/MillSails.h"
#include "ogl/glArchivItem_Bitmap_Raw.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <cmath>

namespace millSails = graphicsMod::millSails;
using millSails::SailPosition;

namespace {
/// Image of the sails standing still (the last image of a quarter turn)
constexpr unsigned STANDING_FRAME = millSails::NUM_SAIL_FRAMES - 1;
/// Steps of the work animation in which the original turns the sails (frame (step + 4) % 8)
constexpr unsigned FIRST_TURNING_STEP = 4;
constexpr unsigned LAST_TURNING_STEP = 115;
/// Fraction of a step to sample the turn with
constexpr float SAMPLE = 1.f / 16.f;

/// Position of the sails within a quarter turn in images (0 .. NUM_SAIL_FRAMES)
float imageOf(const SailPosition& pos)
{
    return static_cast<float>(pos.frame) + pos.fraction;
}

/// Images the sails turned from the image `from` to the image `to` of a quarter turn (the shorter way)
float turned(const float from, const float to)
{
    constexpr auto frames = static_cast<float>(millSails::NUM_SAIL_FRAMES);
    float result = to - from;
    if(result < -frames / 2)
        result += frames;
    else if(result > frames / 2)
        result -= frames;
    return result;
}

/// Images the sails turn during the whole work at the stage, with the largest turn between two samples
struct Turn
{
    float images = 0.f;
    float largestStep = 0.f;
    float smallestStep = 1e9f;
};
Turn measureTurn(const unsigned stage)
{
    Turn result;
    float last = imageOf(millSails::getPosition(0.f, stage));
    for(float step = SAMPLE; step <= static_cast<float>(millSails::WORK_STEPS); step += SAMPLE)
    {
        const float now = imageOf(millSails::getPosition(step, stage));
        const float delta = turned(last, now);
        result.images += delta;
        result.largestStep = std::max(result.largestStep, delta);
        result.smallestStep = std::min(result.smallestStep, delta);
        last = now;
    }
    return result;
}

/// Bitmaps standing in for the images of the turning sails of one nation
struct NationSails
{
    std::array<glArchivItem_Bitmap_Raw, millSails::NUM_SAIL_FRAMES> sails, shadows;

    millSails::SailImages images()
    {
        millSails::SailImages result;
        for(unsigned frame = 0; frame < millSails::NUM_SAIL_FRAMES; frame++)
        {
            result.sails[frame] = &sails[frame];
            result.shadows[frame] = &shadows[frame];
        }
        return result;
    }
};

struct SwitchFixture
{
    SwitchFixture() { graphicsMod::reg::resetToDefaults(); }
    ~SwitchFixture() { graphicsMod::reg::resetToDefaults(); }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(MillSailsSuite, SwitchFixture)

BOOST_AUTO_TEST_CASE(HalfTheSpeedByDefault)
{
    const graphicsMod::reg::Entry& entry = graphicsMod::reg::entry(graphicsMod::reg::Key::mill_sails_smooth);
    BOOST_TEST((entry.status == graphicsMod::reg::Status::Accepted));
    BOOST_TEST(millSails::getStage() == millSails::MAX_STAGE);
    BOOST_TEST(measureTurn(millSails::getStage()).images == measureTurn(1).images / 2.f,
               boost::test_tools::tolerance(0.01f));
}

BOOST_AUTO_TEST_CASE(SailsStandStillOutsideTheTurningSteps)
{
    for(unsigned stage = 1; stage <= millSails::MAX_STAGE; stage++)
    {
        for(const float step : {0.f, 2.f, static_cast<float>(FIRST_TURNING_STEP), static_cast<float>(LAST_TURNING_STEP),
                                118.f, static_cast<float>(millSails::WORK_STEPS)})
        {
            const SailPosition pos = millSails::getPosition(step, stage);
            BOOST_TEST(pos.frame == STANDING_FRAME);
            BOOST_TEST(pos.fraction == 0.f);
        }
    }
}

BOOST_AUTO_TEST_CASE(SailsTurnSteadilyWithoutJumps)
{
    for(unsigned stage = 1; stage <= millSails::MAX_STAGE; stage++)
    {
        const Turn turn = measureTurn(stage);
        BOOST_TEST(turn.smallestStep >= 0.f);
        BOOST_TEST(turn.largestStep < 0.1f);
        // Whole quarter turns: they stop at the image they started from
        const float quarterTurns = turn.images / static_cast<float>(millSails::NUM_SAIL_FRAMES);
        BOOST_TEST(std::abs(quarterTurns - std::round(quarterTurns)) < 0.01f);
    }
}

BOOST_AUTO_TEST_CASE(FirstStageTurnsAsFastAsTheOriginal)
{
    // The original shows one image per step: frame (step + 4) % 8
    for(unsigned step = FIRST_TURNING_STEP; step < LAST_TURNING_STEP; step++)
    {
        const SailPosition pos = millSails::getPosition(static_cast<float>(step) + 0.5f, 1);
        const float image = imageOf(pos);
        const float original = static_cast<float>((step + 4) % millSails::NUM_SAIL_FRAMES) + 0.5f;
        float diff = std::abs(image - original);
        diff = std::min(diff, millSails::NUM_SAIL_FRAMES - diff);
        BOOST_TEST(diff <= 1.f);
    }
}

BOOST_AUTO_TEST_CASE(HigherStagesTurnSlower)
{
    float previous = measureTurn(1).images;
    for(unsigned stage = 2; stage <= millSails::MAX_STAGE; stage++)
    {
        const float images = measureTurn(stage).images;
        BOOST_TEST(images < previous);
        previous = images;
    }
}

BOOST_AUTO_TEST_CASE(SailImagesKnowOnlyTheirOwnNation)
{
    NationSails own, other;
    millSails::SailImages images = own.images();
    for(unsigned frame = 0; frame < millSails::NUM_SAIL_FRAMES; frame++)
    {
        const auto sail = images.find(own.sails[frame]);
        BOOST_TEST_REQUIRE(sail.has_value());
        BOOST_TEST(sail->frame == frame);
        BOOST_TEST(!sail->isShadow);
        const auto shadow = images.find(own.shadows[frame]);
        BOOST_TEST_REQUIRE(shadow.has_value());
        BOOST_TEST(shadow->frame == frame);
        BOOST_TEST(shadow->isShadow);
        BOOST_TEST(images.get(*shadow) == &own.shadows[frame]);
        BOOST_TEST(!images.find(other.sails[frame]));
        BOOST_TEST(!images.find(other.shadows[frame]));
    }
    // Missing images are never found
    images.sails[0] = nullptr;
    BOOST_TEST(!images.find(own.sails[0]));
    BOOST_TEST(images.get({0, false}) == nullptr);
}

BOOST_AUTO_TEST_CASE(SailsLeaveTheImagesOfOtherNationsAlone)
{
    // Only the images of the miller's nation are given: no nation archive is loaded here, as for the nations that do
    // not play in a game
    NationSails own, other;
    const glArchivItem_Bitmap_Raw unrelated;
    millSails::Sails sails(own.images(), 60.f);
    for(unsigned frame = 0; frame < millSails::NUM_SAIL_FRAMES; frame++)
    {
        BOOST_TEST(!sails.replace(other.sails[frame], Position(0, 0), COLOR_WHITE));
        BOOST_TEST(!sails.replace(other.shadows[frame], Position(0, 0), COLOR_SHADOW));
    }
    BOOST_TEST(!sails.replace(unrelated, Position(0, 0), COLOR_WHITE));
    // Without HD its own sails are drawn as in the original
    BOOST_TEST(!sails.replace(own.sails[3], Position(0, 0), COLOR_WHITE));
}

BOOST_AUTO_TEST_SUITE_END()
