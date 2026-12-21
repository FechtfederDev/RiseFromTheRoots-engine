// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GraphicsModMenu.h"
#include "GraphicsModSettings.h"
#include "GraphicsModSwitches.h"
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

        bool hasItem(const reg::Entry& e)
        {
            return e.status != reg::Status::Prototype
                   && (e.art == Art::Switch || e.art == Art::Stages || e.art == Art::Diagnosis);
        }

        bool isIn(const std::vector<Key>& keys, Key key)
        {
            return std::find(keys.begin(), keys.end(), key) != keys.end();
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

        std::vector<unsigned> getStagesOf(const reg::Entry& e)
        {
            std::vector<unsigned> stages;
            for(int value = e.minValue; value <= e.maxValue; value++)
            {
                if(e.isMenuStage(value))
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
            for(const Key key : ZOOM_KEYS)
                items.push_back(makeRowItem(key));
            return items;
        }();
        return settings;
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
            if(e.status == reg::Status::Prototype)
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

    std::string getGroupName(const std::string& group) { return _(group.c_str()); }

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
            out << "], \"default\": " << e.defaultValue << ", \"wert_an\": " << e.onValue
                << ", \"an_aus\": " << (e.onOff ? "true" : "false")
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
            out << ", \"reiter\": \"" << toString(e.tab) << "\"}";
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
