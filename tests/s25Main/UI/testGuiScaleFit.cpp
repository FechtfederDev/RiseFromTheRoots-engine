// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PointOutput.h"
#include "drivers/VideoDriverWrapper.h"
#include "mockupDrivers/MockupVideoDriver.h"
#include "uiHelper/uiHelpers.hpp"
#include <boost/test/unit_test.hpp>

// A GUI scale chosen for 4K (e.g. 250%) shrank the GUI of a small window (Steam Deck 1280x800) below 640x480. The game
// interface had no frame then and crashed on the first paint. The real paint of the game interface does not run in
// this test environment; the missing frame itself is tested in the game (window of 600x400).
BOOST_AUTO_TEST_SUITE(GuiScaleFit)

BOOST_AUTO_TEST_CASE(LargeGuiScaleIsFittedToSmallWindows)
{
    auto* driver = uiHelper::getVideoDriver();
    for(const auto size : {VideoMode(1280, 800), VideoMode(1280, 720), VideoMode(1024, 600)})
    {
        driver->createScreen("", size, DisplayMode::Windowed);
        driver->setGuiScalePercent(250);
        const Extent guiSize = driver->getRenderSize();
        BOOST_TEST(guiSize.x >= 640u);
        BOOST_TEST(guiSize.y >= 480u);
        BOOST_TEST(driver->getGuiScale().percent() < 250u);
        BOOST_TEST(driver->getGuiScale().percent() > 100u);
        // largest scale that keeps the minimum
        const GuiScale oneMore(driver->getGuiScale().percent() + 1);
        const Extent tooSmall = oneMore.screenToView<Extent>(Extent(size.width, size.height));
        BOOST_TEST((tooSmall.x < 640u || tooSmall.y < 480u));
    }
    BOOST_TEST(driver->getGuiScale().percent() == 125u); // 1024x600: 600 / 480

    // Back in a large window the requested scale applies again
    driver->resizeScreen(VideoMode(3840, 2160), DisplayMode::Windowed);
    BOOST_TEST(driver->getGuiScale().percent() == 250u);
    BOOST_TEST(driver->getRenderSize() == Extent(1536, 864));
    driver->resizeScreen(VideoMode(1280, 800), DisplayMode::Windowed);
    BOOST_TEST(driver->getGuiScale().percent() == 166u);
    BOOST_TEST(driver->getRenderSize() == Extent(771, 482));
    driver->resizeScreen(VideoMode(800, 600), DisplayMode::Windowed);
    driver->setGuiScalePercent(100);
}

BOOST_AUTO_TEST_CASE(ScalesThatFitAreUnchanged)
{
    auto* driver = uiHelper::getVideoDriver();
    driver->createScreen("", VideoMode(3840, 2160), DisplayMode::Windowed);
    for(const unsigned percent : {50u, 100u, 165u, 250u, 300u, 337u})
    {
        driver->setGuiScalePercent(percent);
        BOOST_TEST(driver->getGuiScale().percent() == percent);
    }
    // 1280x800 at 165% stays (776x485), the smallest window never goes below 100%
    driver->resizeScreen(VideoMode(1280, 800), DisplayMode::Windowed);
    driver->setGuiScalePercent(165);
    BOOST_TEST(driver->getGuiScale().percent() == 165u);
    driver->resizeScreen(VideoMode(600, 400), DisplayMode::Windowed);
    BOOST_TEST(driver->getGuiScale().percent() == 100u);
    driver->resizeScreen(VideoMode(800, 600), DisplayMode::Windowed);
    driver->setGuiScalePercent(100);
}

BOOST_AUTO_TEST_CASE(RecommendedScaleIsFittedToo)
{
    auto* driver = uiHelper::getVideoDriver();
    driver->createScreen("", VideoMode(800, 600), DisplayMode::Windowed);
    driver->setGuiScalePercent(0);
    // High DPI: a window of 640x400 points with 1280x800 pixels recommends 200%
    driver->setNewSize(VideoMode(640, 400), Extent(1280, 800));
    BOOST_TEST(driver->getGuiScaleRange().recommendedPercent == 200u);
    BOOST_TEST(driver->getGuiScale().percent() == 166u);
    BOOST_TEST(driver->getRenderSize().y >= 480u);
    driver->resizeScreen(VideoMode(800, 600), DisplayMode::Windowed);
    driver->setGuiScalePercent(100);
}

BOOST_AUTO_TEST_SUITE_END()
