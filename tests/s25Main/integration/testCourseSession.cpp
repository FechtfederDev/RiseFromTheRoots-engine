// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "PointOutput.h"
#include "WindowManager.h"
#include "controls/ctrlTextButton.h"
#include "desktops/dskGameInterface.h"
#include "driver/MouseCoords.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/course/CourseSession.h"
#include "graphicsMod/course/CourseWindow.h"
#include "graphicsMod/course/GameCourse.h"
#include "graphicsMod/ui/UiFont.h"
#include "graphicsMod/ui/UiTheme.h"
#include "ingameWindows/iwVictory.h"
#include "mockupDrivers/MockupVideoDriver.h"
#include "uiHelper/uiHelpers.hpp"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/WorldFixture.h"
#include "gameData/const_gui_ids.h"
#include "rttr/test/TmpFolder.hpp"
#include <boost/filesystem/operations.hpp>
#include <boost/test/unit_test.hpp>
#include <test/testConfig.h>

namespace gc = graphicsMod::gameCourse;
namespace reg = graphicsMod::reg;
namespace uiFont = graphicsMod::uiFont;

namespace {
struct DesktopMock : public dskGameInterface
{
    DesktopMock(std::shared_ptr<Game> game) : dskGameInterface(std::move(game), std::shared_ptr<NWFInfo>(), 0, false) {}
    void msgPaintBefore() override {}
    void msgPaintAfter() override {}
};

/// A game of two players with the new interface and the review of the game chosen
struct SessionFixture : uiHelper::Fixture
{
    WorldFixture<CreateEmptyWorld, 2> worldFixture;
    rttr::test::TmpFolder folder;
    dskGameInterface* desktop = nullptr;

    SessionFixture()
    {
        reg::set(reg::Key::ui_theme, 1);
        reg::set(reg::Key::victory_review, 1);
        graphicsMod::uiTheme::setShown(true);
    }
    ~SessionFixture()
    {
        // The desktop refers to the world, which ends before the window manager
        uiHelper::initGUITests();
        graphicsMod::uiTheme::setShown(true);
        reg::set(reg::Key::ui_theme, -1);
        reg::set(reg::Key::victory_review, -1);
    }
    void openGame()
    {
        desktop =
          static_cast<dskGameInterface*>(WINDOWMANAGER.switchTo(std::make_unique<DesktopMock>(worldFixture.game)));
        WINDOWMANAGER.draw();
    }
    gc::CourseWindow* findReview() const
    {
        return dynamic_cast<gc::CourseWindow*>(WINDOWMANAGER.findNonModalWindow(CGI_VICTORY));
    }
    bool hasOldWindow() const { return dynamic_cast<iwVictory*>(WINDOWMANAGER.findNonModalWindow(CGI_VICTORY)); }
};

void click(gc::CourseWindow& window, const Position& pos)
{
    MouseCoords mc(pos);
    mc.ldown = true;
    BOOST_TEST_REQUIRE(window.msgLeftDown(mc));
    mc.ldown = false;
    window.msgLeftUp(mc);
}

Position getCentre(const Rect& rect)
{
    return Position((rect.left + rect.right) / 2, (rect.top + rect.bottom) / 2);
}
} // namespace

BOOST_AUTO_TEST_SUITE(CourseSessionSuite)

BOOST_FIXTURE_TEST_CASE(TheVictoryOpensTheReview, SessionFixture)
{
    openGame();
    for(unsigned i = 0; i < 300; ++i)
        worldFixture.game->runGF();
    desktop->GI_Winner(0);
    gc::CourseWindow* window = findReview();
    BOOST_TEST_REQUIRE(window);
    BOOST_TEST((window->getTab() == gc::CourseWindow::Tab::Map));
    BOOST_TEST(window->isPlaying());

    const gc::Layout layout = window->getCurrentLayout();
    click(*window, getCentre(layout.tabs[1]));
    BOOST_TEST((window->getTab() == gc::CourseWindow::Tab::Statistics));
    click(*window, getCentre(layout.tabs[0]));
    BOOST_TEST((window->getTab() == gc::CourseWindow::Tab::Map));

    // A click into the chart chooses the time there and stops
    click(*window, Position(layout.chart.left, getCentre(layout.chart).y));
    BOOST_TEST(!window->isPlaying());
    const unsigned start = window->getShownGF();
    click(*window, getCentre(layout.chart));
    BOOST_TEST(window->getShownGF() > start);
    BOOST_TEST(window->getShownGF() < start + 300u);
}

BOOST_FIXTURE_TEST_CASE(TheCourseRunsFor30SecondsAndStopsAtItsEnd, SessionFixture)
{
    openGame();
    for(unsigned i = 0; i < 300; ++i)
        worldFixture.game->runGF();
    desktop->GI_Winner(0);
    gc::CourseWindow* window = findReview();
    BOOST_TEST_REQUIRE(window);
    window->msgPaintBefore();
    const unsigned start = window->getShownGF();
    uiHelper::getVideoDriver()->tickCount_ += 15000;
    window->msgPaintBefore();
    BOOST_TEST(window->getShownGF() == start + 150u);
    // The time a chosen moment is looked at does not count
    const gc::Layout layout = window->getCurrentLayout();
    click(*window, Position(layout.chart.left, getCentre(layout.chart).y));
    uiHelper::getVideoDriver()->tickCount_ += 5000;
    window->msgPaintBefore();
    BOOST_TEST(window->getShownGF() == start);
    const auto buttons = static_cast<Window&>(*window).getCtrls<ctrlTextButton>();
    BOOST_TEST_REQUIRE(!buttons.empty());
    static_cast<Window&>(*window).msgButtonClick(buttons.front()->getID());
    BOOST_TEST(window->isPlaying());
    window->msgPaintBefore();
    uiHelper::getVideoDriver()->tickCount_ += 29000;
    window->msgPaintBefore();
    BOOST_TEST(window->isPlaying());
    uiHelper::getVideoDriver()->tickCount_ += 1001;
    window->msgPaintBefore();
    BOOST_TEST(!window->isPlaying());
    BOOST_TEST(window->getShownGF() == start + 300u);
}

BOOST_FIXTURE_TEST_CASE(WithoutTheSwitchOrTheInterfaceTheOldWindowOpens, SessionFixture)
{
    openGame();
    reg::set(reg::Key::victory_review, 0);
    desktop->GI_Winner(0);
    BOOST_TEST(!findReview());
    BOOST_TEST(hasOldWindow());
    WINDOWMANAGER.closeNow(WINDOWMANAGER.findNonModalWindow(CGI_VICTORY));

    reg::set(reg::Key::victory_review, 1);
    graphicsMod::uiTheme::setShown(false);
    desktop->GI_TeamWinner(0b11);
    BOOST_TEST(!findReview());
    BOOST_TEST(hasOldWindow());
}

BOOST_FIXTURE_TEST_CASE(ManyWinnersKeepClearOfTheTabs, SessionFixture)
{
    struct FontScope
    {
        ~FontScope() { uiFont::unload(); }
    } const fonts;
    const auto getWidth = [](const gc::FittedText& line) {
        return graphicsMod::uiTheme::getLabelWidth(uiFont::Face::Title, line.size, line.text).value_or(0.f);
    };
    // (the first question for a width looks for the installed fonts, the test takes those of the sources)
    getWidth(gc::fitWinnerText("", 0.f));
    BOOST_TEST_REQUIRE(uiFont::load((rttr::test::rttrBaseDir / "data" / "RTTR" / "fonts").string()));

    const gc::Layout layout = gc::getLayout(Rect(Position(0, 0), gc::getContentSize(Extent(1280, 800))), 1.f);
    const auto room = static_cast<float>(layout.winners.getSize().x);
    const std::string one = "The winner: Octavianus";
    const gc::FittedText oneLine = gc::fitWinnerText(one, room);
    BOOST_TEST(oneLine.text == one);

    // Names that only fit smaller stay complete
    const std::string four = "The winners: Octavianus, Cleopatra, Hannibal Barcas and Vercingetorix";
    const gc::FittedText fourLine = gc::fitWinnerText(four, 0.9f * getWidth({four, oneLine.size}));
    BOOST_TEST(fourLine.text == four);
    BOOST_TEST(fourLine.size < oneLine.size);

    std::string seven = "The winners: ";
    for(unsigned i = 0; i < 7; ++i)
        seven += "Imperator Caesar Augustus, ";
    const gc::FittedText sevenLine = gc::fitWinnerText(seven, room);
    BOOST_TEST(sevenLine.text.size() < seven.size());
    BOOST_TEST(sevenLine.text.substr(sevenLine.text.size() - 3) == "...");
    BOOST_TEST(getWidth(sevenLine) > 0.f);
    BOOST_TEST(getWidth(sevenLine) <= room);
}

BOOST_FIXTURE_TEST_CASE(TheRecordIsKeptBesideTheSavegame, SessionFixture)
{
    openGame();
    const boost::filesystem::path savegame = folder / "game.sav";
    desktop->CI_GameSaved(savegame);
    gc::Course course;
    BOOST_TEST_REQUIRE(gc::loadFile(course, gc::getFilePath(savegame)));
    BOOST_TEST(course.counts.size() == 2u);
}

BOOST_FIXTURE_TEST_CASE(NoRecordWithoutTheSwitch, SessionFixture)
{
    const boost::filesystem::path savegame = folder / "game.sav";
    reg::set(reg::Key::victory_review, 0);
    openGame();
    desktop->CI_GameSaved(savegame);
    reg::set(reg::Key::victory_review, 1);
    reg::set(reg::Key::ui_theme, 0);
    desktop->CI_GameSaved(savegame);
    BOOST_TEST(!boost::filesystem::exists(gc::getFilePath(savegame)));
}

BOOST_AUTO_TEST_SUITE_END()
