// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "mygettext/mygettext.h"
#include <array>
#include <string>

/// Register of the graphics mod: one table of all its switches. Every family brings its own list of rows
/// (graphicsMod/<family>/switches.inc, merged in RegisterFamilies.inc), each row gives the key in the settings and in
/// the control channel, the stages, the default, the state of the switch and its label. The register holds the value
/// of every switch in the running game: features read it (pull, reg::value) and remember reg::version() if they keep
/// something made from it. So the register knows no feature.
/// Display only: nothing here touches game state, savegames, replays or network.
namespace graphicsMod { namespace reg {

    /// Tab of the developer menu (iwGraphicsMod) until the menu follows group and subgroup
    enum class Tab
    {
        Main,
        Hd,
        Terrain,
        Water,
        Lava,
        Deco,
        Roads,
        Light,
        Smoke,
        Font,
        Diagnosis
    };
    constexpr unsigned NUM_TABS = static_cast<unsigned>(Tab::Diagnosis) + 1;

    /// What the switch is for the user (graphicsMod::menu): a row of an on/off item of the menu (Switch), the row whose
    /// stages a stage item shows (Stages), a parameter without item (Internal) or a fixed behaviour (Fixed) (both not
    /// in the settings file, their default; the control channel sets them), a view for diagnosis or a key
    enum class Art
    {
        Switch,
        Stages,
        Internal,
        Diagnosis,
        Fixed,
        Key
    };
    /// State of a switch in its life: a prototype not reviewed yet, accepted, a diagnosis, or rejected
    /// (gets removed)
    enum class Status
    {
        Prototype,
        Accepted,
        Diagnosis,
        Rejected
    };

    /// Every switch of the register, named by its key
    enum class Key : unsigned
    {
#define GM_SWITCH(key, ...) key,
#define GM_VALUE_PAGE(...)
#define GM_SLIDER(...)
#include "graphicsMod/RegisterFamilies.inc"
#undef GM_SWITCH
#undef GM_VALUE_PAGE
#undef GM_SLIDER
    };

    struct Entry
    {
        /// Key in the section [graphics_mod] of the settings, in the control channel and in scenes
        const char* key;
        Tab tab;
        /// On/off switch: a saved value other than 0 means on (as a bool did); stages are clamped
        bool onOff;
        /// Saved in the settings; a switch of the running game only is not
        bool saved;
        int minValue;
        int maxValue;
        /// Stages shown in the menu for the stage key of a menu item or a diagnosis, bit n for stage n (the others stay
        /// for the control channel and the scenes); 0 for the other rows (graphicsMod::menu)
        unsigned menuStages;
        /// Value without settings
        int defaultValue;
        /// Value while its item of the menu is on (a menu item switches a group of keys); for a fixed or
        /// internal entry its value. The keys of the mod switch a feature back on with it (graphicsMod::modKeys).
        int onValue;
        Art art;
        Status status;
        /// Day of the last change of the status
        const char* date;
        /// Group, subgroup and item of the menu, in English (shown through the translation, _())
        const char* group;
        const char* subgroup;
        const char* menuItem;
        /// Key of the switch without which this one does nothing, empty if none
        const char* dependsOn;
        /// Label in English (shown through the translation, _())
        const char* text;

        constexpr int clamp(int value) const
        {
            return value < minValue ? minValue : (value > maxValue ? maxValue : value);
        }
        constexpr bool isMenuStage(int value) const
        {
            return value >= minValue && value <= maxValue && value < 32 && (menuStages & (1u << value)) != 0;
        }
        /// Value from the settings file: an on/off switch is on for every value other than 0, stages are clamped
        constexpr int fromSaved(int value) const { return onOff ? (value != 0 ? 1 : 0) : clamp(value); }
    };

    inline constexpr std::array ENTRIES = {
#define GM_SWITCH(key, tab, onOff, saved, minValue, maxValue, menuStages, defaultValue, onValue, art, status, date, \
                  group, subgroup, menuItem, dependsOn, text)                                                       \
    Entry{#key,     Tab::tab,       onOff, saved, minValue, maxValue, menuStages, defaultValue, onValue,            \
          Art::art, Status::status, date,  group, subgroup, menuItem, dependsOn,  text},
#define GM_VALUE_PAGE(...)
#define GM_SLIDER(...)
#include "graphicsMod/RegisterFamilies.inc"
#undef GM_SWITCH
#undef GM_VALUE_PAGE
#undef GM_SLIDER
    };
    constexpr unsigned NUM_KEYS = ENTRIES.size();

    constexpr const Entry& entry(Key key) { return ENTRIES[static_cast<unsigned>(key)]; }
    /// Entry by its key, nullptr if unknown
    const Entry* find(const std::string& key);
    inline Key keyOf(const Entry& e) { return static_cast<Key>(&e - ENTRIES.data()); }

    /// A saved value of the recommended look that differs from the default of its switch
    struct Recommendation
    {
        Key key;
        int value;
    };
    /// The recommended look, given by the defaults of the menu and by the first start while a package of the mod is
    /// loaded (newLook::restoreDefaults, newLook::applyAtStart): one row per switch in RecommendedLook.inc. The
    /// defaults are the original where a switch acts without any package (the new interface, the shaders without a
    /// look package) and the plain start of a feature elsewhere; the recommended look holds the values it was judged
    /// with.
    inline constexpr std::array RECOMMENDED = {
#define GM_RECOMMENDED(key, value) Recommendation{Key::key, value},
#include "graphicsMod/RecommendedLook.inc"
#undef GM_RECOMMENDED
    };
    /// Value of the switch in the recommended look: its value in RECOMMENDED, else its default
    constexpr int recommendedValue(Key key)
    {
        for(const Recommendation& r : RECOMMENDED)
        {
            if(r.key == key)
                return r.value;
        }
        return entry(key).defaultValue;
    }

    /// Value in the running game
    int value(Key key);
    /// Sets the value in the running game (clamped to the stages). Changes the version if the value changes.
    void set(Key key, int value);
    /// Counts the changes of values, for features that keep something made from them
    unsigned version();
    /// Every value to its default (the start of the program, tests)
    void resetToDefaults();

    /// Fallback (graphicsMod::fallback): the feature of the key could not set up its GL objects (compile, link,
    /// framebuffer, GL capability) and draws as the original from now on. Its value stays, so the settings keep it.
    void fail(Key key, const std::string& error);
    /// The feature of the key or of a key it depends on (dependsOn, all the way up) failed: it draws as the original
    bool isFailed(Key key);
    /// The feature of the key sets up something else now and may try again (fallback::clear)
    void clearFailure(Key key);
    /// First error of the failed key or of the key it depends on that failed; empty if none failed
    std::string getError(Key key);

    const char* toString(Art art);
    const char* toString(Status status);

}} // namespace graphicsMod::reg
