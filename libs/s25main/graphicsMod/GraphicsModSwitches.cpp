// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GraphicsModSwitches.h"
#include "GraphicsModSettings.h"
#include "graphicsMod/core/GpuPreference.h"
#include "s25util/Log.h"
#include <algorithm>
#include <mygettext/mygettext.h>
#include <string>
#include <utility>

namespace graphicsMod { namespace switches {

    namespace {
        using K = reg::Key;

        /// Rows of the register in the order of the menu: by tab, within a tab as in the register
        std::vector<Switch> makeTable()
        {
            std::vector<Switch> table;
            for(const reg::Entry& e : reg::ENTRIES)
            {
                table.push_back(Switch{e.key, e.tab, e.minValue, e.maxValue, reg::keyOf(e), nullptr, nullptr, nullptr,
                                       nullptr, nullptr, nullptr, e.text});
                for(const Hooks& h : getHooks())
                {
                    if(h.key == table.back().regKey)
                    {
                        table.back().apply = h.apply;
                        table.back().current = h.current;
                        table.back().available = h.available;
                        table.back().toggle = h.toggle;
                        table.back().problem = h.problem;
                        table.back().stageName = h.stageName;
                    }
                }
            }
            std::stable_sort(table.begin(), table.end(),
                             [](const Switch& a, const Switch& b) { return a.group < b.group; });
            return table;
        }

        /// Internal and fixed rows are no keys of the settings file: their default (control channel: any stage)
        bool isInternal(const Switch& sw)
        {
            return sw.getEntry().art == reg::Art::Internal || sw.getEntry().art == reg::Art::Fixed;
        }
    } // namespace

    const reg::Entry& Switch::getEntry() const { return reg::entry(regKey); }

    bool Switch::isSaved() const { return getEntry().saved; }

    bool Switch::isOnOff() const { return getEntry().onOff; }

    unsigned Switch::getValue(const GraphicsModSettings& settings) const
    {
        return isSaved() ? static_cast<unsigned>(settings.get(regKey)) : 0u;
    }

    void Switch::setValue(GraphicsModSettings& settings, unsigned value) const
    {
        if(isSaved())
            settings.set(regKey, std::clamp(static_cast<int>(value), minValue, maxValue));
    }

    const std::vector<Switch>& getAll()
    {
        static const std::vector<Switch> table = makeTable();
        return table;
    }

    const std::vector<std::string>& getOtherKeys()
    {
        static const std::vector<std::string> keys = {"hd_package",
                                                      "hd_package_id",
                                                      "hd_ground_package_id",
                                                      "texture_pack_green",
                                                      "texture_pack_waste",
                                                      "texture_pack_winter",
                                                      "texture_pack_on",
                                                      "look_package",
                                                      "overlay_font",
                                                      "all_key",
                                                      "hd_key",
                                                      "shader_key",
                                                      "feature_key",
                                                      "feature_key_target",
                                                      "dev_menu",
                                                      "wall_light_k"};
        return keys;
    }

    const Switch* find(const std::string& key)
    {
        for(const Switch& sw : getAll())
        {
            if(key == sw.key)
                return &sw;
        }
        return nullptr;
    }

    std::string getLabel(const Switch& sw) { return _(sw.label); }

    unsigned getCurrent(const Switch& sw, const GraphicsModSettings& /*settings*/)
    {
        if(sw.current)
            return static_cast<unsigned>(std::clamp(static_cast<int>(sw.current()), sw.minValue, sw.maxValue));
        return static_cast<unsigned>(reg::value(sw.regKey));
    }

    unsigned getDefault(const Switch& sw) { return static_cast<unsigned>(sw.getEntry().defaultValue); }

    void applyToGame(const Switch& sw, unsigned value)
    {
        if(sw.apply)
            sw.apply(value);
        else
            reg::set(sw.regKey, static_cast<int>(value));
    }

    std::string setByKey(const std::string& key, int value)
    {
        const Switch* sw = find(key);
        if(!sw)
            return "unknown key '" + key + "'";
        if(value < sw->minValue || value > sw->maxValue)
        {
            return "'" + key + "' must be " + std::to_string(sw->minValue) + " to " + std::to_string(sw->maxValue)
                   + ", not " + std::to_string(value);
        }
        if(sw->available && !sw->available())
            return "'" + key + "': nothing loaded the switch acts on";
        applyToGame(*sw, static_cast<unsigned>(value));
        return {};
    }

    std::optional<unsigned> getByKey(const std::string& key)
    {
        const Switch* sw = find(key);
        if(!sw)
            return std::nullopt;
        if(sw->current)
            return static_cast<unsigned>(std::clamp(static_cast<int>(sw->current()), sw->minValue, sw->maxValue));
        return static_cast<unsigned>(reg::value(sw->regKey));
    }

    bool isAvailable(const Switch& sw) { return !sw.available || sw.available(); }

    std::optional<bool> toggle(const Switch& sw, const unsigned offValue, const unsigned onValue)
    {
        if(!isAvailable(sw))
            return std::nullopt;
        if(sw.toggle)
        {
            if(!sw.toggle())
                return std::nullopt;
        } else
            applyToGame(sw, getCurrent(sw, GraphicsModSettings()) > offValue ? offValue : onValue);
        return getCurrent(sw, GraphicsModSettings()) > offValue;
    }

    std::string getProblem(const Switch& sw) { return sw.problem ? sw.problem() : std::string(); }

    void set(const Switch& sw, GraphicsModSettings& settings, unsigned value)
    {
        value = static_cast<unsigned>(std::clamp(static_cast<int>(value), sw.minValue, sw.maxValue));
        sw.setValue(settings, value);
        if(!sw.available || sw.available())
            applyToGame(sw, value);
    }

    void restoreDefaults(GraphicsModSettings& settings)
    {
        for(const Switch& sw : getAll())
        {
            if(sw.isSaved())
                set(sw, settings, getDefault(sw));
            else if(isInternal(sw))
                applyToGame(sw, getDefault(sw));
        }
    }

    void applyRecommended(GraphicsModSettings& settings)
    {
        for(const reg::Recommendation& r : reg::RECOMMENDED)
            set(*find(reg::entry(r.key).key), settings, static_cast<unsigned>(r.value));
    }

    void applyRecommendedToUnchanged(GraphicsModSettings& settings)
    {
        for(const reg::Recommendation& r : reg::RECOMMENDED)
        {
            const reg::Entry& entry = reg::entry(r.key);
            if(settings.get(r.key) == entry.defaultValue)
                set(*find(entry.key), settings, static_cast<unsigned>(r.value));
        }
    }

    void applyAtStart(const GraphicsModSettings& settings)
    {
        if(gpuPreference::isRequested())
            LOG.write("Graphics mod: the executable asks for the dedicated GPU of laptops with two GPUs\n");
        for(const Switch& sw : getAll())
        {
            // The main switch of the new look hides the others at the start (below), it does not switch them
            if(sw.isSaved() && sw.regKey != K::new_look)
                applyToGame(sw, sw.getValue(settings));
            else if(isInternal(sw))
                applyToGame(sw, getDefault(sw));
        }
    }

}} // namespace graphicsMod::switches
