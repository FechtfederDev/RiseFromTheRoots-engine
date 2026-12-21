// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Loader.h"
#include "RttrConfig.h"
#include "Settings.h"
#include "controls/ctrlGroup.h"
#include "controls/ctrlOptionGroup.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextButton.h"
#include "desktops/dskModSettings.h"
#include "desktops/dskOptions.h"
#include "driver/MouseCoords.h"
#include "files.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/ui/UiSettingsPage.h"
#include "graphicsMod/ui/UiTheme.h"
#include "uiHelper/uiHelpers.hpp"
#include "rttr/test/LogAccessor.hpp"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <map>
#include <string>
#include <vector>

namespace reg = graphicsMod::reg;
namespace page = graphicsMod::uiSettingsPage;
using graphicsMod::uiPainter::RectF;

namespace {
/// The theme shown and chosen, the new menus off; both back on their defaults after the test
struct SettingsPageFixture : uiHelper::Fixture
{
    rttr::test::LogAccessor logAcc;

    SettingsPageFixture()
    {
        // The page lists the languages of the game
        LOADER.load(RTTRCONFIG.expandPath(s25::folders::assetsBase) / "languages.ini", nullptr);
        graphicsMod::uiTheme::setShown(true);
        set("ui_theme", 1);
        set("ui_menu_tree", 0);
    }
    ~SettingsPageFixture()
    {
        set("ui_menu_tree", -1);
        set("ui_theme", -1);
    }
    /// Sets a switch, -1 for its default
    static void set(const char* name, int value)
    {
        const reg::Entry* entry = reg::find(name);
        BOOST_TEST_REQUIRE(entry);
        reg::set(reg::keyOf(*entry), value < 0 ? entry->defaultValue : value);
    }
};

struct Place
{
    DrawPoint pos;
    Extent size;
    bool isVisible;
    bool operator==(const Place& other) const
    {
        return pos == other.pos && size == other.size && isVisible == other.isVisible;
    }
};

/// Every control of the window and of its groups with its place
void collect(const Window& wnd, std::map<const Window*, Place>& places)
{
    for(const Window* ctrl : wnd.getCtrls<Window>())
    {
        places[ctrl] = Place{ctrl->getDrawPos(), ctrl->getSize(), ctrl->isVisible()};
        collect(*ctrl, places);
    }
}

std::map<const Window*, Place> getPlaces(const Window& wnd)
{
    std::map<const Window*, Place> places;
    collect(wnd, places);
    return places;
}

/// The groups of two buttons on and off of the window, a switch shows each of them in the compact layout
std::vector<ctrlOptionGroup*> getOnOffGroups(Window& wnd)
{
    std::vector<ctrlOptionGroup*> result;
    for(Window* ctrl : wnd.getCtrls<Window>())
    {
        auto* group = dynamic_cast<ctrlOptionGroup*>(ctrl);
        if(group && group->getCtrls<Window>().size() == 2u && group->getCtrl<ctrlButton>(page::Switch::ON_ID)
           && group->getCtrl<ctrlButton>(page::Switch::OFF_ID))
            result.push_back(group);
        else
        {
            const auto inner = getOnOffGroups(*ctrl);
            result.insert(result.end(), inner.begin(), inner.end());
        }
    }
    return result;
}

void click(Window& wnd)
{
    const MouseCoords mc(wnd.getDrawPos() + DrawPoint(wnd.getSize() / 2u));
    wnd.msgLeftDown(mc);
    wnd.msgLeftUp(mc);
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(UiSettingsPage, SettingsPageFixture)

BOOST_AUTO_TEST_CASE(WithoutTheNewMenusTheOptionsKeepTheLayoutOfRttR)
{
    dskOptions options;
    const auto before = getPlaces(options);
    options.msgPaintBefore();
    BOOST_TEST((getPlaces(options) == before));
    const page::Page& modPage = *options.getCtrls<page::Page>().front();
    for(const ctrlOptionGroup* group : getOnOffGroups(options))
    {
        BOOST_TEST(group->isVisible());
        const page::Switch* sw = modPage.getSwitch(*group);
        BOOST_TEST((!sw || !sw->isVisible()));
    }
}

BOOST_AUTO_TEST_CASE(NewMenusShowTheTabsAboveTwoColumnsAndSwitchesAndBackTheLayoutOfRttR)
{
    dskOptions options;
    const auto before = getPlaces(options);
    set("ui_menu_tree", 1);
    options.msgPaintBefore();
    BOOST_TEST(page::isShown());

    // Each group of on and off is a switch now, the switch stands where the group was hidden
    const std::vector<ctrlOptionGroup*> groups = getOnOffGroups(options);
    BOOST_TEST_REQUIRE(groups.size() >= 10u);
    const page::Page& modPage = *options.getCtrls<page::Page>().front();
    unsigned numSwitches = 0;
    for(const ctrlOptionGroup* group : groups)
    {
        const page::Switch* sw = modPage.getSwitch(*group);
        if(!sw)
            continue; // A group shown as segments (IPv4/IPv6)
        ++numSwitches;
        BOOST_TEST(!group->isVisible());
        BOOST_TEST(sw->isVisible());
        // A pill: wider than high
        BOOST_TEST(sw->getSize().x > sw->getSize().y);
    }
    BOOST_TEST(numSwitches >= 10u);

    // The texts of the rows of the first tab start at two lefts, the columns, all below the tabs
    const auto tabButtons = options.getCtrls<ctrlOptionGroup>().front()->getCtrls<Window>();
    int tabsBottom = 0;
    for(const Window* tab : tabButtons)
        tabsBottom = std::max(tabsBottom, tab->getDrawPos().y + static_cast<int>(tab->getSize().y));
    std::vector<int> lefts;
    for(const Window* group : options.getCtrls<Window>())
    {
        if(!group->isVisible() || group->getCtrls<ctrlText>().empty() || dynamic_cast<const ctrlOptionGroup*>(group))
            continue;
        for(const ctrlText* text : group->getCtrls<ctrlText>())
        {
            if(!text->isVisible())
                continue;
            BOOST_TEST(text->getDrawPos().y > tabsBottom);
            if(std::find(lefts.begin(), lefts.end(), text->getDrawPos().x) == lefts.end())
                lefts.push_back(text->getDrawPos().x);
        }
    }
    BOOST_TEST(lefts.size() == 2u);

    // Without the switch every control is back at the place RttR gives it
    set("ui_menu_tree", 0);
    options.msgPaintBefore();
    const auto after = getPlaces(options);
    for(const auto& [ctrl, place] : before)
    {
        const auto it = after.find(ctrl);
        BOOST_TEST_REQUIRE((it != after.end()));
        BOOST_TEST((it->second == place));
    }
}

BOOST_AUTO_TEST_CASE(SwitchSetsWhatTheButtonsOnAndOffSet)
{
    const bool smartCursor = SETTINGS.global.smartCursor;
    set("ui_menu_tree", 1);
    dskOptions options;
    options.msgPaintBefore();
    // The group of the smart cursor: its button on has the tooltip of the smart cursor
    const std::string tooltip = _("Place cursor on default button for new dialogs / action windows (default)");
    ctrlOptionGroup* group = nullptr;
    for(ctrlOptionGroup* g : getOnOffGroups(options))
    {
        if(g->getCtrl<ctrlButton>(page::Switch::ON_ID)->getTooltip() == tooltip)
            group = g;
    }
    BOOST_TEST_REQUIRE(group);
    page::Switch* sw = options.getCtrls<page::Page>().front()->getSwitch(*group);
    BOOST_TEST_REQUIRE(sw);
    BOOST_TEST(sw->isOn() == smartCursor);
    click(*sw);
    BOOST_TEST(SETTINGS.global.smartCursor == !smartCursor);
    BOOST_TEST(sw->isOn() == !smartCursor);
    BOOST_TEST(group->getSelection() == (smartCursor ? page::Switch::OFF_ID : page::Switch::ON_ID));
    click(*sw);
    BOOST_TEST(SETTINGS.global.smartCursor == smartCursor);
}

BOOST_AUTO_TEST_CASE(RowsGrowWhenTheirTextDoesNotFitAndTheButtonsStayBelowThem)
{
    // Steam Deck at 100 %: the rows of the canvas, the buttons below at their place of the design
    const page::Geometry deck(RectF(0.f, 0.f, 1280.f, 800.f), 14.f);
    const float scale = 800.f / 2160.f;
    BOOST_TEST(deck.getRowScale() == scale);
    BOOST_TEST(deck.getRowHeight() == 76.f * scale, boost::test_tools::tolerance(1e-4f));
    // The content of 2400 canvas pixels in the middle of the visible width
    BOOST_TEST(deck.getColumnLeft(0) == 640.f - 1200.f * scale, boost::test_tools::tolerance(1e-3f));
    BOOST_TEST(deck.getColumnRight(1) == 640.f + 1200.f * scale, boost::test_tools::tolerance(1e-3f));
    BOOST_TEST(deck.getBottomButton(0, 2, deck.getContentTop()).top == 1560.f * scale,
               boost::test_tools::tolerance(1e-3f));
    // Two buttons left and right of the middle, a single one in the middle
    BOOST_TEST(deck.getBottomButton(0, 2, 0.f).right < 640.f);
    BOOST_TEST(deck.getBottomButton(1, 2, 0.f).left > 640.f);
    const RectF single = deck.getBottomButton(0, 1, 0.f);
    BOOST_TEST((single.left + single.right) / 2.f == 640.f, boost::test_tools::tolerance(1e-3f));
    // Larger text (GUI scale 150 %, 533 units high): the rows grow, a long column pushes the buttons down
    const page::Geometry large(RectF(0.f, 0.f, 853.f, 533.f), 14.f);
    BOOST_TEST(large.getRowScale() > large.getScale());
    BOOST_TEST(large.getControl(0, 0.f, 10.f).getHeight() >= 1.5f * 14.f - 1e-3f);
    const float longColumnBottom = large.getBottomButton(1, 2, 0.f).top + 10.f;
    BOOST_TEST(large.getBottomButton(1, 2, longColumnBottom).top > longColumnBottom);
}

BOOST_AUTO_TEST_CASE(PageOfTheModOptionsShowsItsRowsCompactAndWithoutTheNewMenusTheLayoutOfRttR)
{
    dskModSettings modSettings;
    // The messages of the desktop are those of a window
    Window& modPage = modSettings;
    const auto before = getPlaces(modPage);
    set("ui_menu_tree", 1);
    modPage.msgPaintBefore();
    const page::Page& compact = *modPage.getCtrls<page::Page>().front();
    BOOST_TEST(compact.isPlaced());
    // Each group of on and off is a switch, also the one of the texture packs in its own group
    const std::vector<ctrlOptionGroup*> groups = getOnOffGroups(modPage);
    BOOST_TEST_REQUIRE(!groups.empty());
    for(const ctrlOptionGroup* group : groups)
    {
        const page::Switch* sw = compact.getSwitch(*group);
        BOOST_TEST_REQUIRE(sw);
        BOOST_TEST(sw->isVisible());
        BOOST_TEST(!group->isVisible());
    }
    // The button back below every visible control of the page (the hint stands beside it)
    const ctrlTextButton* back = nullptr;
    for(const ctrlTextButton* button : modPage.getCtrls<ctrlTextButton>())
    {
        if(button->getText() == "Back")
            back = button;
    }
    BOOST_TEST_REQUIRE(back);
    for(const auto& [ctrl, place] : getPlaces(modPage))
    {
        if(ctrl != back && place.isVisible && place.size.y > 0u && !dynamic_cast<const ctrlText*>(ctrl)
           && ctrl->getParent()->isVisible())
            BOOST_TEST(place.pos.y + static_cast<int>(place.size.y) <= back->getDrawPos().y);
    }

    set("ui_menu_tree", 0);
    modPage.msgPaintBefore();
    const auto after = getPlaces(modPage);
    for(const auto& [ctrl, place] : before)
    {
        const auto it = after.find(ctrl);
        BOOST_TEST_REQUIRE((it != after.end()));
        BOOST_TEST((it->second == place));
    }
}

BOOST_AUTO_TEST_CASE(ANameThatWouldRunIntoTheStateOfItsSwitchIsDrawnSmallerByThePage)
{
    BOOST_TEST_REQUIRE(graphicsMod::uiTheme::hasFonts());
    dskModSettings modSettings;
    Window& modPage = modSettings;
    const std::vector<ctrlText*> texts = modPage.getCtrls<ctrlGroup>().front()->getCtrls<ctrlText>();
    const auto it =
      std::find_if(texts.begin(), texts.end(), [](const ctrlText* text) { return text->getText() == "New GUI"; });
    BOOST_TEST_REQUIRE((it != texts.end()));
    ctrlText* name = *it;
    set("ui_menu_tree", 1);
    modPage.msgPaintBefore();
    BOOST_TEST(name->isVisible());
    set("ui_menu_tree", 0);
    modPage.msgPaintBefore();
    name->setText(std::string(modPage.getSize().x, 'W'));
    set("ui_menu_tree", 1);
    modPage.msgPaintBefore();
    BOOST_TEST(!name->isVisible());
    set("ui_menu_tree", 0);
    modPage.msgPaintBefore();
    BOOST_TEST(name->isVisible());
}

BOOST_AUTO_TEST_SUITE_END()
