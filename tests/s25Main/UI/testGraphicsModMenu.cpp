// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "RttrConfig.h"
#include "Settings.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlComboBox.h"
#include "controls/ctrlGroup.h"
#include "controls/ctrlOptionGroup.h"
#include "controls/ctrlProgress.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextButton.h"
#include "graphicsMod/GraphicsModMenu.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/GraphicsModSwitches.h"
#include "graphicsMod/TerrainLavaGround.h"
#include "graphicsMod/colourbalance/ColourBalance.h"
#include "graphicsMod/colourbalance/ColourBalanceSlots.h"
#include "ingameWindows/iwGraphicsMod.h"
#include "uiHelper/uiHelpers.hpp"
#include "rttr/test/ConfigOverride.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <map>
#include <string>
#include <utility>
#include <vector>

using K = graphicsMod::reg::Key;

namespace menu = graphicsMod::menu;
namespace switches = graphicsMod::switches;

namespace {
/// Option groups of the rows of the menu by their id (rows of the groups are inside a ctrlGroup)
void collectRows(const Window& wnd, std::map<unsigned, const ctrlOptionGroup*>& rows, unsigned& numShownCategories)
{
    for(const ctrlOptionGroup* grp : wnd.getCtrls<ctrlOptionGroup>())
        rows[grp->getID()] = grp;
    for(const ctrlGroup* grp : wnd.getCtrls<ctrlGroup>())
    {
        if(dynamic_cast<const ctrlOptionGroup*>(grp))
            continue;
        if(grp->isVisible())
            numShownCategories++;
        collectRows(*grp, rows, numShownCategories);
    }
}

/// Pages of the window after the groups of the menu: the colour balance, the pages of values, the overview and the
/// prototypes to check
unsigned getOverviewGroup()
{
    return static_cast<unsigned>(menu::getGroups().size() + 1 + menu::getValuePages().size());
}
unsigned getCheckGroup()
{
    return getOverviewGroup() + 1;
}

/// Position of the item of the key in the items
unsigned indexIn(const std::vector<menu::Item>& items, const K key)
{
    const auto it = std::find_if(items.begin(), items.end(), [key](const menu::Item& item) {
        return std::find(item.keys.begin(), item.keys.end(), key) != item.keys.end();
    });
    BOOST_TEST_REQUIRE((it != items.end()));
    return static_cast<unsigned>(it - items.begin());
}

/// Ids of the rows of the overview and of the prototypes to check, and of the button of all settings
constexpr unsigned idOverviewRow = 3100, idCheckRow = 3500, idAllSettings = 5;

/// The row of the item has one button per stage, checked for the value of the item in the running game
void checkRow(const ctrlOptionGroup& row, const menu::Item& item)
{
    const auto stages = menu::getStages(item);
    BOOST_TEST(row.getCtrls<ctrlButton>().size() == stages.size(), item.name);
    for(const unsigned value : stages)
    {
        const auto* button = row.getCtrl<ctrlTextButton>(value);
        BOOST_TEST_REQUIRE(button, item.name << " has no button " << value);
        // (a switch may name its stages, e.g. by the zoom they stand for)
        const switches::Switch* sw = switches::find(graphicsMod::reg::entry(item.stageKey).key);
        if(item.kind != menu::Kind::OnOff && value != 0)
            BOOST_TEST(button->getText() == (sw && sw->stageName ? sw->stageName(value, false) : std::to_string(value)),
                       item.name);
    }
    const unsigned current = menu::getCurrent(item);
    if(std::find(stages.begin(), stages.end(), current) != stages.end())
        BOOST_TEST(row.getSelection() == current, item.name);
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(GraphicsModMenu, uiHelper::Fixture)

// The menu is made from the items of graphicsMod::menu: every item has a row with one button per stage, set to the
// value of the item in the running game, on the page of its group or on the overview. Only the start of the map look
// by the zoom has none: the views of the far map show the map by their own switch.
BOOST_AUTO_TEST_CASE(EveryItemHasARow)
{
    const iwGraphicsMod wnd;
    std::map<unsigned, const ctrlOptionGroup*> rows;
    unsigned numShownCategories = 0;
    collectRows(wnd, rows, numShownCategories);
    BOOST_TEST(numShownCategories == 1u);
    const auto& items = menu::getItems();
    const auto& overview = menu::getOverview();
    const auto& prototypes = menu::getPrototypesToCheck();
    const auto numInGroups = static_cast<unsigned>(
      std::count_if(items.begin(), items.end(), [](const auto& i) { return menu::isShownInGroup(i); }));
    // and the buttons of the groups
    BOOST_TEST(rows.size() == numInGroups + overview.size() + prototypes.size() + 1u);
    for(unsigned i = 0; i < items.size(); i++)
    {
        const menu::Item& item = items[i];
        if(!menu::isShownInGroup(item))
        {
            const bool isOnOverview = std::any_of(overview.begin(), overview.end(),
                                                  [&item](const menu::Item& o) { return o.keys == item.keys; });
            BOOST_TEST(
              (isOnOverview || item.keys.front() == K::map_look_onset || item.keys.front() == K::map_look_exponent),
              item.name << " has no row");
            continue;
        }
        const auto it = rows.find(1000 + i);
        BOOST_TEST_REQUIRE((it != rows.end()), item.name << " has no row");
        checkRow(*it->second, item);
    }
    for(unsigned i = 0; i < overview.size(); i++)
        checkRow(*rows.at(idOverviewRow + i), overview[i]);
    for(unsigned i = 0; i < prototypes.size(); i++)
        checkRow(*rows.at(idCheckRow + i), prototypes[i]);
}

// The overview is short: the few settings of taste with the graphics set and the ground textures. The groups of all
// settings are hidden until their button shows them, hiding them again goes back to the overview.
BOOST_AUTO_TEST_CASE(OverviewIsShortAllSettingsHidden)
{
    constexpr unsigned maxOverviewRows = 8, idGroups = 1, idPage = 10;
    iwGraphicsMod wnd;
    Window& base = wnd;
    const auto* overview = wnd.getCtrl<ctrlGroup>(idPage + getOverviewGroup());
    BOOST_TEST_REQUIRE(overview);
    const size_t numRows = overview->getCtrls<ctrlOptionGroup>().size() + overview->getCtrls<ctrlComboBox>().size();
    BOOST_TEST(numRows == menu::getOverview().size() + 2u);
    BOOST_TEST(numRows <= maxOverviewRows);

    const auto countShownButtons = [&wnd] {
        const auto buttons = wnd.getCtrl<ctrlOptionGroup>(idGroups)->getCtrls<ctrlButton>();
        return std::count_if(buttons.begin(), buttons.end(), [](const ctrlButton* b) { return b->isVisible(); });
    };
    base.msgOptionGroupChange(idGroups, getOverviewGroup());
    if(countShownButtons() > 2)
        base.msgButtonClick(idAllSettings);
    // The overview and the prototypes to check
    BOOST_TEST(countShownButtons() == 2);
    BOOST_TEST(!wnd.getCtrl<ctrlButton>(2)->isVisible()); // the defaults
    base.msgButtonClick(idAllSettings);
    BOOST_TEST(countShownButtons() > 4);
    BOOST_TEST(wnd.getCtrl<ctrlButton>(2)->isVisible());
    // A page of all settings shown, hiding them shows the overview
    base.msgOptionGroupChange(idGroups, 0);
    BOOST_TEST(wnd.getCtrl<ctrlGroup>(idPage)->isVisible());
    base.msgButtonClick(idAllSettings);
    BOOST_TEST(countShownButtons() == 2);
    BOOST_TEST(!wnd.getCtrl<ctrlGroup>(idPage)->isVisible());
    BOOST_TEST(overview->isVisible());
    BOOST_TEST(wnd.getCtrl<ctrlOptionGroup>(idGroups)->getSelection() == getOverviewGroup());
}

// Every prototype of its own has a row among the prototypes to check, the newest first, so a new one shows up at the
// top by itself; a choice there acts at once and is saved
BOOST_AUTO_TEST_CASE(PrototypesToCheckNewestFirst)
{
    const auto& prototypes = menu::getPrototypesToCheck();
    for(const K key : {K::tree_smooth, K::ui_splash_tributes})
        indexIn(prototypes, key);
    for(unsigned i = 1; i < prototypes.size(); i++)
    {
        BOOST_TEST(std::string(graphicsMod::reg::entry(prototypes[i - 1].stageKey).date)
                   >= graphicsMod::reg::entry(prototypes[i].stageKey).date);
    }
    // No value of a page of values
    for(const menu::ValuePage& page : menu::getValuePages())
    {
        for(const K key : page.values)
            BOOST_TEST(std::none_of(prototypes.begin(), prototypes.end(),
                                    [key](const menu::Item& item) { return item.stageKey == key; }),
                       graphicsMod::reg::entry(key).key);
    }

    const GraphicsModSettings settingsBefore = SETTINGS.getGraphicsMod();
    const switches::Switch& sw = *switches::find("tree_smooth");
    const unsigned before = *switches::getByKey("tree_smooth");
    iwGraphicsMod wnd;
    Window& base = wnd;
    constexpr unsigned idGroups = 1, idPage = 10;
    base.msgOptionGroupChange(idGroups, getCheckGroup());
    BOOST_TEST(wnd.getCtrl<ctrlGroup>(idPage + getCheckGroup())->isVisible());
    const unsigned index = indexIn(prototypes, K::tree_smooth);
    for(const unsigned value : {1u, 0u})
    {
        base.msgGroupOptionGroupChange(idPage + getCheckGroup(), idCheckRow + index, value);
        BOOST_TEST(*switches::getByKey("tree_smooth") == value);
        BOOST_TEST(SETTINGS.getGraphicsMod().get(K::tree_smooth) == static_cast<int>(value));
    }
    SETTINGS.getGraphicsMod() = settingsBefore;
    switches::applyToGame(sw, before);
}

// The control channel may set a stage the menu does not show (the color of the water 1): the row has no button
// checked, a stage of the menu checks its button again
BOOST_AUTO_TEST_CASE(StageNotInTheMenu)
{
    const switches::Switch& sw = *switches::find("water_style");
    const unsigned before = switches::getCurrent(sw, GraphicsModSettings());
    const unsigned index = indexIn(menu::getOverview(), K::water_style);
    switches::applyToGame(sw, 1);
    {
        const iwGraphicsMod wnd;
        std::map<unsigned, const ctrlOptionGroup*> rows;
        unsigned numShownCategories = 0;
        collectRows(wnd, rows, numShownCategories);
        for(const ctrlButton* button : rows.at(idOverviewRow + index)->getCtrls<ctrlButton>())
            BOOST_TEST(!button->getCheck());
    }
    switches::applyToGame(sw, 2);
    iwGraphicsMod wnd;
    Window& base = wnd;
    std::map<unsigned, const ctrlOptionGroup*> rows;
    unsigned numShownCategories = 0;
    collectRows(wnd, rows, numShownCategories);
    const ctrlOptionGroup* row = rows.at(idOverviewRow + index);
    BOOST_TEST(row->getCtrl<ctrlButton>(2)->getCheck());
    base.msgOptionGroupChange(1, getOverviewGroup());
    switches::applyToGame(sw, 1);
    base.msgPaintBefore();
    for(const ctrlButton* button : row->getCtrls<ctrlButton>())
        BOOST_TEST(!button->getCheck());
    switches::applyToGame(sw, 2);
    base.msgPaintBefore();
    BOOST_TEST(row->getSelection() == 2u);
    switches::applyToGame(sw, before);
}

// An item chosen in the menu acts at once on the running game and is kept in the settings: the cobble ground at the
// lava off and on again without loading the game, the shadows off and darker
BOOST_AUTO_TEST_CASE(ItemActsAtOnce)
{
    const GraphicsModSettings settingsBefore = SETTINGS.getGraphicsMod();
    std::vector<std::pair<K, unsigned>> before;
    for(const K key :
        {K::terrain_lava_ground, K::cast_shadow, K::object_shadow, K::terrain_shadow, K::cast_shadow_strength})
        before.emplace_back(key, *switches::getByKey(graphicsMod::reg::entry(key).key));
    iwGraphicsMod wnd;
    Window& base = wnd;
    std::map<unsigned, const ctrlOptionGroup*> rows;
    unsigned numShownCategories = 0;
    collectRows(wnd, rows, numShownCategories);
    const auto& items = menu::getItems();

    const unsigned lava = static_cast<unsigned>(menu::findItem(K::terrain_lava_ground) - items.data());
    const unsigned group = menu::getGroupIndex(items[lava].group);
    base.msgOptionGroupChange(1, group);
    for(const unsigned value : {0u, 1u, 0u})
    {
        // The click on a button of the row (the row lies in the group of its item)
        base.msgGroupOptionGroupChange(10 + group, 1000 + lava, value);
        BOOST_TEST(graphicsMod::terrainLavaGround::getLevel() == value * 2u);
        BOOST_TEST(SETTINGS.getGraphicsMod().get(K::terrain_lava_ground) == static_cast<int>(value * 2u));
        base.msgPaintBefore();
        BOOST_TEST(rows.at(1000 + lava)->getSelection() == value);
    }

    // The shadows stand on the overview
    const unsigned shadows = idOverviewRow + indexIn(menu::getOverview(), K::cast_shadow);
    const unsigned light = getOverviewGroup();
    base.msgOptionGroupChange(1, light);
    base.msgGroupOptionGroupChange(10 + light, shadows, 0);
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::cast_shadow) == 0);
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::object_shadow) == 0);
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::terrain_shadow) == 0);
    base.msgGroupOptionGroupChange(10 + light, shadows, 4);
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::cast_shadow) == 3);
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::object_shadow) == 3);
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::terrain_shadow) == 2);
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::cast_shadow_strength) == 4);
    BOOST_TEST(*switches::getByKey("cast_shadow_strength") == 4u);
    base.msgPaintBefore();
    BOOST_TEST(rows.at(shadows)->getSelection() == 4u);

    SETTINGS.getGraphicsMod() = settingsBefore;
    for(const auto& it : before)
        switches::applyToGame(*switches::find(graphicsMod::reg::entry(it.first).key), it.second);
}

// The window shows one page and is as high as that page needs: the colour balance opens the sliders of one class at a
// time, the window keeps its right edge when it gets narrower
BOOST_AUTO_TEST_CASE(WindowFitsThePageShown)
{
    iwGraphicsMod wnd;
    Window& base = wnd;
    const unsigned balanceGroup = static_cast<unsigned>(menu::getGroups().size());
    constexpr unsigned firstGroup = 0, idPage = 10, idClass = 2320, idSlider = 2000;
    const unsigned numParams = graphicsMod::colourBalance::NUM_PARAMS;

    base.msgOptionGroupChange(1, firstGroup);
    const Extent first = wnd.getSize();
    BOOST_TEST(wnd.getCtrl<ctrlGroup>(idPage + firstGroup)->isVisible());
    base.msgOptionGroupChange(1, balanceGroup);
    BOOST_TEST(!wnd.getCtrl<ctrlGroup>(idPage + firstGroup)->isVisible());
    const auto* page = wnd.getCtrl<ctrlGroup>(idPage + balanceGroup);
    BOOST_TEST(page->isVisible());
    BOOST_TEST(wnd.getSize().y < first.y);

    // Opening a class shows its sliders and no others (the window is never lower than the list of the groups)
    base.msgGroupButtonClick(idPage + balanceGroup, idClass + 1);
    const unsigned openHeight = wnd.getSize().y;
    for(unsigned p = 0; p < numParams; p++)
    {
        BOOST_TEST(page->getCtrl<ctrlProgress>(idSlider + numParams + p)->isVisible());
        BOOST_TEST(!page->getCtrl<ctrlProgress>(idSlider + p)->isVisible());
    }
    base.msgGroupButtonClick(idPage + balanceGroup, idClass + 1);
    BOOST_TEST(wnd.getSize().y <= openHeight);
    for(unsigned p = 0; p < numParams; p++)
        BOOST_TEST(!page->getCtrl<ctrlProgress>(idSlider + numParams + p)->isVisible());
    base.msgGroupButtonClick(idPage + balanceGroup, idClass);
    BOOST_TEST(wnd.getSize().y == openHeight);

    const int rightEdge = wnd.getPos().x + static_cast<int>(wnd.getSize().x);
    base.msgOptionGroupChange(1, firstGroup);
    BOOST_TEST(wnd.getSize().x == first.x);
    BOOST_TEST(wnd.getPos().x + static_cast<int>(wnd.getSize().x) == rightEdge);
}

// The pages of sliders of the prototypes share one button of the groups, so the list of the groups and the window do
// not grow with every prototype: a list on each page chooses the page, the button shows the page chosen last
BOOST_AUTO_TEST_CASE(PrototypesShareOneButton)
{
    iwGraphicsMod wnd;
    Window& base = wnd;
    constexpr unsigned idGroups = 1, idPage = 10, idChoice = 2490;
    const auto& groups = menu::getGroups();
    const auto& items = menu::getItems();
    const unsigned firstPrototype = static_cast<unsigned>(groups.size()) + 1;
    unsigned groupsWithItems = 0;
    for(unsigned g = 0; g < groups.size(); g++)
    {
        if(std::any_of(items.begin(), items.end(), [g](const menu::Item& item) {
               return menu::getGroupIndex(item.group) == g && menu::isShownInGroup(item);
           }))
            groupsWithItems++;
    }
    // The overview, the prototypes to check, the groups with items, the colour balance and the values
    BOOST_TEST(wnd.getCtrl<ctrlOptionGroup>(idGroups)->getCtrls<ctrlButton>().size() == groupsWithItems + 4u);

    base.msgOptionGroupChange(idGroups, 0);
    const unsigned firstHeight = wnd.getSize().y;
    base.msgOptionGroupChange(idGroups, firstPrototype);
    const auto* choice = wnd.getCtrl<ctrlGroup>(idPage + firstPrototype)->getCtrl<ctrlComboBox>(idChoice);
    BOOST_TEST_REQUIRE(choice);
    const unsigned numPrototypes = choice->getNumItems();
    BOOST_TEST_REQUIRE(numPrototypes > 2u);
    BOOST_TEST(wnd.getCtrl<ctrlGroup>(idPage + firstPrototype)->isVisible());

    // The list chooses the page and shows it as chosen there
    constexpr unsigned chosen = 2;
    base.msgGroupComboSelectItem(idPage + firstPrototype, idChoice, chosen);
    for(unsigned p = 0; p < numPrototypes; p++)
        BOOST_TEST(wnd.getCtrl<ctrlGroup>(idPage + firstPrototype + p)->isVisible() == (p == chosen));
    const auto* chosenPage = wnd.getCtrl<ctrlGroup>(idPage + firstPrototype + chosen);
    BOOST_TEST(chosenPage->getCtrl<ctrlComboBox>(idChoice)->getSelection().value_or(numPrototypes) == chosen);
    // A page with few sliders is lower than the top group: the list of the groups no longer sets its height
    BOOST_TEST(wnd.getSize().y < firstHeight);

    // Back to the top group and to the prototypes: the page chosen last
    base.msgOptionGroupChange(idGroups, 0);
    BOOST_TEST(!chosenPage->isVisible());
    base.msgOptionGroupChange(idGroups, firstPrototype);
    BOOST_TEST(chosenPage->isVisible());
    BOOST_TEST(!wnd.getCtrl<ctrlGroup>(idPage + firstPrototype)->isVisible());
}

// A page of sliders may have more than ten values: every slider, its name and its value have an id of their own
BOOST_AUTO_TEST_CASE(PrototypePagesWithManyValues)
{
    iwGraphicsMod wnd;
    constexpr unsigned idPage = 10, idChoice = 2490, idSlider = 10000, idName = 20000, idValue = 30000, stride = 100;
    const unsigned firstPrototype = static_cast<unsigned>(menu::getGroups().size()) + 1;
    const unsigned numPrototypes =
      wnd.getCtrl<ctrlGroup>(idPage + firstPrototype)->getCtrl<ctrlComboBox>(idChoice)->getNumItems();
    bool manyValues = false;
    for(unsigned p = 0; p < numPrototypes; p++)
    {
        const auto* page = wnd.getCtrl<ctrlGroup>(idPage + firstPrototype + p);
        const unsigned numSliders = static_cast<unsigned>(page->getCtrls<ctrlProgress>().size());
        for(unsigned v = 0; v < numSliders; v++)
        {
            BOOST_TEST(page->getCtrl<ctrlProgress>(idSlider + stride * p + v));
            BOOST_TEST(page->getCtrl<ctrlText>(idName + stride * p + v));
            BOOST_TEST(page->getCtrl<ctrlText>(idValue + stride * p + v));
        }
        BOOST_TEST(!page->getCtrl<ctrlProgress>(idSlider + stride * p + numSliders));
        manyValues |= numSliders > 10;
    }
    BOOST_TEST(manyValues);
}

// The slots of the colour balance: a stored slot comes back with all its values and its sliders, the comparison shows
// slot 1 without changing the settings, and the slots are in their file after the window closes
BOOST_AUTO_TEST_CASE(ColourBalanceSlotsStoreRecallAndCompare)
{
    namespace cb = graphicsMod::colourBalance;
    rttr::test::TmpFolder dir;
    rttr::test::ConfigOverride userData{"USERDATA", dir.get()};
    const GraphicsModSettings settingsBefore = SETTINGS.getGraphicsMod();
    const unsigned balanceGroup = static_cast<unsigned>(menu::getGroups().size());
    constexpr unsigned idPage = 10, idSlider = 2000, idSlots = 2800;
    constexpr unsigned idStore = idSlots + cb::NUM_SLOTS, idRecall = idSlots + 2 * cb::NUM_SLOTS;
    constexpr unsigned idCompare = idSlots + 4 * cb::NUM_SLOTS + 1;
    constexpr cb::Values stored = {10, -5, -20, 7, 20, 12, -36, -15, 33, -30, 25, 3};
    auto& settings = SETTINGS.getGraphicsMod();
    {
        iwGraphicsMod wnd;
        Window& base = wnd;
        base.msgOptionGroupChange(1, balanceGroup);
        auto* page = wnd.getCtrl<ctrlGroup>(idPage + balanceGroup);
        // The heading names the landscape whose values are shown: the greenland outside of a game
        BOOST_TEST(page->getCtrl<ctrlText>(2330)->getText() == "Values of the landscape: Greenland");
        BOOST_TEST(!page->getCtrl<ctrlButton>(idRecall)->getEnabled());
        BOOST_TEST(!page->getCtrl<ctrlButton>(idCompare)->getEnabled());

        cb::setValues(settings, stored);
        base.msgGroupButtonClick(idPage + balanceGroup, idStore);
        BOOST_TEST(page->getCtrl<ctrlButton>(idRecall)->getEnabled());
        cb::setValues(settings, {});

        base.msgGroupButtonClick(idPage + balanceGroup, idCompare);
        BOOST_TEST(cb::getValues() == stored);
        BOOST_TEST(settings.get(cb::getKey(cb::Class::Building, cb::Param::Shadow)) == 0);
        base.msgGroupButtonClick(idPage + balanceGroup, idCompare);
        BOOST_TEST(cb::getValues() == cb::Values{});

        base.msgGroupButtonClick(idPage + balanceGroup, idRecall);
        BOOST_TEST(cb::getValues() == stored);
        BOOST_TEST(settings.get(cb::getKey(cb::Class::Ground, cb::Param::Saturation)) == 25);
        // Saturation of the foliage: its slider starts at -50
        BOOST_TEST(page->getCtrl<ctrlProgress>(idSlider + 6)->getPosition() == -36 + 50);

        // Closing the window during a comparison brings the current values back
        cb::setValues(settings, {});
        base.msgGroupButtonClick(idPage + balanceGroup, idCompare);
        BOOST_TEST(cb::getValues() == stored);
    }
    BOOST_TEST(cb::getValues() == cb::Values{});
    cb::Slots slots(RTTRCONFIG.expandPath(cb::SLOTS_FILE), cb::getLandscape());
    slots.load();
    BOOST_TEST(slots.get(0).isSet);
    BOOST_TEST(slots.get(0).values == stored);
    BOOST_TEST(!slots.get(0).savedAt.empty());

    cb::setValues(settings, {});
    SETTINGS.getGraphicsMod() = settingsBefore;
}

BOOST_AUTO_TEST_SUITE_END()
