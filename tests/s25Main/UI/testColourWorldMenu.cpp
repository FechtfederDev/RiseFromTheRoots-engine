// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Loader.h"
#include "RttrConfig.h"
#include "Settings.h"
#include "controls/ctrlComboBox.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextButton.h"
#include "desktops/dskModSettings.h"
#include "desktops/dskOptions.h"
#include "files.h"
#include "graphicsMod/ColourWorld.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/WorldLook.h"
#include "ingameWindows/iwSettings.h"
#include "uiHelper/uiHelpers.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/filesystem/operations.hpp>
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>

using K = graphicsMod::reg::Key;

namespace cw = graphicsMod::colourWorld;

namespace {
/// The choice of the colour world in the window or in one of its groups
ctrlComboBox* findComboBox(Window& wnd)
{
    for(ctrlComboBox* cb : wnd.getCtrls<ctrlComboBox>())
    {
        if(cb->getNumItems() == cw::NUM_VALUES && cb->getText(0) == cw::getName(cw::Value::Original))
            return cb;
    }
    for(Window* group : wnd.getCtrls<Window>())
    {
        if(ctrlComboBox* cb = findComboBox(*group))
            return cb;
    }
    return nullptr;
}

/// A text or a button with the text in the window or in one of its groups
bool hasText(const Window& wnd, const std::string& text)
{
    for(const ctrlText* t : wnd.getCtrls<ctrlText>())
    {
        if(t->getText() == text)
            return true;
    }
    for(const ctrlTextButton* button : wnd.getCtrls<ctrlTextButton>())
    {
        if(button->getText() == text)
            return true;
    }
    for(const Window* group : wnd.getCtrls<Window>())
    {
        if(hasText(*group, text))
            return true;
    }
    return false;
}

/// A look package with the moods of the contract (mood1 autumn, mood2 original, mood3 autumn 1), or without moods
struct MoodPackage
{
    rttr::test::TmpFolder dir;
    bool loaded = false;
    unsigned prevMood;
    explicit MoodPackage(bool withMoods) : prevMood(static_cast<unsigned>(SETTINGS.getGraphicsMod().get(K::look_mood)))
    {
        for(const char* sub : {"", "mood1", "mood2", "mood3"})
        {
            if(*sub && !withMoods)
                break;
            boost::filesystem::create_directories(dir / sub);
            boost::nowide::ofstream(dir / sub / "look.json")
              << R"({"format": "s2rtt-look", "version": 1, "name": "test)" << sub << R"(", )"
              << R"("passes": [{"shader": "a.frag", "inputs": ["src"], "outputs": ["out"]}]})";
            boost::nowide::ofstream(dir / sub / "a.frag") << "#version 120\nvoid main() {}\n";
        }
        graphicsMod::worldLook::setMood(0);
        loaded = graphicsMod::worldLook::load(dir.get().string());
    }
    ~MoodPackage()
    {
        graphicsMod::worldLook::unload();
        graphicsMod::worldLook::setMood(0);
        SETTINGS.getGraphicsMod().set(K::look_mood, static_cast<int>(prevMood));
    }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(ColourWorldMenu, uiHelper::Fixture)

// Without a look package with moods the entry is there, but does nothing
BOOST_AUTO_TEST_CASE(DisabledWithoutMoods)
{
    const MoodPackage package(false);
    BOOST_TEST(!cw::isAvailable());
    iwSettings wnd;
    ctrlComboBox* cb = findComboBox(wnd);
    BOOST_TEST_REQUIRE(cb);
    BOOST_TEST(cb->isReadOnly());
    BOOST_TEST(!cb->getSelection());
}

// The settings of the game set the mood at once and keep it in the settings
BOOST_AUTO_TEST_CASE(ChoiceSetsTheMood)
{
    const MoodPackage package(true);
    if(!package.loaded)
        return; // Built without RTTR_WORLD_LOOK
    BOOST_TEST_REQUIRE(cw::isAvailable());
    {
        iwSettings wnd;
        ctrlComboBox* cb = findComboBox(wnd);
        BOOST_TEST_REQUIRE(cb);
        BOOST_TEST(!cb->isReadOnly());
        BOOST_TEST((cb->getSelection() == static_cast<unsigned>(cw::Value::European)));
        // Like a click on an entry of the list: acts at once, without Apply
        cb->msgListSelectItem(0, static_cast<int>(cw::Value::Original));
        BOOST_TEST(graphicsMod::worldLook::getMood() == 2u);
        BOOST_TEST(SETTINGS.getGraphicsMod().get(K::look_mood) == 2);
        cb->msgListSelectItem(0, static_cast<int>(cw::Value::Autumn));
        BOOST_TEST(graphicsMod::worldLook::getMood() == 1u);
        BOOST_TEST(SETTINGS.getGraphicsMod().get(K::look_mood) == 1);
        cb->msgListSelectItem(0, static_cast<int>(cw::Value::European));
        BOOST_TEST(graphicsMod::worldLook::getMood() == 0u);
        BOOST_TEST(SETTINGS.getGraphicsMod().get(K::look_mood) == 0);
    }
    {
        // A new window shows the choice
        cw::set(cw::Value::Autumn, SETTINGS.getGraphicsMod());
        iwSettings wnd;
        BOOST_TEST((findComboBox(wnd)->getSelection() == static_cast<unsigned>(cw::Value::Autumn)));
    }
    // A mood without an entry (developer setting, menu on the HD key) selects nothing
    graphicsMod::worldLook::setMood(3);
    BOOST_TEST(graphicsMod::worldLook::getMood() == 3u);
    BOOST_TEST(!cw::getCurrent());
    iwSettings wnd;
    ctrlComboBox* cb = findComboBox(wnd);
    BOOST_TEST_REQUIRE(cb);
    BOOST_TEST(!cb->getSelection());
}

// The graphics page of the mod options has the choice for the players, the settings of RttR in the main menu not
BOOST_AUTO_TEST_CASE(ChoiceIsOnTheGraphicsPageOfTheModOptionsNotInTheSettingsOfRttR)
{
    const MoodPackage package(true);
    if(!package.loaded)
        return; // Built without RTTR_WORLD_LOOK
    {
        dskModSettings page(dskModSettings::Page::Graphics);
        ctrlComboBox* cb = findComboBox(page);
        BOOST_TEST_REQUIRE(cb);
        BOOST_TEST(!cb->isReadOnly());
        static_cast<Window&>(page).msgPaintBefore();
        BOOST_TEST((cb->getSelection() == static_cast<unsigned>(cw::Value::European)));
        cb->msgListSelectItem(0, static_cast<int>(cw::Value::Autumn));
        BOOST_TEST(graphicsMod::worldLook::getMood() == 1u);
        BOOST_TEST(SETTINGS.getGraphicsMod().get(K::look_mood) == 1);
    }
    // The settings of RttR list the languages of the game
    LOADER.load(RTTRCONFIG.expandPath(s25::folders::assetsBase) / "languages.ini", nullptr);
    dskOptions options;
    BOOST_TEST(!findComboBox(options));
    BOOST_TEST(!hasText(options, cw::getTitle(true)));
    BOOST_TEST(!hasText(options, cw::getName(cw::Value::European)));
}

BOOST_AUTO_TEST_SUITE_END()
