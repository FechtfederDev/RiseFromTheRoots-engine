// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Loader.h"
#include "PointOutput.h"
#include "RTTR_Version.h"
#include "Settings.h"
#include "WindowManager.h"
#include "controls/ctrlText.h"
#include "desktops/dskMainMenu.h"
#include "drivers/ScreenResizeEvent.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/ui/UiFooter.h"
#include "graphicsMod/ui/UiMenuTreeControls.h"
#include "graphicsMod/ui/UiTheme.h"
#include "languages.h"
#include "mockupDrivers/MockupVideoDriver.h"
#include "ogl/glFont.h"
#include "uiHelper/uiHelpers.hpp"
#include "s25util/MyTime.h"
#include "s25util/colors.h"
#include <rttr/test/LocaleResetter.hpp>
#include <boost/algorithm/string/predicate.hpp>
#include <boost/test/unit_test.hpp>
#include <array>
#include <cctype>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace reg = graphicsMod::reg;
namespace footer = graphicsMod::uiFooter;

namespace {
/// The theme shown, chosen or not for one test, back on its default after it
struct FooterFixture : uiHelper::Fixture
{
    FooterFixture() { graphicsMod::uiTheme::setShown(true); }
    ~FooterFixture() { choose(false); }
    static void choose(bool isChosen)
    {
        const reg::Entry* entry = reg::find("ui_theme");
        BOOST_TEST_REQUIRE(entry);
        reg::set(reg::keyOf(*entry), isChosen ? 1 : entry->defaultValue);
    }
};

const ctrlText* findText(const Window& desktop, const std::string& text)
{
    for(const ctrlText* ctrl : desktop.getCtrls<ctrlText>())
    {
        if(ctrl->getText() == text)
            return ctrl;
    }
    return nullptr;
}

/// Visible texts with their positions ("text at x,y"), in the order of their ids
std::vector<std::string> getVisibleTexts(const Window& desktop)
{
    std::vector<std::string> texts;
    for(const ctrlText* ctrl : desktop.getCtrls<ctrlText>())
    {
        if(ctrl->isVisible())
        {
            texts.push_back(ctrl->getText() + " at " + std::to_string(ctrl->getPos().x) + ","
                            + std::to_string(ctrl->getPos().y));
        }
    }
    return texts;
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(MenuFooterSuite, FooterFixture)

BOOST_AUTO_TEST_CASE(CopyrightYearsSpanFromTheFirstToTheLastYear)
{
    BOOST_TEST(footer::getCopyrightYears(2026, 2026) == "2026");
    BOOST_TEST(footer::getCopyrightYears(2026, 2025) == "2026");
    BOOST_TEST(footer::getCopyrightYears(2026, 2027) == "2026 - 2027");
}

BOOST_AUTO_TEST_CASE(BuildTimeIsAMinuteOfThisBuild)
{
    // The time of a build that has the time in the footer, not later than now
    constexpr s25util::time64_t FIRST_BUILD_WITH_TIME = 1795824000; // 2026-11-28 00:00 UTC
    BOOST_TEST(footer::getBuildTime() >= FIRST_BUILD_WITH_TIME);
    BOOST_TEST(footer::getBuildTime() <= s25util::Time::currentTime());
    // Shown to the minute like "2026-11-28 14:05": digits where the pattern has a 0
    const std::string pattern = "0000-00-00 00:00";
    const std::string text = footer::getBuildTimeText();
    BOOST_TEST_REQUIRE(text.size() == pattern.size());
    for(unsigned i = 0; i < text.size(); ++i)
    {
        const bool isDigit = std::isdigit(static_cast<unsigned char>(text[i])) != 0;
        BOOST_TEST((pattern[i] == '0' ? isDigit : text[i] == pattern[i]), "'" << text << "' at " << i);
    }
}

BOOST_AUTO_TEST_CASE(ModLineNamesTheBuildThePageAndTheCopyrightUpToTheBuildYear)
{
    const footer::Line line = footer::getModLine();
    BOOST_TEST(line.left
               == "Rise from the Roots - Build #" + std::to_string(footer::getBuildNumber()) + " of "
                    + footer::getBuildTimeText() + " - Alpha v0.1");
    BOOST_TEST(line.center == footer::PROJECT_URL);
    const int buildYear = std::stoi(rttr::version::getYear());
    const std::string years = buildYear > footer::FIRST_YEAR ? "2026 - " + rttr::version::getYear() : "2026";
    BOOST_TEST(line.right == "\xC2\xA9 " + years + " " + footer::AUTHOR);
}

BOOST_AUTO_TEST_CASE(TreeLinesNameTheModAboveRttRAndJoinThePartsWithAnEnDash)
{
    const std::array<footer::Line, 2> lines = footer::getTreeLines();
    const std::string dash = " \xE2\x80\x93 ";
    const std::string year = rttr::version::getYear();
    const bool isAfterFirstYear = std::stoi(year) > footer::FIRST_YEAR;
    BOOST_TEST(lines[0].left
               == std::string(footer::MOD_NAME) + dash + "Build #" + std::to_string(footer::getBuildNumber()) + " of "
                    + footer::getBuildTimeText() + dash + footer::MOD_VERSION);
    BOOST_TEST(lines[0].center == footer::PROJECT_URL);
    BOOST_TEST(lines[0].right
               == "\xC2\xA9 2026" + (isAfterFirstYear ? dash + year : std::string()) + " " + footer::AUTHOR);
    BOOST_TEST(lines[1].left == "Return to the Roots" + dash + rttr::version::getReadableVersion());
    BOOST_TEST(lines[1].center == "http://www.siedler25.org");
    BOOST_TEST(lines[1].right == "\xC2\xA9 2005" + dash + year + " Settlers Freaks");
}

BOOST_AUTO_TEST_CASE(TreeFooterKeepsTheInsetOfTheDesignOnEveryHeightWithTheSecondLineBelowTheFirst)
{
    // The design is 2160 pixels high: 60 pixels inset at the sides, 20 pixels above the bottom edge
    const footer::TreeFooterPlacement fullHd = footer::getTreeFooterPlacement(Extent(1920, 1080), 21);
    BOOST_TEST(fullHd.left == 30);
    BOOST_TEST(fullHd.right == 1890);
    BOOST_TEST(fullHd.bottom[1] == 1070);
    BOOST_TEST(fullHd.bottom[0] == 1049);
    const footer::TreeFooterPlacement deck = footer::getTreeFooterPlacement(Extent(1280, 800), 15);
    BOOST_TEST(deck.left == 22);
    BOOST_TEST(deck.right == 1258);
    BOOST_TEST(deck.bottom[1] == 793);
    BOOST_TEST(deck.bottom[0] == 778);
    // One quiet bronze for both lines, not a colour the theme maps to its texts
    BOOST_TEST(getAlpha(fullHd.color) < 0xFFu);
    BOOST_TEST(graphicsMod::uiTheme::mapTextColor(fullHd.color) == fullHd.color);
}

BOOST_AUTO_TEST_CASE(CentredTextMakesRoomForTheOthersAndLeavesOnlyWithoutRoom)
{
    // Wide: in the middle of the line, also between edges with an inset
    BOOST_TEST((footer::getCenterMiddle(0, 1280, {390, 255, 123}) == std::optional<int>(640)));
    BOOST_TEST((footer::getCenterMiddle(22, 1258, {390, 255, 123}) == std::optional<int>(640)));
    // Narrow: between the other two texts with the same space to both
    const std::optional<int> moved = footer::getCenterMiddle(0, 800, {390, 250, 120});
    BOOST_TEST_REQUIRE(moved.has_value());
    BOOST_TEST(*moved == (390 + 800 - 120) / 2);
    // A long text at the right moves it to the left
    BOOST_TEST((footer::getCenterMiddle(0, 800, {120, 250, 390}) == std::optional<int>((120 + 800 - 390) / 2)));
    // Too narrow: no place
    BOOST_TEST(!footer::getCenterMiddle(17, 783, {390, 255, 123}).has_value());
    BOOST_TEST(!footer::getCenterMiddle(0, 800, {500, 255, 400}).has_value());
    // No text: nothing to place
    BOOST_TEST(!footer::getCenterMiddle(0, 1280, {390, 0, 123}).has_value());
}

BOOST_AUTO_TEST_CASE(TextsOfTheModLineNeverTouchInAnyLanguageAndKeepVersionAndCopyright)
{
    choose(true);
    const rttr::test::LocaleResetter resetter("C");
    auto* driver = uiHelper::getVideoDriver();
    for(const char* const language : {"en", "de"})
    {
        LANGUAGES.setLanguage(language);
        dskMainMenu desktop;
        Extent size = VIDEODRIVER.getRenderSize();
        for(const Extent newSize : {Extent(800, 600), Extent(1280, 800), Extent(3840, 2160)})
        {
            BOOST_TEST_CONTEXT(language << " " << newSize)
            {
                driver->resizeScreen(VideoMode(newSize.x, newSize.y), DisplayMode::Windowed);
                desktop.msgScreenResize(ScreenResizeEvent(size, newSize));
                size = newSize;
                desktop.msgPaintBefore();
                const footer::Line line = footer::getModLine();
                const ctrlText* left = findText(desktop, line.left);
                const ctrlText* center = findText(desktop, line.center);
                const ctrlText* right = findText(desktop, line.right);
                BOOST_TEST_REQUIRE((left && center && right));
                BOOST_TEST(left->isVisible());
                BOOST_TEST(right->isVisible());
                BOOST_TEST(boost::algorithm::contains(line.left, footer::MOD_VERSION));
                const int leftEnd = left->getPos().x + static_cast<int>(NormalFont->getWidth(line.left));
                const int rightStart = right->getPos().x - static_cast<int>(NormalFont->getWidth(line.right));
                BOOST_TEST(leftEnd < rightStart);
                if(center->isVisible())
                {
                    const int halfWidth = static_cast<int>(NormalFont->getWidth(line.center) + 1) / 2;
                    BOOST_TEST(center->getPos().x - halfWidth > leftEnd);
                    BOOST_TEST(center->getPos().x + halfWidth < rightStart);
                }
                // The lines beside the tree have an inset at both sides
                const footer::TreeFooterPlacement tree =
                  footer::getTreeFooterPlacement(newSize, static_cast<int>(NormalFont->getHeight()));
                const footer::Line treeLine = footer::getTreeLines()[0];
                if(const auto middle = footer::getCenterMiddle(tree.left, tree.right, treeLine, *NormalFont))
                {
                    const int halfWidth = static_cast<int>(NormalFont->getWidth(treeLine.center) + 1) / 2;
                    BOOST_TEST(*middle - halfWidth > tree.left + static_cast<int>(NormalFont->getWidth(treeLine.left)));
                    BOOST_TEST(*middle + halfWidth
                               < tree.right - static_cast<int>(NormalFont->getWidth(treeLine.right)));
                }
            }
        }
    }
    driver->resizeScreen(VideoMode(800, 600), DisplayMode::Windowed);
}

BOOST_AUTO_TEST_CASE(WindowHasTheNameOfTheModOnlyIfTheSettingsChooseTheTheme)
{
    GraphicsModSettings& settings = SETTINGS.getGraphicsMod();
    const int saved = settings.get(reg::Key::ui_theme);
    settings.set(reg::Key::ui_theme, 0);
    BOOST_TEST(footer::getWindowTitle() == rttr::version::getTitle());
    settings.set(reg::Key::ui_theme, 1);
    BOOST_TEST(footer::getWindowTitle() == "Rise from the Roots");
    settings.set(reg::Key::ui_theme, saved);
}

BOOST_AUTO_TEST_CASE(WithoutTheThemeTheFooterOfRttRStays)
{
    dskMainMenu desktop;
    const auto original = getVisibleTexts(desktop);
    BOOST_TEST(!findText(desktop, footer::getModLine().left)->isVisible());
    desktop.msgPaintBefore();
    BOOST_TEST(getVisibleTexts(desktop) == original, boost::test_tools::per_element());
    BOOST_TEST(footer::getLineCount() == 1u);
}

BOOST_AUTO_TEST_CASE(WithTheThemeTheModLineIsOnTheBottomEdgeBelowRttR)
{
    choose(true);
    dskMainMenu desktop;
    const int lineHeight = static_cast<int>(NormalFont->getHeight());
    const footer::Line modLine = footer::getModLine();
    const ctrlText* rttrVersion = findText(desktop, "Return To The Roots - " + rttr::version::getReadableVersion());
    BOOST_TEST_REQUIRE(rttrVersion);
    BOOST_TEST(footer::getLineCount() == 2u);
    // A screen of 4K at 250 %, of the Steam Deck, of 1080p: after every change on the bottom edge
    Extent size = VIDEODRIVER.getRenderSize();
    auto* driver = uiHelper::getVideoDriver();
    for(const Extent newSize : {Extent(1536, 864), Extent(1280, 800), Extent(1920, 1080)})
    {
        driver->resizeScreen(VideoMode(newSize.x, newSize.y), DisplayMode::Windowed);
        desktop.msgScreenResize(ScreenResizeEvent(size, newSize));
        size = newSize;
        desktop.msgPaintBefore();
        BOOST_TEST(desktop.getSize() == newSize);
        const int bottom = static_cast<int>(newSize.y);
        for(const std::string& text : {modLine.left, modLine.center, modLine.right})
        {
            const ctrlText* modText = findText(desktop, text);
            BOOST_TEST_REQUIRE(modText);
            // The project page may be empty
            BOOST_TEST(modText->isVisible() == !text.empty());
            BOOST_TEST(modText->getPos().y == bottom);
        }
        BOOST_TEST(findText(desktop, modLine.left)->getPos().x == 0);
        BOOST_TEST(findText(desktop, modLine.center)->getPos().x == static_cast<int>(newSize.x) / 2);
        BOOST_TEST(findText(desktop, modLine.right)->getPos().x == static_cast<int>(newSize.x));
        BOOST_TEST(rttrVersion->getPos() == DrawPoint(0, bottom - lineHeight));
    }
    driver->resizeScreen(VideoMode(800, 600), DisplayMode::Windowed);
}

BOOST_AUTO_TEST_CASE(WithTheThemeTheFooterStaysOnTheScreenBelowTheMinimumSizeOfTheDesktops)
{
    auto* driver = uiHelper::getVideoDriver();
    // A window on a 4K screen at 250 %: the screen of 930 x 512 units is smaller than the desktops (at least 800 x 600)
    driver->resizeScreen(VideoMode(2327, 1281), DisplayMode::Windowed);
    driver->setGuiScalePercent(250);
    WINDOWMANAGER.windowResized();
    auto menu = std::make_unique<dskMainMenu>();
    dskMainMenu& desktop = *menu;
    WINDOWMANAGER.switchTo(std::move(menu));
    WINDOWMANAGER.draw();
    BOOST_TEST_REQUIRE(WINDOWMANAGER.getCurrentDesktop() == &desktop);
    // The window grows a little, the desktop stays at its minimum height. The theme only for placing the texts, the
    // test has no files of the theme to draw it.
    driver->resizeScreen(VideoMode(2327, 1309), DisplayMode::Windowed);
    WINDOWMANAGER.windowResized();
    choose(true);
    desktop.msgPaintBefore();
    const Extent screen = VIDEODRIVER.getRenderSize();
    BOOST_TEST_REQUIRE(screen.y < 600u);
    BOOST_TEST(desktop.getSize().y == 600u);
    const footer::Line modLine = footer::getModLine();
    for(const std::string& text : {modLine.left, modLine.center, modLine.right})
        BOOST_TEST(findText(desktop, text)->getPos().y == static_cast<int>(screen.y));
    BOOST_TEST(findText(desktop, modLine.right)->getPos().x == static_cast<int>(screen.x));
    BOOST_TEST(footer::getVisibleSize(desktop.getSize()) == screen);
    choose(false);

    driver->resizeScreen(VideoMode(800, 600), DisplayMode::Windowed);
    driver->setGuiScalePercent(100);
    WINDOWMANAGER.windowResized();
}

BOOST_AUTO_TEST_CASE(FooterOfTheModEntersWithTheMenuUnlessTheTreeWasOnTheScreenBefore)
{
    choose(true);
    dskMainMenu desktop;
    const auto* text =
      dynamic_cast<const graphicsMod::uiMenuTree::SteadyText*>(findText(desktop, footer::getModLine().left));
    BOOST_TEST_REQUIRE(text);
    // No tree was drawn before this menu, so the footer enters with it
    BOOST_TEST(!text->isContinued());
}

BOOST_AUTO_TEST_CASE(ThemeTurnedOffPutsTheFooterOfRttRBack)
{
    // Wide enough for all texts of the mod
    auto* driver = uiHelper::getVideoDriver();
    driver->resizeScreen(VideoMode(1920, 1080), DisplayMode::Windowed);
    dskMainMenu desktop;
    const auto original = getVisibleTexts(desktop);
    choose(true);
    desktop.msgPaintBefore();
    const unsigned numModTexts = footer::getModLine().center.empty() ? 2u : 3u;
    BOOST_TEST(getVisibleTexts(desktop).size() == original.size() + numModTexts);
    choose(false);
    desktop.msgPaintBefore();
    BOOST_TEST(getVisibleTexts(desktop) == original, boost::test_tools::per_element());
    driver->resizeScreen(VideoMode(800, 600), DisplayMode::Windowed);
}

BOOST_AUTO_TEST_SUITE_END()
