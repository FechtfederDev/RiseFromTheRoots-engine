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
#include "desktops/dskModSettings.h"
#include "desktops/dskReturnToFuture.h"
#include "graphicsMod/GraphicsModMenu.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/GraphicsModSwitches.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/ui/UiTheme.h"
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
    reg::set(K::ui_theme, 1);
    auto menu = std::make_unique<dskReturnToFuture>();
    // The pages are drawn in the original look, the test has no files of the theme
    reg::set(K::ui_theme, 0);
    WINDOWMANAGER.switchTo(std::move(menu));
    WINDOWMANAGER.draw();
    Desktop* desktop = WINDOWMANAGER.getCurrentDesktop();
    BOOST_TEST_REQUIRE(desktop);
    const auto buttons = desktop->getCtrls<ctrlTextButton>();
    const auto entry = std::find_if(buttons.begin(), buttons.end(), [](const ctrlTextButton* button) {
        return button->getText() == "Graphics and extras";
    });
    BOOST_TEST_REQUIRE((entry != buttons.end()));
    BOOST_TEST((*entry)->getEnabled());
    static_cast<Window*>(desktop)->msgButtonClick((*entry)->getID());
    WINDOWMANAGER.draw();
    auto* page = dynamic_cast<dskModSettings*>(WINDOWMANAGER.getCurrentDesktop());
    BOOST_TEST_REQUIRE(page);

    for(const ctrlTextButton* button : page->getCtrls<ctrlTextButton>())
    {
        if(button->getText() == "Back")
            static_cast<Window*>(page)->msgButtonClick(button->getID());
    }
    WINDOWMANAGER.draw();
    BOOST_TEST(dynamic_cast<dskReturnToFuture*>(WINDOWMANAGER.getCurrentDesktop()));
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(PlayersGetGraphicsAndExtrasTheSingleSwitchesOnlyForDevelopment)
{
    SETTINGS.getGraphicsMod().devMenu = false;
    {
        dskModSettings page;
        BOOST_TEST(getTabNames(page) == (std::vector<std::string>{"Graphics", "Extras"}),
                   boost::test_tools::per_element());
        // The look is one switch for the players
        BOOST_TEST(getRowNames(page) == std::vector<std::string>{"New look"}, boost::test_tools::per_element());
        showTab(page, "Extras");
        BOOST_TEST(getRowNames(page)
                     == (std::vector<std::string>{"Smooth wheel zoom", "Wheel zoom step", "Zoom keys",
                                                  "Zoom keys speed", "Simplify far zoom"}),
                   boost::test_tools::per_element());
        BOOST_TEST(!hasButton(page, "Set switches..."));
        BOOST_TEST(!hasButton(page, "Defaults"));
    }

    SETTINGS.getGraphicsMod().devMenu = true;
    dskModSettings page;
    const auto tabs = getTabNames(page);
    BOOST_TEST_REQUIRE(tabs.size() > 2u);
    BOOST_TEST(tabs[0] == "Graphics");
    BOOST_TEST(tabs[1] == "Extras");
    BOOST_TEST(tabs[2] == "Interface & look");
    BOOST_TEST((std::find(tabs.begin(), tabs.end(), "Terrain") != tabs.end()));
    BOOST_TEST(hasButton(page, "Set switches..."));
    // Every item of the developer menu has a row, the new look and the extras only on their own tabs
    unsigned numRows = 0;
    for(const std::string& tab : tabs)
    {
        showTab(page, tab);
        numRows += getRowNames(page).size();
        if(tab == "Interface & look")
        {
            const auto rows = getRowNames(page);
            BOOST_TEST((std::find(rows.begin(), rows.end(), "Zoom keys") == rows.end()));
            BOOST_TEST((std::find(rows.begin(), rows.end(), "New interface") != rows.end()));
        }
    }
    const unsigned numItemsAlsoExtras = 2; // Zoom keys, its speed
    BOOST_TEST(numRows
               == graphicsMod::menu::getItems().size() - numItemsAlsoExtras + graphicsMod::menu::getExtras().size());
}

BOOST_AUTO_TEST_CASE(ExtrasActAtOnceAndAreSaved)
{
    dskModSettings page;
    showTab(page, "Extras");
    ctrlOptionGroup& smoothZoom = getRow(page, "Smooth wheel zoom");
    // On and off, not the numbers of the stages
    BOOST_TEST(smoothZoom.getCtrl<ctrlTextButton>(1)->getText() == "On");
    for(const unsigned value : {1u, 0u, 1u})
    {
        smoothZoom.setSelection(value, true);
        BOOST_TEST(*switches::getByKey("smooth_zoom") == value);
        BOOST_TEST(SETTINGS.getGraphicsMod().get(K::smooth_zoom) == static_cast<int>(value));
    }
    getRow(page, "Wheel zoom step").setSelection(4, true);
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::smooth_zoom_step) == 4);
    getRow(page, "Simplify far zoom").setSelection(2, true);
    BOOST_TEST(*switches::getByKey("far_zoom_lod") == 2u);

    // A change elsewhere (key, developer menu, control channel) shows on the page
    switches::applyToGame(*switches::find("hold_zoom"), 1);
    static_cast<Window&>(page).msgPaintBefore();
    BOOST_TEST(getRow(page, "Zoom keys").getSelection() == 1u);
    switches::applyToGame(*switches::find("hold_zoom"), 0);
    static_cast<Window&>(page).msgPaintBefore();
    BOOST_TEST(getRow(page, "Zoom keys").getSelection() == 0u);
}

BOOST_AUTO_TEST_CASE(NewLookIsOneSwitchAndActsAtOnce)
{
    dskModSettings page;
    ctrlOptionGroup& newLook = getRow(page, "New look");
    newLook.setSelection(0, true);
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::new_look) == 0);
    newLook.setSelection(1, true);
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::new_look) == 1);
}

BOOST_AUTO_TEST_SUITE_END()
