// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Settings.h"
#include "WindowManager.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlGroup.h"
#include "controls/ctrlOptionGroup.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextButton.h"
#include "desktops/dskMainMenu.h"
#include "desktops/dskModSettings.h"
#include "desktops/dskReturnToFuture.h"
#include "driver/KeyEvent.h"
#include "graphicsMod/GraphicsModMenu.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/GraphicsModSwitches.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/ui/UiTheme.h"
#include "ingameWindows/iwMsgbox.h"
#include "uiHelper/uiHelpers.hpp"
#include "rttr/test/LogAccessor.hpp"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using K = graphicsMod::reg::Key;
namespace reg = graphicsMod::reg;
namespace switches = graphicsMod::switches;

namespace {
/// Keeps the settings and the switches of the running game of a test
struct SettingsFixture : uiHelper::Fixture
{
    const GraphicsModSettings settingsBefore = SETTINGS.getGraphicsMod();
    std::vector<std::pair<K, unsigned>> valuesBefore;
    rttr::test::LogAccessor logAcc;

    SettingsFixture()
    {
        for(const K key :
            {K::smooth_zoom, K::smooth_zoom_step, K::hold_zoom, K::far_zoom_lod, K::ui_theme, K::new_look})
            valuesBefore.emplace_back(key, *switches::getByKey(reg::entry(key).key));
    }
    ~SettingsFixture()
    {
        SETTINGS.getGraphicsMod() = settingsBefore;
        for(const auto& [key, value] : valuesBefore)
            switches::applyToGame(*switches::find(reg::entry(key).key), value);
        graphicsMod::uiTheme::setShown(true);
    }
};

/// The tabs: the buttons of the option group on the page itself
std::vector<std::string> getTabNames(Window& page)
{
    std::vector<std::string> names;
    for(const ctrlOptionGroup* tabs : page.getCtrls<ctrlOptionGroup>())
    {
        for(const ctrlTextButton* button : tabs->getCtrls<ctrlTextButton>())
            names.push_back(button->getText());
    }
    return names;
}

/// Click the tab with this name
void showTab(Window& page, const std::string& name)
{
    ctrlOptionGroup* tabs = page.getCtrls<ctrlOptionGroup>().front();
    for(const ctrlTextButton* button : tabs->getCtrls<ctrlTextButton>())
    {
        if(button->getText() == name)
        {
            tabs->setSelection(button->getID(), true);
            return;
        }
    }
    BOOST_FAIL("no tab " + name);
}

/// The tab shown: its group
ctrlGroup& getShownTab(Window& page)
{
    for(ctrlGroup* group : page.getCtrls<ctrlGroup>())
    {
        if(!dynamic_cast<ctrlOptionGroup*>(group) && group->isVisible())
            return *group;
    }
    BOOST_FAIL("no tab shown");
    throw;
}

/// Names of the rows of the shown tab: the texts that have stage buttons
std::vector<std::string> getRowNames(Window& page)
{
    ctrlGroup& tab = getShownTab(page);
    const auto texts = tab.getCtrls<ctrlText>();
    const auto rows = tab.getCtrls<ctrlOptionGroup>();
    std::vector<std::string> names;
    // Rows are numbered after the other texts of the tab: the last texts belong to the rows
    for(unsigned i = 0; i < rows.size(); i++)
        names.push_back(texts[texts.size() - rows.size() + i]->getText());
    return names;
}

/// The stage buttons of the row with this name in the shown tab
ctrlOptionGroup& getRow(Window& page, const std::string& name)
{
    const auto names = getRowNames(page);
    const auto it = std::find(names.begin(), names.end(), name);
    BOOST_TEST_REQUIRE((it != names.end()));
    return *getShownTab(page).getCtrls<ctrlOptionGroup>()[it - names.begin()];
}

bool hasButton(Window& page, const std::string& text)
{
    const auto buttons = page.getCtrls<ctrlTextButton>();
    return std::any_of(buttons.begin(), buttons.end(),
                       [&text](const ctrlTextButton* button) { return button->getText() == text; });
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(ReturnToFutureSuite, SettingsFixture)

BOOST_AUTO_TEST_CASE(MenuOpensTheSettingsAndBackReturns)
{
    graphicsMod::uiTheme::setShown(true);
    for(const std::string& entryName : {"Graphics", "Game options"})
    {
        reg::set(K::ui_theme, 1);
        auto menu = std::make_unique<dskReturnToFuture>();
        // The pages are drawn in the original look, the test has no files of the theme
        reg::set(K::ui_theme, 0);
        WINDOWMANAGER.switchTo(std::move(menu));
        WINDOWMANAGER.draw();
        Desktop* desktop = WINDOWMANAGER.getCurrentDesktop();
        BOOST_TEST_REQUIRE(desktop);
        const auto buttons = desktop->getCtrls<ctrlTextButton>();
        const auto entry = std::find_if(buttons.begin(), buttons.end(), [&entryName](const ctrlTextButton* button) {
            return button->getText() == entryName;
        });
        BOOST_TEST_REQUIRE((entry != buttons.end()));
        BOOST_TEST((*entry)->getEnabled());
        static_cast<Window*>(desktop)->msgButtonClick((*entry)->getID());
        WINDOWMANAGER.draw();
        auto* page = dynamic_cast<dskModSettings*>(WINDOWMANAGER.getCurrentDesktop());
        BOOST_TEST_REQUIRE(page);
        // The page has the name of its entry
        BOOST_TEST(getTabNames(*page).front() == entryName);

        for(const ctrlTextButton* button : page->getCtrls<ctrlTextButton>())
        {
            if(button->getText() == "Back")
                static_cast<Window*>(page)->msgButtonClick(button->getID());
        }
        WINDOWMANAGER.draw();
        BOOST_TEST(dynamic_cast<dskReturnToFuture*>(WINDOWMANAGER.getCurrentDesktop()));
    }
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(PlayersGetGraphicsAndGameOptionsTheSingleSwitchesOnlyForDevelopment)
{
    SETTINGS.getGraphicsMod().devMenu = false;
    {
        dskModSettings page(dskModSettings::Page::Graphics);
        BOOST_TEST(getTabNames(page) == std::vector<std::string>{"Graphics"}, boost::test_tools::per_element());
        // The look is one switch for the players
        BOOST_TEST(getRowNames(page) == std::vector<std::string>{"New look"}, boost::test_tools::per_element());
        BOOST_TEST(!hasButton(page, "Set switches..."));
        BOOST_TEST(!hasButton(page, "Defaults"));
    }
    {
        dskModSettings page(dskModSettings::Page::GameOptions);
        BOOST_TEST(getTabNames(page) == std::vector<std::string>{"Game options"}, boost::test_tools::per_element());
        // The interface and two switches of the zoom, each on or off
        BOOST_TEST(
          getRowNames(page)
            == (std::vector<std::string>{"New interface", "Far zoom display", "Exponential wheel acceleration"}),
          boost::test_tools::per_element());
        for(const std::string& row : getRowNames(page))
            BOOST_TEST(getRow(page, row).getCtrls<ctrlTextButton>().size() == 2u);
        BOOST_TEST(!hasButton(page, "Set switches..."));
    }

    SETTINGS.getGraphicsMod().devMenu = true;
    {
        dskModSettings page(dskModSettings::Page::GameOptions);
        BOOST_TEST(getTabNames(page) == (std::vector<std::string>{"Game options", "Zoom settings"}),
                   boost::test_tools::per_element());
        showTab(page, "Zoom settings");
        BOOST_TEST(getRowNames(page).size() == graphicsMod::menu::getZoomSettings().size());
        const auto rows = getRowNames(page);
        BOOST_TEST((std::find(rows.begin(), rows.end(), "Zoom keys") != rows.end()));
        BOOST_TEST((std::find(rows.begin(), rows.end(), "Wheel zoom step") != rows.end()));
        BOOST_TEST(hasButton(page, "Set switches..."));
    }
    dskModSettings page(dskModSettings::Page::Graphics);
    const auto tabs = getTabNames(page);
    BOOST_TEST_REQUIRE(tabs.size() > 2u);
    BOOST_TEST(tabs[0] == "Graphics");
    BOOST_TEST(tabs[1] == "Map & colour");
    BOOST_TEST((std::find(tabs.begin(), tabs.end(), "Terrain") != tabs.end()));
    BOOST_TEST(hasButton(page, "Set switches..."));
    // Every item of the developer menu has a row, the new look, the interface and the zoom only on their own pages
    unsigned numRows = 0;
    for(const std::string& tab : tabs)
    {
        showTab(page, tab);
        numRows += getRowNames(page).size();
        if(tab == "Map & colour")
        {
            const auto rows = getRowNames(page);
            BOOST_TEST((std::find(rows.begin(), rows.end(), "Zoom keys") == rows.end()));
            BOOST_TEST((std::find(rows.begin(), rows.end(), "New interface") == rows.end()));
            BOOST_TEST((std::find(rows.begin(), rows.end(), "Map look far out") != rows.end()));
            BOOST_TEST((std::find(rows.begin(), rows.end(), "Fade of the all key") != rows.end()));
        }
    }
    const unsigned numItemsElsewhere = 3; // The interface, the zoom keys, their speed
    BOOST_TEST(numRows == graphicsMod::menu::getItems().size() - numItemsElsewhere);
}

BOOST_AUTO_TEST_CASE(GameOptionsActAtOnceAndAreSaved)
{
    dskModSettings page(dskModSettings::Page::GameOptions);
    ctrlOptionGroup& acceleration = getRow(page, "Exponential wheel acceleration");
    // On and off, not the numbers of the stages
    BOOST_TEST(acceleration.getCtrl<ctrlTextButton>(1)->getText() == "On");
    for(const unsigned value : {1u, 0u, 1u})
    {
        acceleration.setSelection(value, true);
        BOOST_TEST(*switches::getByKey("smooth_zoom") == value);
        BOOST_TEST(SETTINGS.getGraphicsMod().get(K::smooth_zoom) == static_cast<int>(value));
    }
    // The far zoom is on with its strong stage
    ctrlOptionGroup& farZoom = getRow(page, "Far zoom display");
    farZoom.setSelection(1, true);
    BOOST_TEST(*switches::getByKey("far_zoom_lod") == 2u);
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::far_zoom_lod) == 2);
    farZoom.setSelection(0, true);
    BOOST_TEST(*switches::getByKey("far_zoom_lod") == 0u);

    // A change elsewhere (key, developer menu, control channel) shows on the page, any stage of the far zoom is on
    switches::applyToGame(*switches::find("far_zoom_lod"), 1);
    static_cast<Window&>(page).msgPaintBefore();
    BOOST_TEST(getRow(page, "Far zoom display").getSelection() == 1u);
    switches::applyToGame(*switches::find("far_zoom_lod"), 0);
    static_cast<Window&>(page).msgPaintBefore();
    BOOST_TEST(getRow(page, "Far zoom display").getSelection() == 0u);

    SETTINGS.getGraphicsMod().devMenu = true;
    dskModSettings devPage(dskModSettings::Page::GameOptions);
    showTab(devPage, "Zoom settings");
    getRow(devPage, "Wheel zoom step").setSelection(4, true);
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::smooth_zoom_step) == 4);
}

BOOST_AUTO_TEST_CASE(NewLookIsOneSwitchAndActsAtOnce)
{
    dskModSettings page(dskModSettings::Page::Graphics);
    ctrlOptionGroup& newLook = getRow(page, "New look");
    newLook.setSelection(0, true);
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::new_look) == 0);
    newLook.setSelection(1, true);
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::new_look) == 1);
}

BOOST_AUTO_TEST_CASE(TurningTheInterfaceOffTellsTheWayBackFirst)
{
    graphicsMod::uiTheme::setShown(true);
    switches::set(*switches::find("ui_theme"), SETTINGS.getGraphicsMod(), 1);
    auto shown = std::make_unique<dskModSettings>(dskModSettings::Page::GameOptions);
    dskModSettings& page = *shown;
    WINDOWMANAGER.switchTo(std::move(shown));
    // The pages are drawn in the original look, the test has no files of the theme
    graphicsMod::uiTheme::setShown(false);
    WINDOWMANAGER.draw();
    BOOST_TEST_REQUIRE(WINDOWMANAGER.getCurrentDesktop() == &page);
    // One switch for the players, on and off
    BOOST_TEST(getRow(page, "New interface").getCtrl<ctrlTextButton>(0)->getText() == "Off");
    getRow(page, "New interface").setSelection(0, true);
    // Still on while the hint is shown
    BOOST_TEST(*switches::getByKey("ui_theme") == 1u);
    auto* hint = dynamic_cast<iwMsgbox*>(WINDOWMANAGER.getTopMostWindow());
    BOOST_TEST_REQUIRE(hint);
    BOOST_TEST(hint->getTitle() == "New interface");
    // The buttons of a box are OK and Cancel in this order
    const auto clickHint = [](iwMsgbox& box, const unsigned index) {
        const auto buttons = box.getCtrls<ctrlButton>();
        BOOST_TEST_REQUIRE(buttons.size() == 2u);
        static_cast<Window&>(box).msgButtonClick(buttons[index]->getID());
    };
    clickHint(*hint, 1);
    WINDOWMANAGER.draw();
    BOOST_TEST(*switches::getByKey("ui_theme") == 1u);
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::ui_theme) == 1);
    BOOST_TEST(!dynamic_cast<iwMsgbox*>(WINDOWMANAGER.getTopMostWindow()));
    // The row shows the interface on again
    static_cast<Window&>(page).msgPaintBefore();
    BOOST_TEST(getRow(page, "New interface").getSelection() == 1u);

    getRow(page, "New interface").setSelection(0, true);
    hint = dynamic_cast<iwMsgbox*>(WINDOWMANAGER.getTopMostWindow());
    BOOST_TEST_REQUIRE(hint);
    clickHint(*hint, 0);
    WINDOWMANAGER.draw();
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::ui_theme) == 0);
    BOOST_TEST(*switches::getByKey("ui_theme") == 0u);
    // Back in the main menu: without the theme it has no way to the workshop
    BOOST_TEST(dynamic_cast<dskMainMenu*>(WINDOWMANAGER.getCurrentDesktop()));
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(AllKeyInTheMainMenuTurnsTheInterfaceOnAndMakesTheMenuAgain)
{
    graphicsMod::uiTheme::setShown(true);
    switches::applyToGame(*switches::find("ui_theme"), 0);
    SETTINGS.getGraphicsMod().set(K::ui_theme, 0);
    auto shown = std::make_unique<dskMainMenu>();
    Desktop* original = shown.get();
    WINDOWMANAGER.switchTo(std::move(shown));
    WINDOWMANAGER.draw();
    BOOST_TEST_REQUIRE(WINDOWMANAGER.getCurrentDesktop() == original);
    BOOST_TEST(!hasButton(*original, "Return to the Future"));

    // Another key changes nothing
    static_cast<Window*>(original)->msgKeyDown(KeyEvent(KeyType::F8));
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::ui_theme) == 0);

    BOOST_TEST(static_cast<Window*>(original)->msgKeyDown(KeyEvent(KeyType::F5)));
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::ui_theme) == 1);
    BOOST_TEST(graphicsMod::uiTheme::isActive());
    // The pages are drawn in the original look, the test has no files of the theme
    graphicsMod::uiTheme::setShown(false);
    WINDOWMANAGER.draw();
    Desktop* menu = WINDOWMANAGER.getCurrentDesktop();
    BOOST_TEST_REQUIRE(dynamic_cast<dskMainMenu*>(menu));
    BOOST_TEST(menu != original);
    BOOST_TEST(hasButton(*menu, "Return to the Future"));
    logAcc.clearLog();
}

BOOST_AUTO_TEST_SUITE_END()
