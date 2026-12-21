// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Settings.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlGroup.h"
#include "controls/ctrlOptionGroup.h"
#include "controls/ctrlTextButton.h"
#include "graphicsMod/GraphicsModMenu.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/GraphicsModSwitches.h"
#include "graphicsMod/TerrainLavaGround.h"
#include "ingameWindows/iwGraphicsMod.h"
#include "uiHelper/uiHelpers.hpp"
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
} // namespace

BOOST_FIXTURE_TEST_SUITE(GraphicsModMenu, uiHelper::Fixture)

// The menu is made from the items of graphicsMod::menu: every item has a row with one button per stage, set to the
// value of the item in the running game
BOOST_AUTO_TEST_CASE(EveryItemHasARow)
{
    const iwGraphicsMod wnd;
    std::map<unsigned, const ctrlOptionGroup*> rows;
    unsigned numShownCategories = 0;
    collectRows(wnd, rows, numShownCategories);
    BOOST_TEST(numShownCategories == 1u);
    const auto& items = menu::getItems();
    BOOST_TEST(rows.size() == items.size() + 1u); // and the buttons of the groups
    for(unsigned i = 0; i < items.size(); i++)
    {
        const menu::Item& item = items[i];
        const auto it = rows.find(1000 + i);
        BOOST_TEST_REQUIRE((it != rows.end()), item.name << " has no row");
        const auto stages = menu::getStages(item);
        BOOST_TEST(it->second->getCtrls<ctrlButton>().size() == stages.size(), item.name);
        for(const unsigned value : stages)
        {
            const auto* button = it->second->getCtrl<ctrlTextButton>(value);
            BOOST_TEST_REQUIRE(button, item.name << " has no button " << value);
            // (a switch may name its stages, e.g. by the zoom they stand for)
            const switches::Switch* sw = switches::find(graphicsMod::reg::entry(item.stageKey).key);
            if(item.kind != menu::Kind::OnOff && value != 0)
                BOOST_TEST(button->getText()
                             == (sw && sw->stageName ? sw->stageName(value, false) : std::to_string(value)),
                           item.name);
        }
        const unsigned current = menu::getCurrent(item);
        if(std::find(stages.begin(), stages.end(), current) != stages.end())
            BOOST_TEST(it->second->getSelection() == current, item.name);
    }
}

// The control channel may set a stage the menu does not show (the color of the water 1): the row has no button
// checked, a stage of the menu checks its button again
BOOST_AUTO_TEST_CASE(StageNotInTheMenu)
{
    const switches::Switch& sw = *switches::find("water_style");
    const unsigned before = switches::getCurrent(sw, GraphicsModSettings());
    const auto& items = menu::getItems();
    const unsigned index = static_cast<unsigned>(menu::findItem(K::water_style) - items.data());
    switches::applyToGame(sw, 1);
    {
        const iwGraphicsMod wnd;
        std::map<unsigned, const ctrlOptionGroup*> rows;
        unsigned numShownCategories = 0;
        collectRows(wnd, rows, numShownCategories);
        for(const ctrlButton* button : rows.at(1000 + index)->getCtrls<ctrlButton>())
            BOOST_TEST(!button->getCheck());
    }
    switches::applyToGame(sw, 2);
    iwGraphicsMod wnd;
    Window& base = wnd;
    std::map<unsigned, const ctrlOptionGroup*> rows;
    unsigned numShownCategories = 0;
    collectRows(wnd, rows, numShownCategories);
    const ctrlOptionGroup* row = rows.at(1000 + index);
    BOOST_TEST(row->getCtrl<ctrlButton>(2)->getCheck());
    base.msgOptionGroupChange(1, menu::getGroupIndex(items[index].group));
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

    const unsigned shadows = static_cast<unsigned>(menu::findItem(K::cast_shadow) - items.data());
    const unsigned light = menu::getGroupIndex(items[shadows].group);
    base.msgOptionGroupChange(1, light);
    base.msgGroupOptionGroupChange(10 + light, 1000 + shadows, 0);
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::cast_shadow) == 0);
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::object_shadow) == 0);
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::terrain_shadow) == 0);
    base.msgGroupOptionGroupChange(10 + light, 1000 + shadows, 4);
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::cast_shadow) == 3);
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::object_shadow) == 3);
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::terrain_shadow) == 2);
    BOOST_TEST(SETTINGS.getGraphicsMod().get(K::cast_shadow_strength) == 4);
    BOOST_TEST(*switches::getByKey("cast_shadow_strength") == 4u);
    base.msgPaintBefore();
    BOOST_TEST(rows.at(1000 + shadows)->getSelection() == 4u);

    SETTINGS.getGraphicsMod() = settingsBefore;
    for(const auto& it : before)
        switches::applyToGame(*switches::find(graphicsMod::reg::entry(it.first).key), it.second);
}

BOOST_AUTO_TEST_SUITE_END()
