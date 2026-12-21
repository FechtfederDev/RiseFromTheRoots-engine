// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Register.h"
#include <optional>
#include <string>
#include <vector>

struct GraphicsModSettings;

/// Table of all switches of the graphics mod for the menu (graphicsMod::menu), the control channel and the start: made
/// from the register (graphicsMod::reg), so a new switch needs one line in the register and no code here or in the
/// menu. Only switches that act on more than their value in the register (main switches, HD graphics, colour
/// world, switches of the running game only) have functions of their own here. A test checks that every key of the
/// section [graphics_mod] is either a switch here or in getOtherKeys().
/// Display only: nothing here touches game state, savegames, replays or network.
namespace graphicsMod { namespace switches {

    /// Family of a switch (the tab of the register; the control channel reports the state of the family with a switch)
    using Group = reg::Tab;

    /// How a switch acts on the running game where it is not only its value in the register: the main switches, the HD
    /// graphics, the colour world and the switches of the running game only. Every other switch is read by its feature
    /// from the register (reg::value), so it needs none. The list is defined by the adapter (SwitchHooks.cpp), which
    /// knows the features: the register, the menu and the keys know none (layers of the target picture).
    struct Hooks
    {
        reg::Key key;
        void (*apply)(unsigned value);
        unsigned (*current)();
        /// Whether something is loaded the switch acts on, nullptr: always
        bool (*available)();
        /// Switches on or off with what that needs besides the value (setting up shaders), false if nothing is
        /// available; nullptr: apply the other value
        bool (*toggle)();
        /// Why the switch shows nothing although it is on (the look could not be set up), nullptr: never
        std::string (*problem)();
        /// Name of a stage in the menu (inLong: with what it means on this screen, for the tooltip), nullptr: its value
        std::string (*stageName)(unsigned value, bool inLong) = nullptr;
    };
    const std::vector<Hooks>& getHooks();

    struct Switch
    {
        /// Key in the section [graphics_mod]. A switch of the running game only (not saved) has a name of its own.
        const char* key;
        Group group;
        /// Stages minValue..maxValue (negative for a value in signed units, which the unsigned values of the
        /// functions carry as their two's complement), an on/off switch has 0 and 1
        int minValue;
        int maxValue;
        /// Entry of the register
        reg::Key regKey;
        /// Applies a value to the running game, nullptr: the value is set in the register
        void (*apply)(unsigned value);
        /// Value in the running game, nullptr: the value in the register
        unsigned (*current)();
        /// Whether something is loaded the switch acts on, nullptr: always
        bool (*available)();
        /// See Hooks
        bool (*toggle)();
        std::string (*problem)();
        std::string (*stageName)(unsigned value, bool inLong);
        /// Label in the menu, in English (getLabel translates it)
        const char* label;

        const reg::Entry& getEntry() const;
        bool isSaved() const;
        bool isOnOff() const;
        unsigned getValue(const GraphicsModSettings& settings) const;
        void setValue(GraphicsModSettings& settings, unsigned value) const;
    };

    /// All switches in the order of the menu
    const std::vector<Switch>& getAll();
    /// Keys of [graphics_mod] that are no switches of the menu: package folders, keys, the menu itself
    const std::vector<std::string>& getOtherKeys();
    /// Switch by its key, nullptr if unknown
    const Switch* find(const std::string& key);

    /// Label of a switch in the language of the game
    std::string getLabel(const Switch& sw);

    /// Value shown: that of the running game (the register, or the function of the switch)
    unsigned getCurrent(const Switch& sw, const GraphicsModSettings& settings);
    /// Default of the register (that of GraphicsModSettings; for a switch of the running game only its maximum)
    unsigned getDefault(const Switch& sw);
    /// Applies a value to the running game only, not to the settings: with the function of the switch, else in the
    /// register (the control channel, tests)
    void applyToGame(const Switch& sw, unsigned value);
    /// Sets a switch of the running game by its key (control channel, scenes), not in the settings. The value must be
    /// one of its stages and something must be loaded the switch acts on. Returns an error text, empty on success.
    std::string setByKey(const std::string& key, int value);
    /// Value of a switch of the running game by its key, nullopt if the key is unknown
    std::optional<unsigned> getByKey(const std::string& key);
    /// Whether something is loaded the switch acts on
    bool isAvailable(const Switch& sw);
    /// Switches between off (offValue) and on (onValue, its value in the register when on) in the running game only,
    /// as a key does. Returns the new state, nothing if nothing is loaded the switch acts on.
    std::optional<bool> toggle(const Switch& sw, unsigned offValue, unsigned onValue);
    /// Why a switch that is on shows nothing, empty if it does
    std::string getProblem(const Switch& sw);
    /// Sets a value (clamped to the stages) in the settings and in the running game
    void set(const Switch& sw, GraphicsModSettings& settings, unsigned value);
    /// All saved switches to their defaults, in the settings and in the running game, the internal and fixed ones in
    /// the running game. Packages and keys stay.
    void restoreDefaults(GraphicsModSettings& settings);
    /// The switches of the recommended look (reg::RECOMMENDED) to their value there, in the settings and in the running
    /// game. The others stay.
    void applyRecommended(GraphicsModSettings& settings);
    /// As applyRecommended, but a switch the player set to another value than its default stays as it is
    void applyRecommendedToUnchanged(GraphicsModSettings& settings);

    /// Applies every saved switch to the running game at the start of the program, with the function of its line in the
    /// table or in the register (also for a package that is not loaded, as the start always did), every internal or
    /// fixed one with its default. A new switch needs no line at the start.
    /// The main switch of the new look is not applied: off it only hides HD, look and font (newLook::applyAtStart,
    /// after this). Packages, keys and wall_light_k are loaded by the start itself. Writes to the log when the
    /// executable asks for the dedicated GPU (gpuPreference, Windows).
    void applyAtStart(const GraphicsModSettings& settings);

}} // namespace graphicsMod::switches
