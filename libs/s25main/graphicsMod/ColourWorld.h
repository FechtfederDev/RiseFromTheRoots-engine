// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <optional>
#include <string>

struct GraphicsModSettings;

namespace graphicsMod {

/// Colour world of the new look for players: a choice of the options menu next to the main switch new_look
/// (graphicsMod::newLook). It selects a mood of the world look (switch look_mood, worldLook::setMood) by the contract
/// of the look packages with moods (licht5-farbwelt): look_mood 0 European, 1 Autumn, 2 Original; 3 (a stronger autumn)
/// has no entry and stays a developer setting (menu on the HD key). Display only: nothing in game state, savegames,
/// replays or network changes.
namespace colourWorld {

    enum class Value
    {
        Original,
        European,
        Autumn
    };
    constexpr unsigned NUM_VALUES = 3;

    /// Setting look_mood of a value
    unsigned getMood(Value value);
    /// Value of a setting look_mood, none for a mood without an entry in the menu
    std::optional<Value> fromMood(unsigned mood);

    /// True if the loaded look package has the moods of the contract (at least mood1 and mood2). Without them the
    /// choice has no effect and the options menu entry is disabled.
    bool isAvailable();
    /// Value shown in the running game, none if not available or the mood has no entry
    std::optional<Value> getCurrent();
    /// Show a value at once and keep it in the settings (look_mood)
    void set(Value value, GraphicsModSettings& settings);

    /// Texts of the options menu in the language of the game. Label with a colon for the menu of the main window.
    std::string getTitle(bool colon);
    std::string getName(Value value);
    std::string getTooltip(bool available);

} // namespace colourWorld
} // namespace graphicsMod
