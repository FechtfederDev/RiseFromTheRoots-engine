// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/GraphicsModMenu.h"
#include "graphicsMod/Register.h"
#include <boost/test/unit_test.hpp>
#include <ostream>
#include <string>
#include <vector>

namespace menu = graphicsMod::menu;
namespace reg = graphicsMod::reg;

namespace {
/// A slider of a page of values as the developer menu shows it: its row of the register, its name (the text to
/// translate) and the texts of its lowest and highest value with the unit
struct Slider
{
    std::string key, name, lowest, highest;

    bool operator==(const Slider& other) const
    {
        return key == other.key && name == other.name && lowest == other.lowest && highest == other.highest;
    }
};

std::ostream& operator<<(std::ostream& out, const Slider& slider)
{
    return out << slider.key << " \"" << slider.name << "\" " << slider.lowest << " to " << slider.highest;
}

/// A page of values: its title (the text to translate), the key of its switch and its sliders in the order shown
struct Page
{
    std::string title, toggle;
    std::vector<Slider> sliders;
};

std::vector<Page> getShownPages()
{
    std::vector<Page> pages;
    for(const menu::ValuePage& page : menu::getValuePages())
    {
        BOOST_TEST_REQUIRE(page.values.size() == page.names.size(), page.title);
        Page shown{page.title, reg::entry(page.toggle).key, {}};
        for(unsigned v = 0; v < page.values.size(); v++)
        {
            const reg::Entry& e = reg::entry(page.values[v]);
            shown.sliders.push_back(Slider{e.key, page.names[v], menu::getValueText(page.values[v], e.minValue),
                                           menu::getValueText(page.values[v], e.maxValue)});
        }
        pages.push_back(shown);
    }
    return pages;
}
} // namespace

BOOST_AUTO_TEST_SUITE(GraphicsModValuePages)

// The pages of values of the developer menu in the order of their list, each with its switch and its sliders: the
// rows of the register, their names and ranges in their units
BOOST_AUTO_TEST_CASE(PagesAsShown)
{
    const std::vector<Page> expected = {
      {"Power saving",
       "power_saving",
       {
         {"power_saving_max_fps", "Highest frame rate (fps)", "0", "240"},
         {"power_saving_idle_fps", "Without input (fps)", "0", "120"},
         {"power_saving_idle_s", "Without input after (s)", "1 s", "60 s"},
         {"power_saving_background_fps", "In the background (fps)", "0", "120"},
       }},
      {"Mud bank",
       "water_mud_bank",
       {
         {"water_mud_bank_width_px", "Bank width", "2 px", "10 px"},
         {"water_mud_bank_shade_percent", "Shading", "0 %", "90 %"},
         {"water_mud_bank_rings", "Former levels", "0", "3"},
         {"water_mud_bank_ring_spacing_px", "Level spacing", "1 px", "5 px"},
         {"water_mud_bank_lip_percent", "Lip", "0 %", "60 %"},
         {"water_mud_bank_soft_px", "Softness", "0 px", "6 px"},
         {"water_mud_bank_vary_percent", "Variation", "0 %", "100 %"},
       }},
      {"Natural coast",
       "water_natural",
       {
         {"water_natural_rim_percent", "Waves at the rim of calm water", "0 %", "100 %"},
         {"water_natural_rim_period_s", "A wave at the rim of calm water every", "4 s", "16 s"},
         {"water_natural_lake_percent", "Waves on large lakes", "0 %", "100 %"},
         {"water_natural_calm_fetch_nodes", "Calm up to a fetch of", "0 nodes", "24 nodes"},
         {"water_natural_open_fetch_nodes", "Open from a fetch of", "1 nodes", "24 nodes"},
         {"water_natural_lake_from_nodes", "Lakes from a size of", "10 nodes", "2000 nodes"},
         {"water_natural_lake_full_nodes", "Large lakes from a size of", "10 nodes", "5000 nodes"},
         {"water_natural_lake_fade_nodes", "Lake waves fade behind a strait over", "0 nodes", "16 nodes"},
       }},
      {"Sun, wall light and grass",
       "wall_light",
       {
         {"sun_azimuth", "Direction of the sun (degrees)", "0", "359"},
         {"sun_elevation", "Height of the sun (degrees)", "15", "80"},
         {"wall_light_percent", "Wall light strength", "0 %", "100 %"},
         {"wall_light_slope_foot", "Foot on a shaded slope", "0", "64"},
         {"look_grass_match", "Grass colour of the colour world", "0", "100"},
         {"colour_balance_midtones_lstar", "Brighter greenland: ground and foliage (L*)", "0", "25"},
         {"terrain_hd_mip_bias_percent", "HD ground: sharpness", "-200 %", "100 %"},
       }},
      {"Colour of the mountains",
       "mountain_look",
       {
         {"mountain_colour_hue_deg", "Greenland: hue", "-30 \u00b0", "30 \u00b0"},
         {"mountain_colour_saturation_percent", "Greenland: saturation", "-100 %", "50 %"},
         {"mountain_colour_brightness_percent", "Greenland: brightness", "-30 %", "30 %"},
         {"mountain_colour_contrast_percent", "Greenland: contrast", "-50 %", "50 %"},
         {"mountain_colour_wasteland_hue_deg", "Wasteland: hue", "-30 \u00b0", "30 \u00b0"},
         {"mountain_colour_wasteland_saturation_percent", "Wasteland: saturation", "-100 %", "50 %"},
         {"mountain_colour_wasteland_brightness_percent", "Wasteland: brightness", "-30 %", "30 %"},
         {"mountain_colour_wasteland_contrast_percent", "Wasteland: contrast", "-50 %", "50 %"},
         {"mountain_colour_winter_hue_deg", "Winter world: hue", "-30 \u00b0", "30 \u00b0"},
         {"mountain_colour_winter_saturation_percent", "Winter world: saturation", "-100 %", "50 %"},
         {"mountain_colour_winter_brightness_percent", "Winter world: brightness", "-30 %", "30 %"},
         {"mountain_colour_winter_contrast_percent", "Winter world: contrast", "-50 %", "50 %"},
       }},
      {"Shadows of rocks, buildings and decoration",
       "cast_shadow",
       {
         {"cast_shadow_darkness_percent", "Darkness of the cast shadows (percent)", "25 %", "200 %"},
         {"cast_shadow_rock_length", "Length of the shadow of rocks (percent)", "100", "400"},
         {"cast_shadow_building_length", "Length of the shadow of buildings (percent)", "25", "400"},
         {"cast_shadow_deco_length", "Length of the shadow of low decoration (percent)", "100", "400"},
         {"cast_shadow_building_strength", "Darkness of the shadow of buildings (percent)", "25", "200"},
         {"cast_shadow_building_soft", "Blur of the shadow of buildings (world pixels)", "0", "32"},
         {"cast_shadow_building_foot_soft_percent", "Softness of the shadow of buildings at their foot (percent)",
          "0 %", "100 %"},
         {"cast_shadow_object_soft", "Blur of the shadow of trees, rocks and others (world pixels)", "0", "32"},
         {"cast_shadow_object_foot_soft_percent",
          "Softness of the shadow of trees, rocks and others at their foot (percent)", "0 %", "100 %"},
       }},
      {"Bank of the ice",
       "terrain_ice_rim",
       {
         {"terrain_ice_rim_px", "Width of the shade on the ice (world pixels)", "1 px", "16 px"},
         {"terrain_ice_rim_shade", "Darkness of the ice at the border (percent)", "0", "100"},
       }},
      {"Rocks in the lava",
       "lava_foot",
       {
         {"lava_foot_ring", "Ring of melt at the foot (percent)", "0", "100"},
       }},
      {"Lava glow",
       "lava_glow",
       {
         {"lava_glow_reach_nodes", "Reach", "2 nodes", "16 nodes"},
         {"lava_glow_strength_percent", "Strength", "0 %", "100 %"},
         {"lava_glow_flicker_percent", "Flicker depth", "0 %", "100 %"},
         {"lava_glow_period_s", "Flicker period", "2 s", "20 s"},
       }},
      {"Wind in the forests",
       "wind_forest",
       {
         {"wind_forest_tilt_deg", "Lean", "0 \u00b0", "15 \u00b0"},
         {"wind_forest_trunk_percent", "Rigid trunk", "0 %", "80 %"},
         {"wind_forest_speed_nodes_s", "Speed of the gusts", "1 nodes/s", "12 nodes/s"},
         {"wind_forest_width_nodes", "Width of a gust", "4 nodes", "40 nodes"},
         {"wind_forest_recoil_percent", "Swing back", "0 %", "100 %"},
         {"wind_forest_brighten_percent", "Lighter leaves", "0 %", "100 %"},
         {"wind_forest_gust_gap_s", "Gust gap", "0 s", "600 s"},
       }},
      {"Floating construction aid",
       "construction_aid_float",
       {
         {"construction_aid_pulse_percent", "Size of the pulse", "0 %", "20 %"},
         {"construction_aid_period_ms", "Length of a pulse", "500 ms", "10000 ms"},
         {"construction_aid_height_px", "Height over the shadow", "0 px", "16 px"},
         {"construction_aid_shadow_percent", "Shadow against the pulse", "-100 %", "100 %"},
         {"construction_aid_phase_percent", "Spread of the pulses", "0 %", "100 %"},
         {"construction_aid_shadow_opacity_percent", "Opacity of the shadow", "0 %", "100 %"},
       }},
      {"Plants in groups",
       "deco_clusters",
       {
         {"deco_clusters_amount_percent", "Amount (percent)", "5 %", "100 %"},
         {"deco_clusters_single_percent", "Standing alone (percent)", "0 %", "60 %"},
         {"deco_clusters_radius_nodes", "Radius of a group (nodes)", "1 nodes", "6 nodes"},
         {"deco_clusters_spacing_nodes", "Distance of the groups (nodes)", "3 nodes", "30 nodes"},
         {"deco_clusters_keep_off", "Free next to map decoration (0 off, 1 on)", "0", "1"},
       }},
      {"Far zoom shadows",
       "far_zoom_shadows",
       {
         {"far_zoom_cast_shadow", "Darkness far out", "0", "100"},
         {"cast_shadow_receive_batch", "Sorted at every zoom (0 off, 1 on)", "0", "1"},
       }},
      {"Far view military plan",
       "far_view_military_plan",
       {
         {"far_view_military_glow_percent", "Glow at full troops", "0 %", "200 %"},
         {"far_view_military_band_percent", "Band of the catapults", "0 %", "60 %"},
         {"far_view_military_troops_percent", "Size of the symbols", "0 %", "300 %"},
         {"far_view_military_band_rim", "Catapults as a rim (0 band, 1 rim)", "0", "1"},
       }},
      {"Far view map table",
       "far_view_military_table",
       {
         {"far_view_military_rune_percent", "Circle", "0 %", "200 %"},
         {"far_view_military_rune_slow_ms", "Loop of a single private", "500 ms", "20000 ms"},
         {"far_view_military_rune_fast_ms", "Loop at full troops", "500 ms", "20000 ms"},
         {"far_view_military_grid_percent", "Grid", "0 %", "100 %"},
         {"far_view_military_grid_nodes", "Nodes across a cell", "1 nodes", "6 nodes"},
         {"far_view_military_grid_width_percent", "Width of the lines", "20 %", "300 %"},
         {"far_view_military_borders", "Own border strong, others dashed", "0", "1"},
         {"far_view_military_enemy_percent", "Highlight of enemies seen", "0 %", "100 %"},
         {"far_view_military_enemy_mark", "Mark of enemies (0 off, 1 on)", "0", "1"},
         {"far_view_military_rune_nation", "Ornament of the nations (0 off, 1 on)", "0", "1"},
         {"far_view_military_rune_rise_px", "Rise of the strong (px)", "0 px", "30 px"},
         {"far_view_military_rune_motes", "Motes of the strong", "0", "16"},
         {"far_view_military_enemy_soldier_percent", "Light of enemy soldiers seen", "0 %", "100 %"},
         {"far_view_military_pulse_percent", "Pulse of the catapults (percent)", "0 %", "200 %"},
         {"far_view_military_zones_percent", "Zones of the own land (percent)", "0 %", "100 %"},
         {"far_view_military_enemy_land_percent", "Land of enemies seen (percent)", "0 %", "100 %"},
         {"far_view_military_zones_line_percent", "Lines of the zones (percent of a pixel)", "25 %", "400 %"},
         {"far_view_military_zones_spacing_px", "Spacing of the zones (pixels of the map)", "6 px", "80 px"},
         {"far_view_military_enemy_land_dot_percent", "Dots of the land of enemies (percent of a pixel)", "50 %",
          "600 %"},
         {"far_view_military_enemy_land_spacing_px", "Spacing of the dots (pixels of the map)", "6 px", "80 px"},
       }},
      {"Far view blueprint",
       "far_view",
       {
         {"far_view_blueprint_opacity_percent", "Opacity of objects", "10 %", "100 %"},
         {"far_view_blueprint_outline_percent", "Outline strength", "0 %", "100 %"},
         {"far_view_blueprint_outline_px", "Outline width", "1 px", "4 px"},
         {"far_view_blueprint_glow_percent", "Gold", "0 %", "100 %"},
         {"far_view_blueprint_highlight_outline", "Outline of the highlighted (0 off, 1 on)", "0", "1"},
       }},
      {"Far view goods and roads",
       "far_view_goods_plan",
       {
         {"far_view_goods", "Good (key W)", "0", "16"},
         {"far_view_goods_category", "Category (window of the goods)", "0", "6"},
         {"far_view_goods_up", "Suppliers of the chain (links)", "0", "2"},
         {"far_view_goods_down", "Consumers of the chain (links)", "0", "2"},
         {"far_view_goods_threads_percent", "Threads (percent)", "0 %", "100 %"},
         {"far_view_goods_tint_percent", "Tint of the roles (percent)", "0 %", "200 %"},
         {"far_view_goods_quiet_light_percent", "Light of the quiet roads (percent)", "10 %", "100 %"},
         {"far_view_goods_quiet_width_percent", "Width of the quiet roads (percent)", "20 %", "100 %"},
         {"far_view_goods_busy_width_percent", "Width of the busy roads (percent)", "50 %", "200 %"},
       }},
      {"Far view workshops",
       "far_view_economy_plan",
       {
         {"far_view_spot_radius", "Radius of the spots (nodes)", "1", "8"},
         {"far_view_opacity", "Opacity of the spots (tenths)", "1", "10"},
         {"far_view_workshop_pulse_percent", "Pulse (percent)", "0 %", "100 %"},
         {"far_view_workshop_pulse_period_s", "Period of the pulse (s)", "1 s", "20 s"},
         {"far_view_workshop_area_percent", "Work areas (percent)", "0 %", "100 %"},
         {"far_view_workshop_look", "Look of the productivity (0 to 3)", "0", "3"},
         {"far_view_workshop_plinth_ornament", "Ornament of the plate (0 gears, 1 ears)", "0", "1"},
         {"far_view_workshop_plinth_px", "Width of the plate (px)", "48 px", "160 px"},
         {"far_view_workshop_cause_below_percent", "Causes below (percent)", "0 %", "100 %"},
         {"far_view_workshop_cause_px", "Size of the causes (px)", "12 px", "48 px"},
         {"far_view_workshop_chain_percent", "Chain (percent)", "0 %", "100 %"},
         {"far_view_workshop_chain_pulse_percent", "Pulse of the chain (percent)", "0 %", "100 %"},
         {"far_view_workshop_chain_period_s", "Period of the chain (s)", "1 s", "10 s"},
         {"far_view_workshop_chain_supply_links", "Suppliers of the chain (links)", "0", "2"},
         {"far_view_workshop_chain_consumer_links", "Consumers of the chain (links)", "0", "2"},
         {"far_view_workshop_reach_rest_ms", "Rest before the reach (ms)", "0 ms", "2000 ms"},
         {"far_view_workshop_reach_percent", "Pulse of the reach (percent)", "0 %", "200 %"},
         {"far_view_workshop_chain_speed_px", "Speed of the chain (px/s)", "5 px", "200 px"},
         {"far_view_workshop_chain_outline_percent", "Outline of the chain (percent)", "0 %", "100 %"},
       }},
      {"Chronicle of the main menu",
       "ui_menu_chronicle_fx",
       {
         {"ui_menu_chronicle_light_ms", "Light of a finished building (ms)", "0 ms", "3000 ms"},
         {"ui_menu_chronicle_light_percent", "Strength of the light (percent)", "0 %", "100 %"},
       }},
      {"Messages as cards",
       "ui_post_cards",
       {
         {"ui_post_cards_s", "A card stays", "2 s", "60 s"},
         {"ui_post_cards_attack_s", "A card of an attack stays", "2 s", "60 s"},
       }},
      {"Size of the outline map",
       "ui_minimap_resize",
       {
         {"ui_minimap_edge_px", "Edge of the map (px)", "0 px", "2160 px"},
       }},
      {"Overlay font",
       "overlay_font_shown",
       {
         {"overlay_font_min_zoom_percent", "Smallest zoom of the font (percent)", "0 %", "100 %"},
       }},
    };
    const std::vector<Page> shown = getShownPages();
    BOOST_TEST_REQUIRE(shown.size() == expected.size());
    for(unsigned p = 0; p < expected.size(); p++)
    {
        BOOST_TEST_INFO(expected[p].title);
        BOOST_TEST(shown[p].title == expected[p].title);
        BOOST_TEST(shown[p].toggle == expected[p].toggle);
        BOOST_TEST(shown[p].sliders == expected[p].sliders, boost::test_tools::per_element());
    }
}

BOOST_AUTO_TEST_SUITE_END()
