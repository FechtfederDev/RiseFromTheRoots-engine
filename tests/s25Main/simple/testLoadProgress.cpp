// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/core/LoadProgress.h"
#include <boost/test/unit_test.hpp>
#include <limits>
#include <sstream>
#include <thread>

namespace progress = graphicsMod::loadProgress;
using progress::Clock;
using progress::Part;
using namespace std::chrono_literals;

namespace {
constexpr float TOLERANCE = 1e-4f;

/// The last loading: 100 ms of archives, 300 HD textures of 2 ms each, 100 ms of packing and 200 ms for the world
progress::Durations lastLoading()
{
    progress::Durations d;
    d.ms = {100.f, 600.f, 100.f, 200.f};
    d.numHdUnits = 300;
    d.msPerHdUnit = 2.f;
    return d;
}

const Clock::time_point START{};
} // namespace

BOOST_AUTO_TEST_SUITE(LoadProgress)

BOOST_AUTO_TEST_CASE(EachPartFillsItsShareOfTheLastLoading)
{
    progress::Tracker tracker(lastLoading(), START);
    BOOST_TEST(tracker.getFraction() == 0.f);
    tracker.enter(Part::Archives, START);
    BOOST_TEST(tracker.getFraction() == 0.f);
    tracker.enter(Part::HdTextures, START);
    BOOST_TEST(tracker.getFraction() == 0.1f, boost::test_tools::tolerance(TOLERANCE));
    tracker.count(0, 300);
    BOOST_TEST(tracker.getFraction() == 0.1f, boost::test_tools::tolerance(TOLERANCE));
    tracker.count(150, 300);
    BOOST_TEST(tracker.getFraction() == 0.4f, boost::test_tools::tolerance(TOLERANCE));
    tracker.enter(Part::Packing, START);
    BOOST_TEST(tracker.getFraction() == 0.7f, boost::test_tools::tolerance(TOLERANCE));
    tracker.enter(Part::World, START);
    BOOST_TEST(tracker.getFraction() == 0.8f, boost::test_tools::tolerance(TOLERANCE));
    BOOST_TEST(!tracker.isFinished());
    tracker.finish(START);
    BOOST_TEST(tracker.isFinished());
    BOOST_TEST(tracker.getFraction() == 1.f);
    BOOST_TEST(!tracker.getPart().has_value());
}

BOOST_AUTO_TEST_CASE(MoreHdTexturesTakeLongerAndTheBarNeverGoesBack)
{
    progress::Tracker tracker(lastLoading(), START);
    tracker.enter(Part::HdTextures, START);
    const float before = tracker.getFraction();
    // Twice the textures of the last loading: the part expects 1200 ms, the bar waits until it is passed again
    tracker.count(0, 600);
    BOOST_TEST(tracker.getFraction() == before);
    tracker.count(300, 600);
    BOOST_TEST(tracker.getFraction() == 700.f / 1600.f, boost::test_tools::tolerance(TOLERANCE));
    float last = tracker.getFraction();
    for(unsigned done = 300; done <= 600; done += 50)
    {
        tracker.count(done, 600);
        BOOST_TEST(tracker.getFraction() >= last);
        last = tracker.getFraction();
    }
    BOOST_TEST(last < 1.f);
}

BOOST_AUTO_TEST_CASE(WithoutHdTexturesTheirShareGoesToTheOtherParts)
{
    progress::Tracker tracker(lastLoading(), START);
    tracker.enter(Part::Archives, START);
    tracker.enter(Part::HdTextures, START);
    tracker.enter(Part::Packing, START);
    BOOST_TEST(tracker.getFraction() == 100.f / 400.f, boost::test_tools::tolerance(TOLERANCE));
    tracker.enter(Part::World, START);
    BOOST_TEST(tracker.getFraction() == 200.f / 400.f, boost::test_tools::tolerance(TOLERANCE));
}

BOOST_AUTO_TEST_CASE(AnEarlierPartOrAReportAfterTheEndChangesNothing)
{
    progress::Tracker tracker(lastLoading(), START);
    tracker.enter(Part::Packing, START);
    const float fraction = tracker.getFraction();
    tracker.enter(Part::Archives, START);
    BOOST_TEST((tracker.getPart() == Part::Packing));
    // Counts belong to the HD textures only
    tracker.count(10, 20);
    BOOST_TEST(tracker.getFraction() == fraction);
    tracker.finish(START);
    tracker.enter(Part::World, START);
    BOOST_TEST(tracker.getFraction() == 1.f);
    BOOST_TEST(!tracker.getPart().has_value());
}

BOOST_AUTO_TEST_CASE(MeasuresTheTimeOfEachPartAndOfAnHdTexture)
{
    progress::Tracker tracker(lastLoading(), START);
    tracker.enter(Part::Archives, START);
    tracker.enter(Part::HdTextures, START + 100ms);
    tracker.count(0, 50);
    tracker.count(50, 50);
    tracker.enter(Part::Packing, START + 600ms);
    tracker.enter(Part::World, START + 650ms);
    tracker.finish(START + 1000ms);
    const progress::Durations& d = tracker.getMeasured();
    BOOST_TEST(d.at(Part::Archives) == 100.f, boost::test_tools::tolerance(TOLERANCE));
    BOOST_TEST(d.at(Part::HdTextures) == 500.f, boost::test_tools::tolerance(TOLERANCE));
    BOOST_TEST(d.at(Part::Packing) == 50.f, boost::test_tools::tolerance(TOLERANCE));
    BOOST_TEST(d.at(Part::World) == 350.f, boost::test_tools::tolerance(TOLERANCE));
    BOOST_TEST(d.numHdUnits == 50u);
    BOOST_TEST(d.msPerHdUnit == 10.f, boost::test_tools::tolerance(TOLERANCE));
}

BOOST_AUTO_TEST_CASE(ALoadingWithoutHdTexturesKeepsTheTimePerTextureOfTheLastOne)
{
    progress::Tracker tracker(lastLoading(), START);
    tracker.enter(Part::Archives, START);
    tracker.enter(Part::HdTextures, START + 100ms);
    tracker.enter(Part::Packing, START + 101ms);
    tracker.finish(START + 200ms);
    const progress::Durations& d = tracker.getMeasured();
    BOOST_TEST(d.at(Part::HdTextures) == 1.f, boost::test_tools::tolerance(TOLERANCE));
    BOOST_TEST(d.numHdUnits == 300u);
    BOOST_TEST(d.msPerHdUnit == 2.f);
}

BOOST_AUTO_TEST_CASE(DurationsAreWrittenAndReadBack)
{
    std::stringstream text;
    progress::write(text, lastLoading());
    const std::optional<progress::Durations> d = progress::read(text);
    BOOST_TEST_REQUIRE(d.has_value());
    BOOST_TEST((d->ms == lastLoading().ms));
    BOOST_TEST(d->numHdUnits == 300u);
    BOOST_TEST(d->msPerHdUnit == 2.f);
}

BOOST_AUTO_TEST_CASE(OtherTextsAreNotRead)
{
    for(const char* text :
        {"", "rttr-loading-times 2\n", "rttr-loading-times 2\narchives 1\nhd_textures 2 3 4\npacking 5\n",
         // Textures counted instead of units of work
         "rttr-loading-times 1\narchives 1\nhd_textures 2 3 4\npacking 5\nworld 6\n",
         "rttr-loading-times 2\narchives -1\nhd_textures 2 3 4\npacking 5\nworld 6\n",
         "rttr-loading-times 2\narchives 1\nhd_textures 2 3\npacking 5\nworld 6\n",
         "rttr-loading-times 2\narchives 1\nhd_textures 2 3 4\npacking 5\nworld 6\nother 7\n"})
    {
        std::istringstream in(text);
        BOOST_TEST(!progress::read(in).has_value(), text);
    }
    std::istringstream decimals("rttr-loading-times 2\narchives 1.5\nhd_textures 2 3 0.25\npacking 5\nworld 6\n");
    const std::optional<progress::Durations> d = progress::read(decimals);
    BOOST_TEST_REQUIRE(d.has_value());
    BOOST_TEST(d->at(Part::Archives) == 1.5f);
    BOOST_TEST(d->msPerHdUnit == 0.25f);
}

BOOST_AUTO_TEST_CASE(TheDurationsOfAHeldUpLoadingAreNotRead)
{
    BOOST_TEST(progress::isPlausible(lastLoading()));
    BOOST_TEST(progress::isPlausible(progress::getDefaultDurations()));
    // A computer that slept in the middle of the loading
    for(const char* text : {"rttr-loading-times 2\narchives 1\nhd_textures 2 3 4\npacking 5\nworld 7200000\n",
                            "rttr-loading-times 2\narchives 1\nhd_textures 2 3 900000\npacking 5\nworld 6\n",
                            "rttr-loading-times 2\narchives 1e40\nhd_textures 2 3 4\npacking 5\nworld 6\n",
                            "rttr-loading-times 2\narchives nan\nhd_textures 2 3 4\npacking 5\nworld 6\n"})
    {
        std::istringstream in(text);
        BOOST_TEST(!progress::read(in).has_value(), text);
    }
    progress::Durations heldUp = lastLoading();
    heldUp.at(Part::World) = progress::MAX_PART_MS * 2.f;
    BOOST_TEST(!progress::isPlausible(heldUp));
    heldUp.at(Part::World) = std::numeric_limits<float>::infinity();
    BOOST_TEST(!progress::isPlausible(heldUp));
}

BOOST_AUTO_TEST_CASE(TheDefaultsExpectHdTexturesAtTheirTimePerUnit)
{
    const progress::Durations d = progress::getDefaultDurations();
    BOOST_TEST_REQUIRE(d.numHdUnits > 0u);
    BOOST_TEST(d.msPerHdUnit * static_cast<float>(d.numHdUnits) == d.at(Part::HdTextures),
               boost::test_tools::tolerance(TOLERANCE));
}

BOOST_AUTO_TEST_CASE(ReportsGoToTheScopeAndRedrawAtMostOnceAnInterval)
{
    progress::Tracker tracker(lastLoading(), START);
    // Outside of a scope nobody listens
    progress::enter(Part::HdTextures);
    BOOST_TEST(!tracker.getPart().has_value());

    unsigned numRedraws = 0;
    {
        const progress::Scope scope(tracker, [&numRedraws]() { ++numRedraws; });
        progress::enter(Part::HdTextures);
        BOOST_TEST((tracker.getPart() == Part::HdTextures));
        progress::count(10, 300);
        // The bar moved, but the scope began less than an interval ago
        BOOST_TEST(numRedraws == 0u);
        std::this_thread::sleep_for(progress::REDRAW_INTERVAL + 10ms);
        progress::count(20, 300);
        BOOST_TEST(numRedraws == 1u);
        progress::count(30, 300);
        BOOST_TEST(numRedraws == 1u);
        // The next report after the interval draws what was not drawn yet
        std::this_thread::sleep_for(progress::REDRAW_INTERVAL + 10ms);
        progress::count(30, 300);
        BOOST_TEST(numRedraws == 2u);
        // A report that does not move the bar does not draw it again
        std::this_thread::sleep_for(progress::REDRAW_INTERVAL + 10ms);
        progress::count(30, 300);
        BOOST_TEST(numRedraws == 2u);
    }
    progress::enter(Part::Packing);
    BOOST_TEST((tracker.getPart() == Part::HdTextures));
}

BOOST_AUTO_TEST_CASE(SlowDrawingIsDoneMoreRarely)
{
    progress::Tracker tracker(lastLoading(), START);
    // Drawing takes as long as an interval: the next one waits until drawing had its share of the time again
    constexpr auto drawTime = progress::REDRAW_INTERVAL;
    unsigned numRedraws = 0;
    const progress::Scope scope(tracker, [&numRedraws, drawTime]() {
        ++numRedraws;
        std::this_thread::sleep_for(drawTime);
    });
    progress::enter(Part::HdTextures);
    std::this_thread::sleep_for(progress::REDRAW_INTERVAL + 10ms);
    progress::count(10, 300);
    BOOST_TEST(numRedraws == 1u);
    std::this_thread::sleep_for(2 * progress::REDRAW_INTERVAL);
    progress::count(20, 300);
    BOOST_TEST(numRedraws == 1u);
    // But the bar does not stand still for longer than the longest pause
    std::this_thread::sleep_for(progress::MAX_REDRAW_PAUSE);
    progress::count(30, 300);
    BOOST_TEST(numRedraws == 2u);
}

BOOST_AUTO_TEST_CASE(ASlowFirstDrawingDoesNotHoldTheBarStill)
{
    progress::Tracker tracker(lastLoading(), START);
    // The first drawing waits for the textures made before it, the others are quick
    unsigned numRedraws = 0;
    const progress::Scope scope(tracker, [&numRedraws]() {
        if(++numRedraws == 1)
            std::this_thread::sleep_for(4 * progress::REDRAW_INTERVAL);
    });
    progress::enter(Part::HdTextures);
    std::this_thread::sleep_for(progress::REDRAW_INTERVAL + 10ms);
    progress::count(10, 300);
    BOOST_TEST(numRedraws == 1u);
    std::this_thread::sleep_for(progress::MAX_REDRAW_PAUSE + 10ms);
    progress::count(20, 300);
    BOOST_TEST(numRedraws == 2u);
    // Quick drawings are done once an interval again
    std::this_thread::sleep_for(progress::REDRAW_INTERVAL + 10ms);
    progress::count(30, 300);
    BOOST_TEST(numRedraws == 3u);
}

BOOST_AUTO_TEST_SUITE_END()
