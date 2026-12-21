// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GraphicsModMenu.h"
#include "GraphicsModSettings.h"
#include "GraphicsModSwitches.h"
#include "helpers/toString.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <mygettext/mygettext.h>
#include <ostream>
#include <stdexcept>

namespace graphicsMod { namespace menu {

    namespace {
        using reg::Art;
        using reg::Key;

        bool isIn(const std::vector<Key>& keys, Key key)
        {
            return std::find(keys.begin(), keys.end(), key) != keys.end();
        }

        /// Stages the menu has room for: a row with more values is a value in units, no switch
        constexpr int MAX_MENU_STAGES = 10;

        /// An accepted value in units: a slider of a page of values or more values than stages of the menu. It keeps
        /// its value, an item of the menu would set it back to its value when on.
        bool isAcceptedValue(const reg::Entry& e)
        {
            if(e.status != reg::Status::Accepted || e.art != Art::Switch || !e.saved)
                return false;
            if(e.maxValue - e.minValue >= MAX_MENU_STAGES)
                return true;
            const auto& pages = getValuePages();
            return std::any_of(pages.begin(), pages.end(),
                               [&e](const ValuePage& page) { return isIn(page.values, reg::keyOf(e)); });
        }

        bool hasItem(const reg::Entry& e)
        {
            return e.status != reg::Status::Prototype
                   && (e.art == Art::Switch || e.art == Art::Stages || e.art == Art::Diagnosis) && !isAcceptedValue(e);
        }

        /// The pages with a slider added for each further value of the register that needs the switch of a page taking
        /// them (its dependsOn), in their order there and named by their item of the menu
        std::vector<ValuePage> addDependents(std::vector<ValuePage> pages)
        {
            for(ValuePage& page : pages)
            {
                if(!page.withDependents)
                    continue;
                const char* toggle = reg::entry(page.toggle).key;
                for(const reg::Entry& e : reg::ENTRIES)
                {
                    const Key key = reg::keyOf(e);
                    if(e.art == Art::Switch && !e.onOff && std::strcmp(e.dependsOn, toggle) == 0
                       && !isIn(page.values, key))
                    {
                        page.values.push_back(key);
                        page.names.push_back(e.menuItem);
                    }
                }
            }
            return pages;
        }

        std::vector<Item> makeItems()
        {
            std::vector<Item> items;
            for(const reg::Entry& e : reg::ENTRIES)
            {
                if(!hasItem(e))
                    continue;
                const Key key = reg::keyOf(e);
                // A diagnosis is an item of its own, the others gather the rows of their group and menu item
                auto it = std::find_if(items.begin(), items.end(), [&e](const Item& item) {
                    return e.art != Art::Diagnosis && item.kind != Kind::Diagnosis
                           && std::strcmp(item.group, e.group) == 0 && std::strcmp(item.name, e.menuItem) == 0;
                });
                if(it == items.end())
                {
                    items.push_back(Item{e.group,
                                         e.subgroup,
                                         e.menuItem,
                                         e.art == Art::Diagnosis ? Kind::Diagnosis : Kind::OnOff,
                                         {},
                                         {},
                                         key});
                    it = items.end() - 1;
                }
                it->keys.push_back(key);
                if(e.art == Art::Stages)
                {
                    if(it->kind == Kind::Stages)
                        throw std::logic_error(std::string("Two stage keys in the menu item ") + e.menuItem);
                    it->kind = Kind::Stages;
                    it->stageKey = key;
                }
            }
            for(Item& item : items)
            {
                if(item.kind == Kind::Diagnosis)
                    continue;
                // Leads: the rows that do not depend on another row of the item (besides the stage key)
                for(const Key key : item.keys)
                {
                    if(item.kind == Kind::Stages && key == item.stageKey)
                        continue;
                    const reg::Entry* dependsOn = reg::find(reg::entry(key).dependsOn);
                    if(!dependsOn || !isIn(item.keys, reg::keyOf(*dependsOn)))
                        item.leads.push_back(key);
                }
                if(item.kind == Kind::OnOff)
                    item.stageKey = item.leads.empty() ? item.keys.front() : item.leads.front();
            }
            std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) {
                return getGroupIndex(a.group) < getGroupIndex(b.group);
            });
            return items;
        }

        /// An extension of the play for the players: one row on or off (on: its onValue) under its own name
        struct GameOption
        {
            Key key;
            const char* name;
        };
        /// The extensions of the play among the game options (getGameOptions), in the order shown
        constexpr std::array GAME_OPTIONS{
          GameOption{Key::far_zoom_lod, gettext_noop("Far zoom display")},
          GameOption{Key::smooth_zoom, gettext_noop("Exponential wheel acceleration")},
          GameOption{Key::far_view, gettext_noop("Views of the far map")},
        };
        /// Rows of the finer settings of the zoom (getZoomSettings), in the order shown
        constexpr std::array ZOOM_KEYS{Key::smooth_zoom_step, Key::smooth_zoom_speedup, Key::smooth_zoom_glide,
                                       Key::smooth_zoom_near, Key::smooth_zoom_ease,    Key::hold_zoom,
                                       Key::hold_zoom_speed};

        /// Rows whose items stand on the overview, in the order shown
        constexpr std::array OVERVIEW_KEYS{Key::new_look, Key::hd, Key::look_mood, Key::cast_shadow, Key::water_style};
        /// Rows that act only without the views of the far map, which show the map by their own switch
        constexpr std::array NO_MORE_ACTING_KEYS{Key::map_look_onset, Key::map_look_exponent};
        /// Name of the first group of the register in the developer menu, below the overview
        constexpr const char* GENERAL_GROUP = gettext_noop("General");
        /// The rows of the colour balance (graphicsMod::colourBalance) begin with this, it has a page of its own
        constexpr const char* COLOUR_BALANCE_PREFIX = "colour_balance_";

        /// A prototype of its own: a switch or a few stages, saved, not a value of a page of values and not tuning the
        /// row it depends on (that row has the same menu item)
        bool isPrototypeFeature(const reg::Entry& e)
        {
            if(e.status != reg::Status::Prototype || !e.saved || e.art == Art::Internal
               || e.maxValue - e.minValue >= MAX_MENU_STAGES)
                return false;
            const Key key = reg::keyOf(e);
            for(const ValuePage& page : getValuePages())
            {
                if(isIn(page.values, key))
                    return false;
            }
            const reg::Entry* dependsOn = reg::find(e.dependsOn);
            return !dependsOn || std::strcmp(dependsOn->menuItem, e.menuItem) != 0;
        }

        std::vector<unsigned> getStagesOf(const reg::Entry& e)
        {
            std::vector<unsigned> stages;
            // A prototype without stages of the menu shows all of them
            const bool isEveryStage = e.menuStages == 0 && e.status == reg::Status::Prototype;
            for(int value = e.minValue; value <= e.maxValue; value++)
            {
                if(isEveryStage || e.isMenuStage(value))
                    stages.push_back(static_cast<unsigned>(value));
            }
            return stages;
        }

        int getCurrentOf(Key key) { return static_cast<int>(switches::getByKey(reg::entry(key).key).value_or(0u)); }

        void writeString(std::ostream& out, const char* s)
        {
            out << '"';
            for(; *s; s++)
            {
                const char c = *s;
                if(c == '"' || c == '\\')
                    out << '\\' << c;
                else if(c == '\n')
                    out << "\\n";
                else
                    out << c;
            }
            out << '"';
        }

        const char* toString(reg::Tab tab)
        {
            static const std::array<const char*, reg::NUM_TABS> names = {
              "main", "hd", "terrain", "water", "lava", "deco", "roads", "light", "smoke", "font", "diagnosis"};
            return names[static_cast<unsigned>(tab)];
        }

        /// Place of a row in the developer menu for the list of the switches (the ids of the pages as in the list:
        /// German like its other fields): page, its group or title (none on the overview and the prototypes to check),
        /// the name there and the position on the page
        struct Place
        {
            const char* page;
            const char* group;
            const char* name;
            unsigned rank;
        };

        /// Position of the item with the key in the items, items.size() if none has it
        unsigned findIn(const std::vector<Item>& items, const Key key)
        {
            const auto it =
              std::find_if(items.begin(), items.end(), [key](const Item& item) { return isIn(item.keys, key); });
            return static_cast<unsigned>(it - items.begin());
        }

        Place getPlace(const Key key)
        {
            if(const unsigned i = findIn(getOverview(), key); i < getOverview().size())
                return {"uebersicht", "", getOverview()[i].name, i};
            if(const unsigned i = findIn(getPrototypesToCheck(), key); i < getPrototypesToCheck().size())
                return {"pruefen", "", getPrototypesToCheck()[i].name, i};
            if(const Item* item = findItem(key); item && isShownInGroup(*item))
            {
                const unsigned group = getGroupIndex(item->group);
                unsigned rank = 0;
                for(const Item& other : getItems())
                {
                    if(&other == item)
                        break;
                    if(getGroupIndex(other.group) == group && isShownInGroup(other))
                        rank++;
                }
                return {"alle", group == 0 ? GENERAL_GROUP : item->group, item->name, rank};
            }
            for(const ValuePage& page : getValuePages())
            {
                if(page.toggle == key)
                    return {"feinwerte", page.title, page.title, 0};
                const auto it = std::find(page.values.begin(), page.values.end(), key);
                if(it != page.values.end())
                {
                    const auto v = static_cast<unsigned>(it - page.values.begin());
                    return {"feinwerte", page.title, page.names[v], v + 1};
                }
            }
            const reg::Entry& e = reg::entry(key);
            if(std::strncmp(e.key, COLOUR_BALANCE_PREFIX, std::strlen(COLOUR_BALANCE_PREFIX)) == 0)
                return {"feinwerte", "Colour balance", e.menuItem, 0};
            return {"konsole", "", e.menuItem, 0};
        }

        const char* toString(Kind kind)
        {
            switch(kind)
            {
                case Kind::OnOff: return "an_aus";
                case Kind::Stages: return "stufen";
                case Kind::Diagnosis: return "diagnose";
            }
            return "";
        }
    } // namespace

    const std::vector<std::string>& getGroups()
    {
        static const std::vector<std::string> groups = {
          "Top level", "Sprites", "Terrain", "Water & coast", "Mountains", "Light & shadow", "Developer/diagnosis"};
        return groups;
    }

    unsigned getGroupIndex(const std::string& group)
    {
        const auto& groups = getGroups();
        const auto it = std::find(groups.begin(), groups.end(), group);
        if(it == groups.end())
            throw std::logic_error("Unknown group of the menu: " + group);
        return static_cast<unsigned>(it - groups.begin());
    }

    const std::vector<Item>& getItems()
    {
        static const std::vector<Item> items = makeItems();
        return items;
    }

    const Item* findItem(Key key)
    {
        for(const Item& item : getItems())
        {
            if(isIn(item.keys, key))
                return &item;
        }
        return nullptr;
    }

    Item makeRowItem(const Key key)
    {
        const reg::Entry& e = reg::entry(key);
        const bool isOnOff = e.minValue == 0 && e.maxValue == 1;
        if(isOnOff)
            return Item{e.group, e.subgroup, e.menuItem, Kind::OnOff, {key}, {key}, key};
        return Item{e.group, e.subgroup, e.menuItem, Kind::Stages, {key}, {}, key};
    }

    const std::vector<Item>& getGameOptions()
    {
        static const std::vector<Item> options = [] {
            std::vector<Item> items{makeRowItem(Key::ui_theme)};
            for(const GameOption& option : GAME_OPTIONS)
            {
                const reg::Entry& e = reg::entry(option.key);
                items.push_back(
                  Item{e.group, e.subgroup, option.name, Kind::OnOff, {option.key}, {option.key}, option.key});
            }
            return items;
        }();
        return options;
    }

    const std::vector<Item>& getZoomSettings()
    {
        static const std::vector<Item> settings = [] {
            std::vector<Item> items;
            items.reserve(ZOOM_KEYS.size());
            for(const Key key : ZOOM_KEYS)
                items.push_back(makeRowItem(key));
            return items;
        }();
        return settings;
    }

    const std::vector<Item>& getOverview()
    {
        static const std::vector<Item> overview = [] {
            std::vector<Item> items;
            items.reserve(OVERVIEW_KEYS.size());
            for(const Key key : OVERVIEW_KEYS)
                items.push_back(*findItem(key));
            return items;
        }();
        return overview;
    }

    const std::vector<Item>& getPrototypesToCheck()
    {
        static const std::vector<Item> prototypes = [] {
            std::vector<const reg::Entry*> features;
            for(const reg::Entry& e : reg::ENTRIES)
            {
                if(isPrototypeFeature(e))
                    features.push_back(&e);
            }
            // The newest first (the dates are ISO dates), else in the order of the register
            std::stable_sort(features.begin(), features.end(), [](const reg::Entry* a, const reg::Entry* b) {
                return std::strcmp(a->date, b->date) > 0;
            });
            std::vector<Item> items;
            items.reserve(features.size());
            for(const reg::Entry* e : features)
                items.push_back(makeRowItem(reg::keyOf(*e)));
            return items;
        }();
        return prototypes;
    }

    bool isShownInGroup(const Item& item)
    {
        const auto isOf = [&item](const auto& keys) {
            return std::any_of(keys.begin(), keys.end(), [&item](Key key) { return isIn(item.keys, key); });
        };
        return !isOf(OVERVIEW_KEYS) && !isOf(NO_MORE_ACTING_KEYS);
    }

    const std::vector<ValuePage>& getValuePages()
    {
        static const std::vector<ValuePage> listed = {
          {gettext_noop("Power saving"),
           Key::power_saving,
           {{Key::power_saving_max_fps, Key::power_saving_idle_fps, Key::power_saving_idle_s,
             Key::power_saving_background_fps}},
           {{gettext_noop("Highest frame rate (fps)"), gettext_noop("Without input (fps)"),
             gettext_noop("Without input after (s)"), gettext_noop("In the background (fps)")}}},
          {gettext_noop("Mud bank"),
           Key::water_mud_bank,
           {{Key::water_mud_bank_width_px, Key::water_mud_bank_shade_percent, Key::water_mud_bank_rings,
             Key::water_mud_bank_ring_spacing_px, Key::water_mud_bank_lip_percent, Key::water_mud_bank_soft_px,
             Key::water_mud_bank_vary_percent}},
           {{gettext_noop("Bank width"), gettext_noop("Shading"), gettext_noop("Former levels"),
             gettext_noop("Level spacing"), gettext_noop("Lip"), gettext_noop("Softness"), gettext_noop("Variation")}}},
          {gettext_noop("Sun, wall light and grass"),
           Key::wall_light,
           {{Key::sun_azimuth, Key::sun_elevation, Key::wall_light_percent, Key::wall_light_slope_foot,
             Key::look_grass_match, Key::terrain_hd_mip_bias_percent}},
           {{gettext_noop("Direction of the sun (degrees)"), gettext_noop("Height of the sun (degrees)"),
             gettext_noop("Wall light strength"), gettext_noop("Foot on a shaded slope"),
             gettext_noop("Grass colour of the colour world"), gettext_noop("HD ground: sharpness")}}},
          {gettext_noop("Colour of the mountains"),
           Key::mountain_look,
           {{Key::mountain_colour_hue_deg, Key::mountain_colour_saturation_percent,
             Key::mountain_colour_brightness_percent, Key::mountain_colour_contrast_percent,
             Key::mountain_colour_wasteland_hue_deg, Key::mountain_colour_wasteland_saturation_percent,
             Key::mountain_colour_wasteland_brightness_percent, Key::mountain_colour_wasteland_contrast_percent,
             Key::mountain_colour_winter_hue_deg, Key::mountain_colour_winter_saturation_percent,
             Key::mountain_colour_winter_brightness_percent, Key::mountain_colour_winter_contrast_percent}},
           {{gettext_noop("Greenland: hue"), gettext_noop("Greenland: saturation"),
             gettext_noop("Greenland: brightness"), gettext_noop("Greenland: contrast"), gettext_noop("Wasteland: hue"),
             gettext_noop("Wasteland: saturation"), gettext_noop("Wasteland: brightness"),
             gettext_noop("Wasteland: contrast"), gettext_noop("Winter world: hue"),
             gettext_noop("Winter world: saturation"), gettext_noop("Winter world: brightness"),
             gettext_noop("Winter world: contrast")}}},
          {gettext_noop("Shadows of rocks, buildings and decoration"),
           Key::cast_shadow,
           {{Key::cast_shadow_rock_length, Key::cast_shadow_building_length, Key::cast_shadow_deco_length,
             Key::cast_shadow_building_strength, Key::cast_shadow_building_soft}},
           {{gettext_noop("Length of the shadow of rocks (percent)"),
             gettext_noop("Length of the shadow of buildings (percent)"),
             gettext_noop("Length of the shadow of low decoration (percent)"),
             gettext_noop("Darkness of the shadow of buildings (percent)"),
             gettext_noop("Blur of the shadow of buildings (world pixels)")}}},
          {gettext_noop("Bank of the ice"),
           Key::terrain_ice_rim,
           {{Key::terrain_ice_rim_px, Key::terrain_ice_rim_shade}},
           {{gettext_noop("Width of the shade on the ice (world pixels)"),
             gettext_noop("Darkness of the ice at the border (percent)")}}},
          {gettext_noop("Rocks in the lava"),
           Key::lava_foot,
           {Key::lava_foot_ring},
           {gettext_noop("Ring of melt at the foot (percent)")}},
          {gettext_noop("Lava glow"),
           Key::lava_glow,
           {{Key::lava_glow_reach_nodes, Key::lava_glow_strength_percent, Key::lava_glow_flicker_percent,
             Key::lava_glow_period_s}},
           {{gettext_noop("Reach"), gettext_noop("Strength"), gettext_noop("Flicker depth"),
             gettext_noop("Flicker period")}}},
          {gettext_noop("Wind in the forests"),
           Key::wind_forest,
           {{Key::wind_forest_tilt_deg, Key::wind_forest_trunk_percent, Key::wind_forest_speed_nodes_s,
             Key::wind_forest_width_nodes, Key::wind_forest_recoil_percent, Key::wind_forest_brighten_percent,
             Key::wind_forest_gust_gap_s}},
           {{gettext_noop("Lean"), gettext_noop("Rigid trunk"), gettext_noop("Speed of the gusts"),
             gettext_noop("Width of a gust"), gettext_noop("Swing back"), gettext_noop("Lighter leaves"),
             gettext_noop("Gust gap")}}},
          {gettext_noop("Plants in groups"),
           Key::deco_clusters,
           {{Key::deco_clusters_amount_percent, Key::deco_clusters_single_percent, Key::deco_clusters_radius_nodes,
             Key::deco_clusters_spacing_nodes, Key::deco_clusters_keep_off}},
           {{gettext_noop("Amount (percent)"), gettext_noop("Standing alone (percent)"),
             gettext_noop("Radius of a group (nodes)"), gettext_noop("Distance of the groups (nodes)"),
             gettext_noop("Free next to map decoration (0 off, 1 on)")}}},
          {gettext_noop("Far zoom shadows"),
           Key::far_zoom_shadows,
           {{Key::far_zoom_cast_shadow, Key::cast_shadow_receive_batch}},
           {{gettext_noop("Darkness far out"), gettext_noop("Sorted at every zoom (0 off, 1 on)")}}},
          {gettext_noop("Far view military plan"),
           Key::far_view_military_plan,
           {{Key::far_view_military_glow_percent, Key::far_view_military_band_percent,
             Key::far_view_military_troops_percent, Key::far_view_military_band_rim}},
           {{gettext_noop("Glow at full troops"), gettext_noop("Band of the catapults"),
             gettext_noop("Size of the symbols"), gettext_noop("Catapults as a rim (0 band, 1 rim)")}}},
          {gettext_noop("Far view map table"),
           Key::far_view_military_table,
           {{Key::far_view_military_rune_percent, Key::far_view_military_rune_slow_ms,
             Key::far_view_military_rune_fast_ms, Key::far_view_military_grid_percent,
             Key::far_view_military_grid_nodes, Key::far_view_military_grid_width_percent,
             Key::far_view_military_borders, Key::far_view_military_enemy_percent, Key::far_view_military_enemy_mark,
             Key::far_view_military_rune_nation, Key::far_view_military_rune_rise_px, Key::far_view_military_rune_motes,
             Key::far_view_military_enemy_soldier_percent}},
           {{gettext_noop("Circle"), gettext_noop("Loop of a single private"), gettext_noop("Loop at full troops"),
             gettext_noop("Grid"), gettext_noop("Nodes across a cell"), gettext_noop("Width of the lines"),
             gettext_noop("Own border strong, others dashed"), gettext_noop("Highlight of enemies seen"),
             gettext_noop("Mark of enemies (0 off, 1 on)"), gettext_noop("Ornament of the nations (0 off, 1 on)"),
             gettext_noop("Rise of the strong (px)"), gettext_noop("Motes of the strong"),
             gettext_noop("Light of enemy soldiers seen")}},
           true},
          {gettext_noop("Far view blueprint"),
           Key::far_view,
           {{Key::far_view_blueprint_opacity_percent, Key::far_view_blueprint_outline_percent,
             Key::far_view_blueprint_outline_px, Key::far_view_blueprint_glow_percent,
             Key::far_view_blueprint_highlight_outline}},
           {{gettext_noop("Opacity of objects"), gettext_noop("Outline strength"), gettext_noop("Outline width"),
             gettext_noop("Gold"), gettext_noop("Outline of the highlighted (0 off, 1 on)")}}},
          {gettext_noop("Far view goods and roads"),
           Key::far_view_goods_plan,
           {{Key::far_view_goods, Key::far_view_goods_category, Key::far_view_goods_up, Key::far_view_goods_down,
             Key::far_view_goods_threads_percent, Key::far_view_goods_tint_percent,
             Key::far_view_goods_quiet_light_percent, Key::far_view_goods_quiet_width_percent,
             Key::far_view_goods_busy_width_percent}},
           {{gettext_noop("Good (key W)"), gettext_noop("Category (window of the goods)"),
             gettext_noop("Suppliers of the chain (links)"), gettext_noop("Consumers of the chain (links)"),
             gettext_noop("Threads (percent)"), gettext_noop("Tint of the roles (percent)"),
             gettext_noop("Light of the quiet roads (percent)"), gettext_noop("Width of the quiet roads (percent)"),
             gettext_noop("Width of the busy roads (percent)")}}},
          {gettext_noop("Far view workshops"),
           Key::far_view_economy_plan,
           {{Key::far_view_spot_radius, Key::far_view_opacity, Key::far_view_workshop_pulse_percent,
             Key::far_view_workshop_pulse_period_s, Key::far_view_workshop_area_percent, Key::far_view_workshop_look,
             Key::far_view_workshop_plinth_ornament, Key::far_view_workshop_plinth_px,
             Key::far_view_workshop_cause_below_percent, Key::far_view_workshop_cause_px,
             Key::far_view_workshop_chain_percent, Key::far_view_workshop_chain_pulse_percent,
             Key::far_view_workshop_chain_period_s, Key::far_view_workshop_chain_supply_links,
             Key::far_view_workshop_chain_consumer_links}},
           {{gettext_noop("Radius of the spots (nodes)"), gettext_noop("Opacity of the spots (tenths)"),
             gettext_noop("Pulse (percent)"), gettext_noop("Period of the pulse (s)"),
             gettext_noop("Work areas (percent)"), gettext_noop("Look of the productivity (0 to 3)"),
             gettext_noop("Ornament of the plate (0 gears, 1 ears)"), gettext_noop("Width of the plate (px)"),
             gettext_noop("Causes below (percent)"), gettext_noop("Size of the causes (px)"),
             gettext_noop("Chain (percent)"), gettext_noop("Pulse of the chain (percent)"),
             gettext_noop("Period of the chain (s)"), gettext_noop("Suppliers of the chain (links)"),
             gettext_noop("Consumers of the chain (links)")}},
           true},
          {gettext_noop("Chronicle of the main menu"),
           Key::ui_menu_chronicle_fx,
           {{Key::ui_menu_chronicle_light_ms, Key::ui_menu_chronicle_light_percent}},
           {{gettext_noop("Light of a finished building (ms)"), gettext_noop("Strength of the light (percent)")}}},
          {gettext_noop("Overlay font"),
           Key::overlay_font_shown,
           {Key::overlay_font_min_zoom_percent},
           {gettext_noop("Smallest zoom of the font (percent)")}},
        };
        // With the values of the register added where a page takes them
        static const std::vector<ValuePage> pages = addDependents(listed);
        return pages;
    }

    std::string getValueText(const Key key, const int value)
    {
        const std::string name = reg::entry(key).key;
        const auto endsWith = [&name](const std::string& unit) {
            return name.size() > unit.size() && name.compare(name.size() - unit.size(), unit.size(), unit) == 0;
        };
        if(endsWith("_px"))
            return helpers::toString(value) + " px";
        if(endsWith("_deg"))
            return helpers::toString(value) + " \u00b0";
        if(endsWith("_nodes_s"))
            return helpers::toString(value) + " " + _("nodes") + "/s";
        if(endsWith("_ms"))
            return helpers::toString(value) + " ms";
        if(endsWith("_percent"))
            return helpers::toString(value) + " %";
        if(endsWith("_s"))
            return helpers::toString(value) + " s";
        if(endsWith("_nodes"))
            return helpers::toString(value) + " " + _("nodes");
        return helpers::toString(value);
    }

    std::vector<unsigned> getStages(const Item& item)
    {
        switch(item.kind)
        {
            case Kind::OnOff: return {0u, 1u};
            case Kind::Diagnosis: return getStagesOf(reg::entry(item.stageKey));
            case Kind::Stages:
            {
                std::vector<unsigned> stages = getStagesOf(reg::entry(item.stageKey));
                if(!item.leads.empty())
                    stages.insert(stages.begin(), 0u);
                return stages;
            }
        }
        return {};
    }

    unsigned getValue(const Item& item, const std::function<int(Key)>& get)
    {
        const bool anyLeadOn =
          std::any_of(item.leads.begin(), item.leads.end(), [&get](Key key) { return get(key) != 0; });
        switch(item.kind)
        {
            case Kind::OnOff: return anyLeadOn ? 1u : 0u;
            case Kind::Diagnosis: return static_cast<unsigned>(get(item.stageKey));
            case Kind::Stages:
            {
                if(!item.leads.empty() && !anyLeadOn)
                    return 0u;
                const int stage = get(item.stageKey);
                // On, but the stage key at 0 (control channel): a value that is no stage, not "off"
                if(stage == 0 && !item.leads.empty())
                    return static_cast<unsigned>(reg::entry(item.stageKey).maxValue) + 1u;
                return static_cast<unsigned>(stage);
            }
        }
        return 0u;
    }

    unsigned getCurrent(const Item& item) { return getValue(item, getCurrentOf); }

    std::vector<std::pair<Key, int>> getRowValues(const Item& item, const unsigned value, const int stageKeyValue)
    {
        std::vector<std::pair<Key, int>> rows;
        if(item.kind == Kind::Diagnosis)
        {
            rows.emplace_back(item.stageKey, static_cast<int>(value));
            return rows;
        }
        const bool on = item.kind == Kind::OnOff ? value != 0u : (item.leads.empty() || value != 0u);
        for(const Key key : item.keys)
        {
            const reg::Entry& e = reg::entry(key);
            if(item.kind == Kind::Stages && key == item.stageKey)
            {
                // Off keeps the stage for switching on again
                rows.emplace_back(key, on ? static_cast<int>(value) : stageKeyValue);
            } else
                rows.emplace_back(key, !on && isIn(item.leads, key) ? 0 : e.onValue);
        }
        return rows;
    }

    void set(const Item& item, GraphicsModSettings& settings, const unsigned value)
    {
        const switches::Switch* stageSwitch = switches::find(reg::entry(item.stageKey).key);
        const int stageKeyValue = static_cast<int>(switches::getCurrent(*stageSwitch, settings));
        for(const auto& row : getRowValues(item, value, stageKeyValue))
            switches::set(*switches::find(reg::entry(row.first).key), settings, static_cast<unsigned>(row.second));
    }

    bool isAvailable(const Item& item)
    {
        return std::all_of(item.keys.begin(), item.keys.end(), [](Key key) {
            const switches::Switch* sw = switches::find(reg::entry(key).key);
            return !sw->available || sw->available();
        });
    }

    void toItems(GraphicsModSettings& settings)
    {
        for(const Item& item : getItems())
        {
            if(item.kind == Kind::Diagnosis)
                continue;
            const bool on = item.leads.empty()
                            || std::any_of(item.leads.begin(), item.leads.end(),
                                           [&settings](Key key) { return settings.get(key) != 0; });
            int stageKeyValue = settings.get(item.stageKey);
            unsigned value = on ? 1u : 0u;
            if(item.kind == Kind::Stages)
            {
                const reg::Entry& e = reg::entry(item.stageKey);
                if(!e.isMenuStage(stageKeyValue))
                    stageKeyValue = e.onValue;
                value = on ? static_cast<unsigned>(stageKeyValue) : 0u;
            }
            for(const auto& row : getRowValues(item, value, stageKeyValue))
            {
                if(reg::entry(row.first).saved)
                    settings.set(row.first, row.second);
            }
        }
    }

    std::vector<int> getMenuValues(Key key)
    {
        std::vector<int> values;
        const reg::Entry& e = reg::entry(key);
        const Item* item = findItem(key);
        if(!item)
        {
            if(e.status == reg::Status::Prototype || isAcceptedValue(e))
            {
                for(int value = e.minValue; value <= e.maxValue; value++)
                    values.push_back(value);
            } else
                values.push_back(e.defaultValue);
            return values;
        }
        for(const unsigned stage : getStages(*item))
        {
            // Off keeps the stage key: every stage of it
            for(const auto& row : getRowValues(*item, stage, e.onValue))
            {
                if(row.first == key && std::find(values.begin(), values.end(), row.second) == values.end())
                    values.push_back(row.second);
            }
        }
        std::sort(values.begin(), values.end());
        return values;
    }

    std::string getLabel(const Item& item) { return _(item.name); }

    std::string getGroupName(const std::string& group)
    {
        return _(group == getGroups().front() ? GENERAL_GROUP : group.c_str());
    }

    void writeJson(std::ostream& out, const std::vector<std::pair<std::string, std::string>>& otherKeys)
    {
        out << "{\n \"schema\": 1,\n \"eintraege\": [";
        bool first = true;
        for(const reg::Entry& e : reg::ENTRIES)
        {
            const Key key = reg::keyOf(e);
            const Item* item = findItem(key);
            out << (first ? "\n" : ",\n") << "  {\"key\": ";
            first = false;
            writeString(out, e.key);
            out << ", \"gruppe\": ";
            writeString(out, e.group);
            out << ", \"untergruppe\": ";
            writeString(out, e.subgroup);
            out << ", \"art\": \"" << reg::toString(e.art) << "\", \"stufen\": [";
            for(int v = e.minValue; v <= e.maxValue; v++)
                out << (v == e.minValue ? "" : ", ") << v;
            out << "], \"menuestufen\": [";
            const std::vector<int> menuValues = getMenuValues(key);
            for(unsigned i = 0; i < menuValues.size(); i++)
                out << (i ? ", " : "") << menuValues[i];
            out << "], \"default\": " << e.defaultValue << ", \"empfohlen\": " << reg::recommendedValue(key)
                << ", \"wert_an\": " << e.onValue << ", \"an_aus\": " << (e.onOff ? "true" : "false")
                << ", \"gespeichert\": " << (e.saved ? "true" : "false") << ", \"status\": \""
                << reg::toString(e.status) << "\", \"datum\": ";
            writeString(out, e.date);
            out << ", \"text\": {\"en\": ";
            writeString(out, e.text);
            out << "}, \"depends_on\": ";
            writeString(out, e.dependsOn);
            out << ", \"menuepunkt\": ";
            writeString(out, e.menuItem);
            out << ", \"punkt\": ";
            if(item)
            {
                out << "{\"art\": \"" << toString(item->kind) << "\", \"fuehrend\": "
                    << (std::find(item->leads.begin(), item->leads.end(), key) != item->leads.end() ? "true" : "false")
                    << ", \"stufenschluessel\": "
                    << (item->kind != Kind::OnOff && item->stageKey == key ? "true" : "false") << "}";
            } else
                out << "null";
            const Place place = getPlace(key);
            out << ", \"reiter\": \"" << toString(e.tab) << "\", \"f6\": {\"seite\": \"" << place.page
                << "\", \"gruppe\": ";
            writeString(out, place.group);
            out << ", \"name\": ";
            writeString(out, place.name);
            out << ", \"rang\": " << place.rank << "}}";
        }
        out << "\n ],\n \"weitere\": [";
        first = true;
        for(const auto& other : otherKeys)
        {
            out << (first ? "\n" : ",\n") << "  {\"key\": ";
            first = false;
            writeString(out, other.first.c_str());
            out << ", \"default\": ";
            writeString(out, other.second.c_str());
            out << "}";
        }
        out << "\n ]\n}\n";
    }

}} // namespace graphicsMod::menu
