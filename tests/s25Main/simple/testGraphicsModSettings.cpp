// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/GraphicsModMenu.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "libsiedler2/ArchivItem_Ini.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace reg = graphicsMod::reg;
using K = reg::Key;

BOOST_AUTO_TEST_SUITE(GraphicsModSettingsSuite)

namespace {
GraphicsModSettings loadSection(const libsiedler2::ArchivItem_Ini& section)
{
    GraphicsModSettings settings;
    settings.load(&section);
    return settings;
}
} // namespace

// Without a section every switch of the register has its default (the snapshot rttr/register.json keeps them), the
// packages and keys theirs
BOOST_AUTO_TEST_CASE(DefaultsWithoutSection)
{
    GraphicsModSettings settings;
    for(const reg::Entry& e : reg::ENTRIES)
        settings.set(reg::keyOf(e), e.defaultValue == e.minValue ? e.maxValue : e.minValue);
    settings.hdPackage = "foo";
    settings.wallLightK = 12;
    settings.devMenu = true;
    settings.load(nullptr);
    for(const reg::Entry& e : reg::ENTRIES)
        BOOST_TEST(settings.get(reg::keyOf(e)) == e.defaultValue, e.key);
    BOOST_TEST(settings.hdPackage.empty());
    BOOST_TEST(settings.lookPackage.empty());
    BOOST_TEST(settings.overlayFont.empty());
    BOOST_TEST(settings.wallLightK == 0);
    BOOST_TEST(!settings.devMenu);
    // Layout of the keys: F5 all effects, F6 the console, F7 shaders, F4 one feature
    BOOST_TEST((settings.allKey == KeyType::F5));
    BOOST_TEST((settings.hdKey == KeyType::F6));
    BOOST_TEST((settings.shaderKey == KeyType::F7));
    BOOST_TEST((settings.featureKey == KeyType::F4));
    BOOST_TEST(settings.featureKeyTarget == "shore");
}

// A first start has no switch in the settings: neither without a section nor with only packages and keys in it
BOOST_AUTO_TEST_CASE(FirstStartHasNoSavedSwitches)
{
    GraphicsModSettings settings;
    settings.load(nullptr);
    BOOST_TEST(!settings.hasSavedSwitches());
    libsiedler2::ArchivItem_Ini section(GraphicsModSettings::SECTION_NAME);
    section.setValue("hd_package", "hd");
    section.setValue("look_package", "look");
    BOOST_TEST(!loadSection(section).hasSavedSwitches());
    section.setValue(reg::entry(K::ui_theme).key, 0);
    const GraphicsModSettings saved = loadSection(section);
    BOOST_TEST(saved.hasSavedSwitches());
    BOOST_TEST(saved.get(K::ui_theme) == 0);
    settings.load(nullptr);
    BOOST_TEST(!settings.hasSavedSwitches());
}

// New settings are saved before the packages are known: the recommended look stays due in the file until it was given.
// A file with switches that never had the key (an older version) does not get it.
BOOST_AUTO_TEST_CASE(RecommendedLookIsDueUntilGiven)
{
    BOOST_TEST(!GraphicsModSettings().isRecommendedLookDue);
    GraphicsModSettings settings;
    settings.load(nullptr);
    BOOST_TEST(settings.isRecommendedLookDue);
    libsiedler2::ArchivItem_Ini newFile(GraphicsModSettings::SECTION_NAME);
    settings.save(newFile);
    const GraphicsModSettings secondStart = loadSection(newFile);
    BOOST_TEST(secondStart.hasSavedSwitches());
    BOOST_TEST(secondStart.isRecommendedLookDue);

    settings.isRecommendedLookDue = false;
    libsiedler2::ArchivItem_Ini given(GraphicsModSettings::SECTION_NAME);
    settings.save(given);
    BOOST_TEST(!loadSection(given).isRecommendedLookDue);
}

// Every saved switch of the register, generic: every stage is saved under its key and loaded as it was. A switch of
// the running game only is not saved.
BOOST_AUTO_TEST_CASE(SaveAndLoadEverySwitch)
{
    for(const reg::Entry& e : reg::ENTRIES)
    {
        for(int value = e.minValue; value <= e.maxValue; value++)
        {
            GraphicsModSettings settings;
            settings.set(reg::keyOf(e), value);
            BOOST_TEST(settings.get(reg::keyOf(e)) == value, e.key << "=" << value);
            libsiedler2::ArchivItem_Ini section(GraphicsModSettings::SECTION_NAME);
            settings.save(section);
            if(!e.saved)
            {
                BOOST_TEST(section.getValue(e.key, std::string("missing")) == "missing", e.key);
                continue;
            }
            BOOST_TEST(section.getValue(e.key) == std::to_string(value), e.key);
            BOOST_TEST(loadSection(section).get(reg::keyOf(e)) == value, e.key << "=" << value);
        }
    }
}

// A value of the settings file outside the stages: an on/off switch is on for every value other than 0 (as the bool
// of the settings was), stages are clamped. A missing value keeps the default, values of other keys stay. Only
// the window of the messages follows the cards as long as it has no value of its own.
BOOST_AUTO_TEST_CASE(LoadClampsEverySwitch)
{
    for(const reg::Entry& e : reg::ENTRIES)
    {
        if(!e.saved)
            continue;
        for(const int value : {e.minValue - 1, e.maxValue + 1, -100, 100, 2})
        {
            libsiedler2::ArchivItem_Ini section(GraphicsModSettings::SECTION_NAME);
            section.setValue(e.key, value);
            const int expected = e.onOff ? (value != 0 ? 1 : 0) : std::clamp(value, e.minValue, e.maxValue);
            const GraphicsModSettings loaded = loadSection(section);
            BOOST_TEST(loaded.get(reg::keyOf(e)) == expected, e.key << "=" << value);
            for(const reg::Entry& other : reg::ENTRIES)
            {
                if(&other == &e)
                    continue;
                const bool isFollowing = reg::keyOf(e) == K::ui_post_cards && reg::keyOf(other) == K::ui_post_window;
                BOOST_TEST(loaded.get(reg::keyOf(other)) == (isFollowing ? expected : other.defaultValue), other.key);
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(SaveAndLoadPackagesAndKeys)
{
    GraphicsModSettings settings;
    settings.hdPackage = "/data/hd/test";
    settings.hdPackageId = "oshd";
    settings.hdGroundPackageId = "boden-a";
    settings.texturePacks = {"tropical", "original", ""};
    settings.lookPackage = "/data/look/farbe";
    settings.overlayFont = "/data/font.ttf";
    settings.wallLightK = -35;
    settings.allKey = KeyType::F1;
    settings.hdKey = KeyType::F4;
    settings.shaderKey = KeyType::Invalid;
    settings.featureKey = KeyType::F7;
    settings.featureKeyTarget = "water";
    settings.devMenu = true;
    libsiedler2::ArchivItem_Ini section(GraphicsModSettings::SECTION_NAME);
    settings.save(section);
    BOOST_TEST(section.getValue("all_key") == "F1");
    BOOST_TEST(section.getValue("shader_key") == "none");
    BOOST_TEST(section.getValue("feature_key_target") == "water");

    const GraphicsModSettings loaded = loadSection(section);
    BOOST_TEST(loaded.hdPackage == "/data/hd/test");
    BOOST_TEST(loaded.hdPackageId == "oshd");
    BOOST_TEST(loaded.hdGroundPackageId == "boden-a");
    BOOST_TEST(section.getValue("texture_pack_green") == "tropical");
    BOOST_TEST(section.getValue("texture_pack_waste") == "original");
    BOOST_TEST(section.getValue("texture_pack_winter") == "");
    BOOST_TEST(loaded.texturePacks[0] == "tropical");
    BOOST_TEST(loaded.texturePacks[1] == "original");
    BOOST_TEST(loaded.texturePacks[2].empty());
    BOOST_TEST(loaded.lookPackage == "/data/look/farbe");
    BOOST_TEST(loaded.overlayFont == "/data/font.ttf");
    BOOST_TEST(loaded.wallLightK == -35);
    BOOST_TEST((loaded.allKey == KeyType::F1));
    BOOST_TEST((loaded.hdKey == KeyType::F4));
    BOOST_TEST((loaded.shaderKey == KeyType::Invalid));
    BOOST_TEST((loaded.featureKey == KeyType::F7));
    BOOST_TEST(loaded.featureKeyTarget == "water");
    BOOST_TEST(loaded.devMenu);

    // Outside its range wall_light_k is clamped
    libsiedler2::ArchivItem_Ini partial(GraphicsModSettings::SECTION_NAME);
    partial.setValue("wall_light_k", -400);
    BOOST_TEST(loadSection(partial).wallLightK == -100);
    partial.setValue("wall_light_k", 400);
    BOOST_TEST(loadSection(partial).wallLightK == 100);
}

// A settings file with single keys (one key per switch, no items of the menu yet) loads as the items of the menu: the
// saved switches as single keys load them (clamp of every key, bool != 0, lava_rim > 0), then menu::toItems. Internal
// and fixed rows are not read: they keep their default. The expected values were written by hand,
// not taken from the register: "shadows on" includes the shadows of the objects at the darkness "normal", the length of
// the shadows is 2 and the ground detail calm, the wet band at the coast keeps its stage (3).
BOOST_AUTO_TEST_CASE(OldSettingsOfTheUserLoadTheSameValues)
{
    // Section [graphics_mod] of a real settings file with single keys
    const std::vector<std::pair<const char*, const char*>> USER_SECTION_20261023 = {
      {"hd_package", ""},
      {"hd_world", "1"},
      {"hd_ui", "1"},
      {"look_package", ""},
      {"overlay_font", ""},
      {"new_look", "1"},
      {"look", "1"},
      {"shaders", "0"},
      {"water", "1"},
      {"water_style", "0"},
      {"water_waves", "3"},
      {"water_depth", "2"},
      {"water_swamp", "3"},
      {"water_wet", "3"},
      {"water_flecks", "1"},
      {"water_mud_wet", "0"},
      {"water_mud_shore", "2"},
      {"water_surf", "4"},
      {"water_swash", "2"},
      {"water_surf_rock", "3"},
      {"water_swash_edge", "2"},
      {"water_river", "3"},
      {"water_river_lake", "2"},
      {"water_toxic", "5"},
      {"water_reflection", "2"},
      {"water_wake", "1"},
      {"water_fish", "2"},
      {"water_route_alpha", "1"},
      {"water_figures", "0"},
      {"terrain", "1"},
      {"terrain_variation", "2"},
      {"terrain_blend", "2"},
      {"terrain_desert_edge", "3"},
      {"terrain_detail", "2"},
      {"terrain_detail_style", "1"},
      {"terrain_zoom_soft", "2"},
      {"look_reuse", "0"},
      {"look_mood", "2"},
      {"terrain_highlight", "0"},
      {"mountain", "0"},
      {"snow", "1"},
      {"mountain_edge", "2"},
      {"hd_player_smooth", "2"},
      {"mountain_tint", "3"},
      {"mountain_rock", "6"},
      {"snow_material", "0"},
      {"mountain_outcrop", "0"},
      {"terrain_shadow", "2"},
      {"terrain_shadow_length", "2"},
      {"mountain_relief", "2"},
      {"mountain_simple", "1"},
      {"mountain_erosion", "1"},
      {"mountain_color", "1"},
      {"terrain_lava_ground", "2"},
      {"terrain_winter_ground", "2"},
      {"terrain_wasteland_ground", "0"},
      {"terrain_mountain_meadow", "0"},
      {"terrain_mountain_meadow_size", "2"},
      {"lava", "1"},
      {"lava_style", "1"},
      {"lava_bright", "1"},
      {"lava_rim", "4"},
      {"lava_mountain_edge", "0"},
      {"deco", "1"},
      {"deco_density", "1"},
      {"deco_wind", "1"},
      {"deco_variation", "3"},
      {"deco_greenland", "1"},
      {"deco_wasteland", "1"},
      {"deco_winter", "1"},
      {"deco_wasteland_look", "1"},
      {"deco_wasteland_style", "1"},
      {"deco_swamp", "1"},
      {"deco_coast", "1"},
      {"deco_grass", "3"},
      {"deco_grass_fill", "3"},
      {"deco_grass_free", "1"},
      {"deco_wasteland_grass", "2"},
      {"contact_shadow", "0"},
      {"gbuffer", "1"},
      {"object_shadow", "0"},
      {"cast_shadow", "3"},
      {"cast_shadow_strength", "0"},
      {"cast_shadow_length", "0"},
      {"cast_shadow_soft", "0"},
      {"wall_light", "5"},
      {"wall_light_k", "0"},
      {"wall_light_slope", "2"},
      {"wall_light_slope_objects", "1"},
      {"wall_light_sun_height", "1"},
      {"smoke_render", "3"},
      {"fire_render", "2"},
      {"roads", "1"},
      {"roads_round", "2"},
      {"roads_detail", "2"},
      {"roads_wild", "4"},
      {"roads_holes", "1"},
      {"all_key", "F5"},
      {"hd_key", "F6"},
      {"shader_key", "F7"},
      {"feature_key", "F4"},
      {"feature_key_target", "shore"},
      {"dev_menu", "1"}};
    // Values after load and after menu::toItems, for every switch of the settings file and every internal or fixed one
    const std::vector<std::tuple<const char*, int, int>> USER_VALUES_20261023 = {{"hd_world", 1, 1},
                                                                                 {"hd_ui", 1, 1},
                                                                                 {"hd_variants", 1, 1},
                                                                                 {"mill_sails_smooth", 3, 3},
                                                                                 {"flag_pace", 1, 1},
                                                                                 {"construction_aid_hd", 1, 1},
                                                                                 {"wind_forest", 1, 1},
                                                                                 {"new_look", 1, 1},
                                                                                 {"ui_theme", 0, 0},
                                                                                 {"victory_review", 1, 1},
                                                                                 {"ui_menu_chronicle", 1, 1},
                                                                                 {"ui_menu_chronicle_at", 0, 0},
                                                                                 {"ui_menu_chronicle_full", 1, 1},
                                                                                 {"ui_menu_chronicle_nr", 0, 0},
                                                                                 {"ui_menu_chronicle_fx", 1, 1},
                                                                                 {"ui_menu_tree", 1, 1},
                                                                                 {"ui_menu_tree_at", 0, 0},
                                                                                 {"ui_loading_screen", 1, 1},
                                                                                 {"ui_map_gallery", 0, 0},
                                                                                 {"ui_minimap_picture", 1, 1},
                                                                                 {"ui_minimap_resize", 1, 1},
                                                                                 {"ui_post_cards", 1, 1},
                                                                                 {"ui_post_window", 1, 1},
                                                                                 {"smooth_zoom", 1, 1},
                                                                                 {"smooth_zoom_step", 2, 2},
                                                                                 {"smooth_zoom_speedup", 2, 2},
                                                                                 {"smooth_zoom_glide", 1, 1},
                                                                                 {"smooth_zoom_near", 2, 2},
                                                                                 {"smooth_zoom_ease", 1, 1},
                                                                                 {"look", 1, 1},
                                                                                 {"shaders", 0, 0},
                                                                                 {"water", 1, 1},
                                                                                 {"water_style", 0, 0},
                                                                                 {"water_waves", 3, 3},
                                                                                 {"water_depth", 2, 2},
                                                                                 {"water_swamp", 3, 3},
                                                                                 {"water_wet", 3, 3},
                                                                                 {"water_mud_shore", 2, 2},
                                                                                 {"water_mud_bank", 1, 1},
                                                                                 {"water_surf_winter", 3, 3},
                                                                                 {"water_surf", 4, 4},
                                                                                 {"water_floes", 1, 1},
                                                                                 {"water_floes_pack", 1, 1},
                                                                                 {"water_swash", 2, 2},
                                                                                 {"water_surf_rock", 3, 3},
                                                                                 {"water_swash_edge", 2, 2},
                                                                                 {"water_swash_follow", 1, 1},
                                                                                 {"water_river", 3, 3},
                                                                                 {"water_river_lake", 2, 2},
                                                                                 {"water_toxic", 5, 5},
                                                                                 {"water_reflection", 2, 2},
                                                                                 {"water_wake", 1, 1},
                                                                                 {"water_fish", 2, 2},
                                                                                 {"water_route_alpha", 1, 1},
                                                                                 {"terrain", 1, 1},
                                                                                 {"terrain_variation", 2, 2},
                                                                                 {"terrain_blend", 2, 2},
                                                                                 {"terrain_desert_edge", 3, 3},
                                                                                 {"terrain_detail", 2, 2},
                                                                                 {"terrain_detail_style", 1, 1},
                                                                                 {"terrain_zoom_soft", 2, 2},
                                                                                 {"terrain_ice_rim", 1, 1},
                                                                                 {"terrain_hd_materials", 1, 1},
                                                                                 {"look_mood", 2, 2},
                                                                                 {"snow", 1, 1},
                                                                                 {"hd_player_smooth", 2, 2},
                                                                                 {"terrain_shadow", 2, 2},
                                                                                 {"terrain_lava_ground", 2, 2},
                                                                                 {"terrain_mountain_meadow", 0, 0},
                                                                                 {"terrain_mountain_meadow_size", 2, 2},
                                                                                 {"mountain_look", 6, 6},
                                                                                 {"lava", 1, 1},
                                                                                 {"lava_style", 1, 1},
                                                                                 {"lava_bright", 1, 1},
                                                                                 {"lava_rim", 1, 1},
                                                                                 {"lava_look", 3, 3},
                                                                                 {"lava_foot", 1, 1},
                                                                                 {"lava_glow", 1, 1},
                                                                                 {"deco", 1, 1},
                                                                                 {"deco_density", 1, 1},
                                                                                 {"deco_wind", 1, 1},
                                                                                 {"deco_variation", 3, 3},
                                                                                 {"deco_greenland", 1, 1},
                                                                                 {"deco_wasteland", 1, 1},
                                                                                 {"deco_winter", 1, 1},
                                                                                 {"deco_wasteland_look", 1, 1},
                                                                                 {"deco_swamp", 1, 1},
                                                                                 {"deco_coast", 1, 1},
                                                                                 {"deco_grass", 3, 2},
                                                                                 {"deco_grass_fill", 3, 2},
                                                                                 {"deco_grass_free", 1, 1},
                                                                                 {"deco_wasteland_grass", 2, 2},
                                                                                 {"gbuffer", 1, 1},
                                                                                 {"object_shadow", 0, 3},
                                                                                 {"cast_shadow", 3, 3},
                                                                                 {"cast_shadow_strength", 0, 3},
                                                                                 {"cast_shadow_length", 2, 2},
                                                                                 {"cast_shadow_soft", 0, 0},
                                                                                 {"wall_light", 5, 5},
                                                                                 {"wall_light_slope", 2, 2},
                                                                                 {"wall_light_slope_objects", 1, 1},
                                                                                 {"wall_light_sun_height", 1, 1},
                                                                                 {"smoke_render", 3, 3},
                                                                                 {"fire_render", 2, 2},
                                                                                 {"roads", 1, 1},
                                                                                 {"roads_round", 2, 2},
                                                                                 {"roads_detail", 2, 2},
                                                                                 {"roads_wild", 4, 4},
                                                                                 {"roads_holes", 1, 1},
                                                                                 {"far_zoom_lod", 2, 2},
                                                                                 {"far_zoom_shadows", 3, 3},
                                                                                 {"map_look", 0, 0},
                                                                                 {"map_look_onset", 2, 2},
                                                                                 {"map_look_exponent", 7, 7},
                                                                                 {"map_look_roads", 3, 3},
                                                                                 {"map_look_traffic", 2, 2},
                                                                                 {"map_look_style", 2, 2},
                                                                                 {"map_look_border_smooth", 1, 1},
                                                                                 {"map_look_roads_smooth", 1, 1},
                                                                                 {"radius_preview", 1, 1},
                                                                                 {"far_view", 1, 1},
                                                                                 {"overlay_font_shown", 1, 1},
                                                                                 {"far_view_sites", 0, 0},
                                                                                 {"far_view_mode", 0, 0},
                                                                                 {"far_view_military_plan", 1, 1},
                                                                                 {"far_view_military_table", 1, 1},
                                                                                 {"far_view_goods_plan", 1, 1},
                                                                                 {"far_view_economy_plan", 1, 1},
                                                                                 {"hold_zoom", 0, 0},
                                                                                 {"hold_zoom_speed", 1, 1},
                                                                                 {"look_fade", 1, 1},
                                                                                 {"look_fade_time", 1, 1},
                                                                                 {"look_fade_at", 0, 0},
                                                                                 {"cloud_shadow", 1, 1},
                                                                                 {"cloud_shadow_still", 0, 0},
                                                                                 {"ground_apron", 1, 1},
                                                                                 {"ground_apron_nature", 1, 1},
                                                                                 {"ground_apron_walls_only", 1, 1},
                                                                                 {"glsl_reload", 0, 0}};

    libsiedler2::ArchivItem_Ini section(GraphicsModSettings::SECTION_NAME);
    for(const auto& it : USER_SECTION_20261023)
        section.setValue(it.first, std::string(it.second));
    GraphicsModSettings loaded = loadSection(section);
    for(const auto& it : USER_VALUES_20261023)
    {
        BOOST_TEST_REQUIRE(reg::find(std::get<0>(it)) != nullptr, std::get<0>(it));
        BOOST_TEST(loaded.get(reg::keyOf(*reg::find(std::get<0>(it)))) == std::get<1>(it), std::get<0>(it));
    }
    graphicsMod::menu::toItems(loaded);
    for(const auto& it : USER_VALUES_20261023)
        BOOST_TEST(loaded.get(reg::keyOf(*reg::find(std::get<0>(it)))) == std::get<2>(it), std::get<0>(it));
    // Every switch of the settings file and every internal or fixed one is compared (not the switches of the running
    // game only: hd, water_river_view; not the prototypes, they are newer than this file, nor the
    // values in units without an item of the menu, which keep what is saved)
    unsigned numCompared = 0;
    for(const reg::Entry& e : reg::ENTRIES)
    {
        if(e.status != reg::Status::Prototype)
            numCompared += (e.saved && graphicsMod::menu::findItem(reg::keyOf(e))) || e.art == reg::Art::Internal
                               || e.art == reg::Art::Fixed ?
                             1u :
                             0u;
    }
    BOOST_TEST(USER_VALUES_20261023.size() == numCompared);
    BOOST_TEST(loaded.featureKeyTarget == "shore");
    BOOST_TEST((loaded.allKey == KeyType::F5));
    BOOST_TEST(loaded.devMenu);
}

// The map look started and was full at zooms of a 4K screen (map_look_start, map_look_full), chosen per screen. Its
// start now follows the screen by itself: those keys are not read, the onset and the exponent keep their defaults.
BOOST_AUTO_TEST_CASE(OldZoomsOfTheMapLookLoadTheDefaultOnset)
{
    libsiedler2::ArchivItem_Ini old(GraphicsModSettings::SECTION_NAME);
    old.setValue("map_look", 3);
    old.setValue("map_look_start", 0);
    old.setValue("map_look_full", 1);
    const GraphicsModSettings loaded = loadSection(old);
    BOOST_TEST(loaded.get(reg::Key::map_look) == 3);
    BOOST_TEST(loaded.get(reg::Key::map_look_onset) == reg::entry(reg::Key::map_look_onset).defaultValue);
    BOOST_TEST(loaded.get(reg::Key::map_look_exponent) == reg::entry(reg::Key::map_look_exponent).defaultValue);
    BOOST_TEST(reg::find("map_look_start") == nullptr);
    BOOST_TEST(reg::find("map_look_full") == nullptr);
}

// A player who switched the cards off before there was a window of the messages keeps the post office of the original
BOOST_AUTO_TEST_CASE(TheWindowOfTheMessagesFollowsTheCardsInOldSettings)
{
    for(const int cards : {0, 1})
    {
        libsiedler2::ArchivItem_Ini section(GraphicsModSettings::SECTION_NAME);
        section.setValue("ui_post_cards", cards);
        BOOST_TEST(loadSection(section).get(K::ui_post_window) == cards);
        // A value of its own counts
        for(const int window : {0, 1})
        {
            section.setValue("ui_post_window", window);
            BOOST_TEST(loadSection(section).get(K::ui_post_window) == window);
            BOOST_TEST(loadSection(section).get(K::ui_post_cards) == cards);
        }
    }
}

BOOST_AUTO_TEST_CASE(OldKeysDoNotKeepTheOldLayout)
{
    // Settings file of the first versions: the game saved toggle_key and look_key with their defaults
    libsiedler2::ArchivItem_Ini old(GraphicsModSettings::SECTION_NAME);
    old.setValue("look", 1);
    old.setValue("toggle_key", "F4");
    old.setValue("look_key", "F5");
    GraphicsModSettings loaded;
    loaded.load(&old);
    BOOST_TEST((loaded.allKey == KeyType::F5));
    BOOST_TEST((loaded.hdKey == KeyType::F6));
    BOOST_TEST((loaded.shaderKey == KeyType::F7));
    BOOST_TEST((loaded.featureKey == KeyType::F4));
    // Also other old values are not taken over
    old.setValue("toggle_key", "F1");
    old.setValue("look_key", "none");
    loaded.load(&old);
    BOOST_TEST((loaded.hdKey == KeyType::F6));
    BOOST_TEST((loaded.shaderKey == KeyType::F7));
    // Saving drops them: the section is written anew
    libsiedler2::ArchivItem_Ini saved(GraphicsModSettings::SECTION_NAME);
    loaded.save(saved);
    BOOST_TEST(saved.getValue("toggle_key", std::string("missing")) == "missing");
    BOOST_TEST(saved.getValue("look_key", std::string("missing")) == "missing");
    BOOST_TEST(saved.getValue("hd_key") == "F6");
}

BOOST_AUTO_TEST_CASE(RemovedSwitchesAreIgnored)
{
    // Removed switches: an old settings file keeps their keys, loading ignores them
    // and saving drops them (the section is written anew)
    const std::vector<std::string> removed = {"snow_material",
                                              "lava_mountain_edge",
                                              "terrain_shadow_length",
                                              "mountain",
                                              "mountain_edge",
                                              "mountain_tint",
                                              "mountain_rock",
                                              "mountain_outcrop",
                                              "mountain_relief",
                                              "mountain_simple",
                                              "mountain_erosion",
                                              "mountain_color",
                                              "terrain_highlight",
                                              "contact_shadow",
                                              "water_flecks",
                                              "water_mud_wet",
                                              "water_figures",
                                              "deco_wasteland_style",
                                              "terrain_wasteland_ground",
                                              "terrain_winter_ground",
                                              "beach_flecks",
                                              "cast_shadow_ground",
                                              "deco_bare",
                                              "deco_bare_patch_percent"};
    libsiedler2::ArchivItem_Ini old(GraphicsModSettings::SECTION_NAME);
    for(const std::string& key : removed)
        old.setValue(key, 3);
    old.setValue("snow", 1);
    GraphicsModSettings loaded;
    loaded.load(&old);
    BOOST_TEST(loaded.get(K::snow) == 1);
    libsiedler2::ArchivItem_Ini saved(GraphicsModSettings::SECTION_NAME);
    loaded.save(saved);
    for(const std::string& key : removed)
        BOOST_TEST(saved.getValue(key, std::string("missing")) == "missing", key);
    BOOST_TEST(saved.getValue("snow") == "1");
}

BOOST_AUTO_TEST_CASE(FixedAndInternalValuesAreNotRead)
{
    // Lava rim (only the soft border 1, fixed), length of the shadows and style of the ground detail: every old value
    // of the settings file loads as the fixed one, and saving drops the key
    for(const int old : {0, 1, 2, 3, 4})
    {
        libsiedler2::ArchivItem_Ini ini(GraphicsModSettings::SECTION_NAME);
        for(const char* key : {"lava_rim", "cast_shadow_length", "terrain_detail_style", "deco_density"})
            ini.setValue(key, old);
        GraphicsModSettings loaded;
        loaded.load(&ini);
        BOOST_TEST(loaded.get(K::lava_rim) == 1, old);
        BOOST_TEST(loaded.get(K::cast_shadow_length) == 2, old);
        BOOST_TEST(loaded.get(K::terrain_detail_style) == 1, old);
        BOOST_TEST(loaded.get(K::deco_density) == reg::entry(K::deco_density).defaultValue, old);
        libsiedler2::ArchivItem_Ini saved(GraphicsModSettings::SECTION_NAME);
        loaded.save(saved);
        BOOST_TEST(saved.getValue("lava_rim", std::string("missing")) == "missing");
    }
    for(const reg::Entry& e : reg::ENTRIES)
    {
        if(e.art == reg::Art::Internal || e.art == reg::Art::Fixed)
        {
            BOOST_TEST(!e.saved, e.key);
            BOOST_TEST(e.onValue == e.defaultValue, e.key);
        }
    }
}

BOOST_AUTO_TEST_CASE(WetBandIsReadFromTheSettings)
{
    // Width of the wet band at the coast: default 4 without the key, a stage of the file is kept and saved, too high
    // values are clamped
    GraphicsModSettings missing;
    libsiedler2::ArchivItem_Ini empty(GraphicsModSettings::SECTION_NAME);
    missing.load(&empty);
    BOOST_TEST(missing.get(K::water_wet) == 4);
    for(const int stage : {0, 1, 3, 4, 7})
    {
        libsiedler2::ArchivItem_Ini ini(GraphicsModSettings::SECTION_NAME);
        ini.setValue("water_wet", stage);
        GraphicsModSettings loaded;
        loaded.load(&ini);
        BOOST_TEST(loaded.get(K::water_wet) == std::min(stage, 4), stage);
        graphicsMod::menu::toItems(loaded);
        BOOST_TEST(loaded.get(K::water_wet) == std::min(stage, 4), stage);
        libsiedler2::ArchivItem_Ini saved(GraphicsModSettings::SECTION_NAME);
        loaded.save(saved);
        BOOST_TEST(saved.getValue("water_wet", -1) == std::min(stage, 4), stage);
    }
}

BOOST_AUTO_TEST_CASE(OnlyFreeKeysToggle)
{
    BOOST_TEST((GraphicsModSettings::parseKeyName("F1") == KeyType::F1));
    BOOST_TEST((GraphicsModSettings::parseKeyName("F4") == KeyType::F4));
    BOOST_TEST((GraphicsModSettings::parseKeyName("F5") == KeyType::F5));
    // Keys of the cheat mode: the mod keys take them while the mod is active
    BOOST_TEST((GraphicsModSettings::parseKeyName("F6") == KeyType::F6));
    BOOST_TEST((GraphicsModSettings::parseKeyName("F7") == KeyType::F7));
    // Used by the game (F2, F3, F8-F12)
    for(const char* key : {"F2", "F3", "F8", "F9", "F10", "F11", "F12", "none", "", "f4"})
        BOOST_TEST((GraphicsModSettings::parseKeyName(key) == KeyType::Invalid), key);
    BOOST_TEST(GraphicsModSettings::getKeyName(KeyType::F4) == "F4");
    BOOST_TEST(GraphicsModSettings::getKeyName(KeyType::Invalid) == "none");
    BOOST_TEST(GraphicsModSettings::getKeyName(KeyType::F2) == "none");
}

BOOST_AUTO_TEST_SUITE_END()
