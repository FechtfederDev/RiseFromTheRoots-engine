// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/GraphicsModMenu.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/Register.h"
#include "helpers/containerUtils.h"
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace menu = graphicsMod::menu;
namespace reg = graphicsMod::reg;
using K = reg::Key;

namespace {
const menu::Item& getItem(const std::string& name)
{
    for(const menu::Item& item : menu::getItems())
    {
        if(name == item.name)
            return item;
    }
    throw std::runtime_error("No item " + name);
}

std::vector<std::string> getKeys(const std::vector<K>& keys)
{
    std::vector<std::string> names;
    for(const K key : keys)
        names.emplace_back(reg::entry(key).key);
    return names;
}

/// The values are accepted with these defaults and sliders of the page of values with the title and toggle, no item of
/// the menu
void checkPageOfValues(const std::string& title, const K toggle, const std::vector<std::pair<K, int>>& defaults)
{
    const auto& pages = menu::getValuePages();
    const auto page =
      std::find_if(pages.begin(), pages.end(), [&title](const menu::ValuePage& p) { return title == p.title; });
    BOOST_TEST_REQUIRE((page != pages.end()), title);
    BOOST_TEST((page->toggle == toggle), title);
    for(const auto& [key, value] : defaults)
    {
        const reg::Entry& e = reg::entry(key);
        BOOST_TEST_INFO(e.key);
        BOOST_TEST((e.status == reg::Status::Accepted));
        BOOST_TEST(e.defaultValue == value);
        BOOST_TEST(!menu::findItem(key));
        BOOST_TEST(helpers::contains(page->values, key));
    }
}
} // namespace

BOOST_AUTO_TEST_SUITE(GraphicsModMenuItems)

// The menu of the target picture: 80 items for the player in six groups, five for diagnosis
BOOST_AUTO_TEST_CASE(ItemsOfTheTargetPicture)
{
    using Items = std::vector<std::pair<std::string, std::string>>;
    const Items expected = {{"Top level", "New look"},
                            {"Top level", "Reach of buildings"},
                            {"Top level", "New interface"},
                            {"Top level", "Review of the game at its end"},
                            {"Top level", "Settlement chronicle"},
                            {"Top level", "Settlement chronicle size"},
                            {"Top level", "Settlement chronicle effects"},
                            {"Top level", "Main menu as a tree"},
                            {"Top level", "Loading screen"},
                            {"Top level", "Map gallery"},
                            {"Top level", "Messages as cards"},
                            {"Top level", "Maps as pictures"},
                            {"Top level", "Size of the outline map"},
                            {"Top level", "Window of the messages"},
                            {"Top level", "Smooth wheel zoom"},
                            {"Top level", "Wheel zoom step"},
                            {"Top level", "Wheel zoom speed-up"},
                            {"Top level", "Wheel zoom glide"},
                            {"Top level", "Wheel zoom near step"},
                            {"Top level", "Wheel zoom soft start"},
                            {"Top level", "Zoom keys"},
                            {"Top level", "Zoom keys speed"},
                            {"Top level", "Fade of the all key"},
                            {"Top level", "Fade time of the all key"},
                            {"Top level", "Simplify far zoom"},
                            {"Top level", "Far zoom shadows"},
                            {"Top level", "Map look far out"},
                            {"Top level", "Map look starts"},
                            {"Top level", "Map look by screen size"},
                            {"Top level", "Map look roads"},
                            {"Top level", "Map look traffic"},
                            {"Top level", "Map look style"},
                            {"Top level", "Map look smooth borders"},
                            {"Top level", "Map look smooth roads"},
                            {"Top level", "Views of the far map"},
                            {"Top level", "Far view"},
                            {"Top level", "Military as a plan"},
                            {"Top level", "Military as a map table"},
                            {"Top level", "Goods and roads as a plan"},
                            {"Top level", "Workshops as a plan"},
                            {"Top level", "Colour world"},
                            {"Sprites", "HD graphics"},
                            {"Sprites", "HD in the world"},
                            {"Sprites", "HD in windows and menus"},
                            {"Sprites", "HD variants"},
                            {"Sprites", "Smooth mill sails"},
                            {"Sprites", "Faster flags"},
                            {"Sprites", "Upscaled building site symbols"},
                            {"Sprites", "Overlay font"},
                            {"Sprites", "Wind in the forests"},
                            {"Terrain", "Ground shader"},
                            {"Terrain", "Bank of the ice"},
                            {"Terrain", "Ground detail"},
                            {"Terrain", "HD ground textures"},
                            {"Terrain", "Ground details"},
                            {"Terrain", "Shore and swamp plants"},
                            {"Terrain", "Tall grass"},
                            {"Terrain", "Ground apron"},
                            {"Terrain", "Seam at rocks"},
                            {"Terrain", "Seam only at walls"},
                            {"Terrain", "Soft roads"},
                            {"Water & coast", "Water"},
                            {"Water & coast", "Water color"},
                            {"Water & coast", "Wet band at the coast"},
                            {"Water & coast", "Mud bank"},
                            {"Water & coast", "Surf"},
                            {"Water & coast", "Surf in winter"},
                            {"Water & coast", "Ice floes"},
                            {"Water & coast", "Water decoration"},
                            {"Water & coast", "Reflections"},
                            {"Mountains", "Snow"},
                            {"Mountains", "Cobble ground"},
                            {"Mountains", "Mountain look"},
                            {"Mountains", "Lava"},
                            {"Mountains", "Lava look"},
                            {"Mountains", "Rocks in the lava"},
                            {"Mountains", "Lava glow"},
                            {"Light & shadow", "Shader look"},
                            {"Light & shadow", "Shadows"},
                            {"Light & shadow", "Cloud shadows"},
                            {"Light & shadow", "Wall light"},
                            {"Light & shadow", "Fire and smoke"},
                            {"Developer/diagnosis", "Shaders without look package"},
                            {"Developer/diagnosis", "Look passes"},
                            {"Developer/diagnosis", "GLSL from the source folder"},
                            {"Developer/diagnosis", "River view"},
                            {"Developer/diagnosis", "Shadow softness"}};
    Items items;
    for(const menu::Item& item : menu::getItems())
        items.emplace_back(item.group, item.name);
    BOOST_TEST_REQUIRE(items.size() == expected.size());
    for(unsigned i = 0; i < items.size(); i++)
        BOOST_TEST((items[i] == expected[i]),
                   items[i].first << ": " << items[i].second << " != " << expected[i].second);

    // Groups of rows
    const std::map<std::string, std::vector<std::string>> keys = {
      {"Ground shader", {"terrain", "terrain_variation", "terrain_blend", "terrain_desert_edge", "terrain_zoom_soft"}},
      {"Ground details", {"deco_greenland", "deco_wasteland", "deco_winter", "deco_wasteland_look"}},
      {"Tall grass", {"deco_grass", "deco_grass_fill", "deco_grass_free", "deco_wasteland_grass"}},
      {"Water",
       {"water", "water_waves", "water_depth", "water_swamp", "water_mud_shore", "water_swash_edge", "water_toxic",
        "water_route_alpha"}},
      {"Surf", {"water_surf", "water_swash", "water_surf_rock", "water_swash_follow"}},
      {"Ice floes", {"water_floes", "water_floes_pack"}},
      {"Water decoration", {"water_river", "water_river_lake", "water_wake", "water_fish"}},
      {"Shadows", {"terrain_shadow", "cast_shadow", "object_shadow", "cast_shadow_strength"}},
      {"Fire and smoke", {"smoke_render", "fire_render"}}};
    for(const auto& it : keys)
        BOOST_TEST((getKeys(getItem(it.first).keys) == it.second), it.first);
    // Leads: switched off with the item; the others keep their value and act only with their lead
    BOOST_TEST((getKeys(getItem("Ground shader").leads) == std::vector<std::string>{"terrain"}));
    BOOST_TEST(
      (getKeys(getItem("Tall grass").leads) == (std::vector<std::string>{"deco_grass", "deco_wasteland_grass"})));
    BOOST_TEST((getKeys(getItem("Water decoration").leads)
                == (std::vector<std::string>{"water_river", "water_wake", "water_fish"})));
    BOOST_TEST((getKeys(getItem("Shadows").leads)
                == (std::vector<std::string>{"terrain_shadow", "cast_shadow", "object_shadow"})));

    // Stages: on/off; the colour world and the color of the water without "off"; the shadows off, lighter, normal,
    // darker
    BOOST_TEST((menu::getStages(getItem("Ground shader")) == (std::vector<unsigned>{0, 1})));
    BOOST_TEST((menu::getStages(getItem("Colour world")) == (std::vector<unsigned>{0, 1, 2, 3, 4})));
    BOOST_TEST((menu::getStages(getItem("Wet band at the coast")) == (std::vector<unsigned>{0, 1, 2, 3, 4})));
    BOOST_TEST((menu::getStages(getItem("Mud bank")) == (std::vector<unsigned>{0, 1})));
    BOOST_TEST((menu::getStages(getItem("Surf in winter")) == (std::vector<unsigned>{0, 1, 2, 3})));
    BOOST_TEST((menu::getStages(getItem("Water color")) == (std::vector<unsigned>{0, 2, 3})));
    BOOST_TEST((menu::getStages(getItem("Shadows")) == (std::vector<unsigned>{0, 2, 3, 4})));
    BOOST_TEST((menu::getStages(getItem("Shadow softness")) == (std::vector<unsigned>{0, 1, 2, 3, 4})));
    BOOST_TEST((getItem("Shadows").kind == menu::Kind::Stages));
    BOOST_TEST((getItem("Shadows").stageKey == K::cast_shadow_strength));

    // No item: internal and fixed rows and values in units
    for(const K key : {K::hd_player_smooth, K::terrain_detail_style, K::cast_shadow_length, K::terrain_mountain_meadow,
                       K::water_mud_bank_width_px, K::water_mud_bank_shade_percent, K::lava_rim, K::deco, K::gbuffer,
                       K::deco_density, K::wall_light_slope, K::sun_azimuth, K::sun_elevation, K::wall_light_percent,
                       K::wall_light_slope_foot, K::look_grass_match})
        BOOST_TEST(!menu::findItem(key), reg::entry(key).key);
}

// Rules of the register for the menu, so a new row cannot break it
BOOST_AUTO_TEST_CASE(EveryRowFitsTheMenu)
{
    for(const reg::Entry& e : reg::ENTRIES)
    {
        BOOST_TEST_INFO(e.key);
        BOOST_TEST(helpers::contains(menu::getGroups(), std::string(e.group)));
        const bool stages = e.art == reg::Art::Stages || e.art == reg::Art::Diagnosis;
        // Only the stage key of an item and a diagnosis show stages of their own
        BOOST_TEST((e.menuStages != 0u) == stages);
        if(stages)
        {
            BOOST_TEST(e.isMenuStage(e.defaultValue));
            BOOST_TEST(e.isMenuStage(e.onValue));
        }
        if(e.art == reg::Art::Internal || e.art == reg::Art::Fixed)
        {
            BOOST_TEST(!e.saved);
            BOOST_TEST(e.onValue == e.defaultValue);
        }
        if(e.art == reg::Art::Switch)
            BOOST_TEST(e.defaultValue == e.onValue, "an item on by default has its rows at their value when on");
    }
    for(const menu::Item& item : menu::getItems())
    {
        BOOST_TEST_INFO(item.name);
        if(item.kind == menu::Kind::OnOff)
            BOOST_TEST(!item.leads.empty());
        if(item.kind == menu::Kind::Stages && !item.leads.empty())
            BOOST_TEST(!reg::entry(item.stageKey).isMenuStage(0), "the stage 0 is off");
    }
}

// Switching an item sets its rows: off sets the leads to 0 and keeps the others (and the stage key) for switching on
BOOST_AUTO_TEST_CASE(ItemSetsItsRows)
{
    using Rows = std::vector<std::pair<K, int>>;
    const menu::Item& shadows = getItem("Shadows");
    BOOST_TEST(
      (menu::getRowValues(shadows, 0, 4)
       == Rows{{K::terrain_shadow, 0}, {K::cast_shadow, 0}, {K::object_shadow, 0}, {K::cast_shadow_strength, 4}}));
    BOOST_TEST(
      (menu::getRowValues(shadows, 2, 4)
       == Rows{{K::terrain_shadow, 2}, {K::cast_shadow, 3}, {K::object_shadow, 3}, {K::cast_shadow_strength, 2}}));
    const menu::Item& grass = getItem("Tall grass");
    BOOST_TEST(
      (menu::getRowValues(grass, 0, 0)
       == Rows{{K::deco_grass, 0}, {K::deco_grass_fill, 2}, {K::deco_grass_free, 1}, {K::deco_wasteland_grass, 0}}));
    BOOST_TEST(
      (menu::getRowValues(grass, 1, 0)
       == Rows{{K::deco_grass, 2}, {K::deco_grass_fill, 2}, {K::deco_grass_free, 1}, {K::deco_wasteland_grass, 2}}));
    BOOST_TEST((menu::getRowValues(getItem("Water color"), 0, 3) == Rows{{K::water_style, 0}}));
    // The swash following the crest acts only with the surf: switching the surf on shows it
    const menu::Item& surf = getItem("Surf");
    BOOST_TEST((menu::getRowValues(surf, 0, 4)
                == Rows{{K::water_surf, 0}, {K::water_swash, 0}, {K::water_surf_rock, 0}, {K::water_swash_follow, 1}}));
    BOOST_TEST((menu::getRowValues(surf, 1, 4)
                == Rows{{K::water_surf, 4}, {K::water_swash, 2}, {K::water_surf_rock, 3}, {K::water_swash_follow, 1}}));

    GraphicsModSettings settings;
    const auto get = [&settings](K key) { return settings.get(key); };
    BOOST_TEST(menu::getValue(shadows, get) == 3u);
    settings.set(K::object_shadow, 0);
    settings.set(K::cast_shadow, 0);
    settings.set(K::terrain_shadow, 0);
    BOOST_TEST(menu::getValue(shadows, get) == 0u);
    settings.set(K::object_shadow, 3);
    BOOST_TEST(menu::getValue(shadows, get) == 3u);
}

// After loading, every item has one of its stages: single keys of an old file are taken as the item
BOOST_AUTO_TEST_CASE(LoadedSettingsGetItems)
{
    // The defaults are items already
    GraphicsModSettings defaults;
    menu::toItems(defaults);
    for(const reg::Entry& e : reg::ENTRIES)
        BOOST_TEST(defaults.get(reg::keyOf(e)) == e.defaultValue, e.key);

    GraphicsModSettings settings;
    // The shadows of the player: the objects off, the darkness of the preset (0)
    settings.set(K::object_shadow, 0);
    settings.set(K::cast_shadow_strength, 0);
    // A part of an item off, a stage of the water color the menu does not show
    settings.set(K::terrain_blend, 1);
    settings.set(K::water_style, 1);
    // Grass off by its lead
    settings.set(K::deco_grass, 0);
    settings.set(K::deco_wasteland_grass, 0);
    settings.set(K::deco_grass_fill, 0);
    menu::toItems(settings);
    BOOST_TEST(settings.get(K::object_shadow) == 3);
    BOOST_TEST(settings.get(K::cast_shadow_strength) == 3);
    BOOST_TEST(settings.get(K::terrain_blend) == 2);
    BOOST_TEST(settings.get(K::water_style) == 3);
    BOOST_TEST(settings.get(K::deco_grass) == 0);
    BOOST_TEST(settings.get(K::deco_wasteland_grass) == 0);
    BOOST_TEST(settings.get(K::deco_grass_fill) == 2);
    // Shadows off keep a darkness of the menu
    settings.set(K::cast_shadow, 0);
    settings.set(K::object_shadow, 0);
    settings.set(K::terrain_shadow, 0);
    settings.set(K::cast_shadow_strength, 4);
    menu::toItems(settings);
    BOOST_TEST(settings.get(K::cast_shadow) == 0);
    BOOST_TEST(settings.get(K::cast_shadow_strength) == 4);
    // A diagnosis keeps its value
    settings.set(K::cast_shadow_soft, 3);
    menu::toItems(settings);
    BOOST_TEST(settings.get(K::cast_shadow_soft) == 3);
}

// An accepted value in units (a slider of a page of values or a row with more values than the stages of the menu) has
// no item of the menu, so loading keeps what is saved instead of the value an item has when on
BOOST_AUTO_TEST_CASE(AcceptedValuesInUnitsKeepTheirValue)
{
    for(const reg::Entry& e : reg::ENTRIES)
    {
        const K key = reg::keyOf(e);
        if(e.status != reg::Status::Accepted || !e.saved || menu::findItem(key))
            continue;
        BOOST_TEST_INFO(e.key);
        BOOST_TEST((e.art == reg::Art::Switch));
        for(const int value : {e.minValue, e.maxValue})
        {
            GraphicsModSettings settings;
            settings.set(key, value);
            menu::toItems(settings);
            BOOST_TEST(settings.get(key) == value);
        }
        BOOST_TEST(menu::getMenuValues(key).size() == static_cast<unsigned>(e.maxValue - e.minValue + 1));
    }
}

// The lengths, the darkness and the blur of the shadows of rocks, buildings and low decoration are accepted values in
// units with the values of the player as their defaults: sliders of a page of values, no item of the menu
BOOST_AUTO_TEST_CASE(ShadowsOfTheObjectsOnTheirPageOfValues)
{
    checkPageOfValues("Shadows of rocks, buildings and decoration", K::cast_shadow,
                      {{K::cast_shadow_rock_length, 153},
                       {K::cast_shadow_building_length, 150},
                       {K::cast_shadow_deco_length, 232},
                       {K::cast_shadow_building_strength, 102},
                       {K::cast_shadow_building_soft, 6}});
}

// The width and the darkness of the shade along the bank of the ice are accepted values with the values of the player
BOOST_AUTO_TEST_CASE(BankOfTheIceOnItsPageOfValues)
{
    checkPageOfValues("Bank of the ice", K::terrain_ice_rim,
                      {{K::terrain_ice_rim_px, 16}, {K::terrain_ice_rim_shade, 30}});
}

// The ring of melt at the foot of rocks in the lava is an accepted value in percent with the value of the player
BOOST_AUTO_TEST_CASE(RocksInTheLavaOnTheirPageOfValues)
{
    checkPageOfValues("Rocks in the lava", K::lava_foot, {{K::lava_foot_ring, 80}});
}

// The colour of the mountains per landscape is accepted with the values of the player, sliders of its page under the
// mountain look
BOOST_AUTO_TEST_CASE(ColourOfTheMountainsOnItsPageOfValues)
{
    checkPageOfValues("Colour of the mountains", K::mountain_look,
                      {{K::mountain_colour_hue_deg, -3},
                       {K::mountain_colour_saturation_percent, 6},
                       {K::mountain_colour_brightness_percent, 5},
                       {K::mountain_colour_contrast_percent, -9},
                       {K::mountain_colour_wasteland_hue_deg, 0},
                       {K::mountain_colour_wasteland_saturation_percent, -1},
                       {K::mountain_colour_wasteland_brightness_percent, 1},
                       {K::mountain_colour_wasteland_contrast_percent, 1},
                       {K::mountain_colour_winter_hue_deg, 0},
                       {K::mountain_colour_winter_saturation_percent, 0},
                       {K::mountain_colour_winter_brightness_percent, 17},
                       {K::mountain_colour_winter_contrast_percent, 0}});
}

// The plan look of the views is accepted with values in units: sliders of the page of the views of the far map
BOOST_AUTO_TEST_CASE(BlueprintOnItsPageOfValues)
{
    checkPageOfValues("Far view blueprint", K::far_view,
                      {{K::far_view_blueprint_opacity_percent, 30},
                       {K::far_view_blueprint_outline_percent, 47},
                       {K::far_view_blueprint_outline_px, 1},
                       {K::far_view_blueprint_glow_percent, 30},
                       {K::far_view_blueprint_highlight_outline, 0}});
}

// The military view as a plan is accepted with values in units: sliders of the page of the military plan
BOOST_AUTO_TEST_CASE(MilitaryPlanOnItsPageOfValues)
{
    checkPageOfValues("Far view military plan", K::far_view_military_plan,
                      {{K::far_view_military_glow_percent, 100},
                       {K::far_view_military_band_percent, 18},
                       {K::far_view_military_troops_percent, 100},
                       {K::far_view_military_band_rim, 1}});
}

// The map table of the military view is accepted with values in units: sliders of its page, the further values of
// the register that need the map table among them
BOOST_AUTO_TEST_CASE(MapTableOnItsPageOfValues)
{
    checkPageOfValues("Far view map table", K::far_view_military_table,
                      {{K::far_view_military_rune_percent, 51},
                       {K::far_view_military_rune_slow_ms, 5902},
                       {K::far_view_military_rune_fast_ms, 4716},
                       {K::far_view_military_grid_percent, 9},
                       {K::far_view_military_grid_nodes, 2},
                       {K::far_view_military_grid_width_percent, 70},
                       {K::far_view_military_borders, 0},
                       {K::far_view_military_enemy_percent, 90},
                       {K::far_view_military_enemy_mark, 1},
                       {K::far_view_military_rune_nation, 1},
                       {K::far_view_military_rune_rise_px, 10},
                       {K::far_view_military_rune_motes, 8},
                       {K::far_view_military_enemy_soldier_percent, 80},
                       {K::far_view_military_pulse_percent, 15},
                       {K::far_view_military_zones_percent, 25},
                       {K::far_view_military_enemy_land_percent, 30},
                       {K::far_view_military_zones_line_percent, 34},
                       {K::far_view_military_zones_spacing_px, 10},
                       {K::far_view_military_enemy_land_dot_percent, 91},
                       {K::far_view_military_enemy_land_spacing_px, 10}});
}

// The goods and roads view: its plan an item of the menu, its values on its page, the chosen good none by default (the
// whole network of roads)
BOOST_AUTO_TEST_CASE(GoodsAndRoadsOnTheirPageOfValues)
{
    const menu::Item& item = getItem("Goods and roads as a plan");
    BOOST_TEST((item.kind == menu::Kind::Stages));
    BOOST_TEST((getKeys(item.keys) == std::vector<std::string>{"far_view_goods_plan"}));
    BOOST_TEST((reg::entry(K::far_view_goods_plan).status == reg::Status::Accepted));
    BOOST_TEST(reg::entry(K::far_view_goods_plan).defaultValue == 1);
    checkPageOfValues("Far view goods and roads", K::far_view_goods_plan,
                      {{K::far_view_goods, 16},
                       {K::far_view_goods_category, 0},
                       {K::far_view_goods_up, 0},
                       {K::far_view_goods_down, 0},
                       {K::far_view_goods_threads_percent, 13},
                       {K::far_view_goods_tint_percent, 22},
                       {K::far_view_goods_quiet_light_percent, 46},
                       {K::far_view_goods_quiet_width_percent, 52},
                       {K::far_view_goods_busy_width_percent, 92}});
}

// The workshops view: its plan an item of the menu, its spots, plates, causes, reach and chain on its page
BOOST_AUTO_TEST_CASE(WorkshopsOnTheirPageOfValues)
{
    const menu::Item& item = getItem("Workshops as a plan");
    BOOST_TEST((item.kind == menu::Kind::Stages));
    BOOST_TEST((getKeys(item.keys) == std::vector<std::string>{"far_view_economy_plan"}));
    BOOST_TEST((reg::entry(K::far_view_economy_plan).status == reg::Status::Accepted));
    BOOST_TEST(reg::entry(K::far_view_economy_plan).defaultValue == 1);
    checkPageOfValues("Far view workshops", K::far_view_economy_plan,
                      {{K::far_view_spot_radius, 2},
                       {K::far_view_opacity, 7},
                       {K::far_view_workshop_pulse_percent, 31},
                       {K::far_view_workshop_pulse_period_s, 4},
                       {K::far_view_workshop_area_percent, 7},
                       {K::far_view_workshop_look, 3},
                       {K::far_view_workshop_plinth_ornament, 1},
                       {K::far_view_workshop_plinth_px, 64},
                       {K::far_view_workshop_cause_below_percent, 50},
                       {K::far_view_workshop_cause_px, 19},
                       {K::far_view_workshop_reach_rest_ms, 500},
                       {K::far_view_workshop_reach_percent, 100},
                       {K::far_view_workshop_chain_percent, 94},
                       {K::far_view_workshop_chain_pulse_percent, 98},
                       {K::far_view_workshop_chain_period_s, 3},
                       {K::far_view_workshop_chain_supply_links, 1},
                       {K::far_view_workshop_chain_consumer_links, 1},
                       {K::far_view_workshop_chain_speed_px, 20},
                       {K::far_view_workshop_chain_outline_percent, 4}});
}

// The values a row gets from the menu (rttr/register.json "menuestufen", external tools set only these)
BOOST_AUTO_TEST_CASE(MenuValuesOfTheRows)
{
    BOOST_TEST((menu::getMenuValues(K::terrain) == (std::vector<int>{0, 1})));
    BOOST_TEST((menu::getMenuValues(K::terrain_blend) == (std::vector<int>{2})));
    BOOST_TEST((menu::getMenuValues(K::terrain_detail) == (std::vector<int>{0, 2})));
    BOOST_TEST((menu::getMenuValues(K::cast_shadow_strength) == (std::vector<int>{2, 3, 4})));
    BOOST_TEST((menu::getMenuValues(K::object_shadow) == (std::vector<int>{0, 3})));
    BOOST_TEST((menu::getMenuValues(K::water_style) == (std::vector<int>{0, 2, 3})));
    BOOST_TEST((menu::getMenuValues(K::water_wet) == (std::vector<int>{0, 1, 2, 3, 4})));
    // A value in units: every value of its range
    BOOST_TEST((menu::getMenuValues(K::water_mud_bank_ring_spacing_px) == (std::vector<int>{1, 2, 3, 4, 5})));
    BOOST_TEST((menu::getMenuValues(K::hd_player_smooth) == (std::vector<int>{2})));
    BOOST_TEST((menu::getMenuValues(K::cast_shadow_soft) == (std::vector<int>{0, 1, 2, 3, 4})));
    // The register for external tools carries them for every row, with the value of "on"
    std::stringstream json;
    menu::writeJson(json);
    boost::property_tree::ptree tree;
    boost::property_tree::read_json(json, tree);
    unsigned rows = 0;
    for(const auto& row : tree.get_child("eintraege"))
    {
        const reg::Entry& e = reg::ENTRIES.at(rows++);
        BOOST_TEST_CONTEXT(e.key)
        {
            BOOST_TEST(row.second.get<std::string>("key") == e.key);
            std::vector<int> values;
            for(const auto& value : row.second.get_child("menuestufen"))
                values.push_back(value.second.get_value<int>());
            BOOST_TEST(values == menu::getMenuValues(reg::keyOf(e)), boost::test_tools::per_element());
            BOOST_TEST(row.second.get<int>("wert_an") == e.onValue);
        }
    }
    BOOST_TEST(rows == reg::ENTRIES.size());
}

BOOST_AUTO_TEST_SUITE_END()
