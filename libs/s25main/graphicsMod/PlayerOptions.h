// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Register.h"
#include <array>
#include <optional>
#include <string>

struct GraphicsModSettings;

/// The switches of the graphics mod for the players, each on or off: shown on the page of the options of the main menu
/// (dskModSettings) and in the settings window of a game (iwSettings). Every other switch of the register is for
/// development and stands in the developer menu. A choice acts at once. Display only: nothing here touches game state,
/// savegames, replays or network.
namespace graphicsMod::playerOptions {

enum class Section
{
    Graphics,
    Interface,
    Play
};
constexpr unsigned NUM_SECTIONS = static_cast<unsigned>(Section::Play) + 1;

struct Option
{
    reg::Key key;
    Section section;
    /// Name and what the option does, in English (shown through the translation, _())
    const char* name;
    const char* tooltip;
    /// Another switch that is on and off together with key
    std::optional<reg::Key> partner = std::nullopt;
};
constexpr unsigned NUM_OPTIONS = 8;

/// The options in the order shown, those of a section side by side
const std::array<Option, NUM_OPTIONS>& getOptions();

/// The option is on and shown: the all key may hide the interface and the font although they are chosen. With a partner
/// it is on as long as one of the two switches is, so that switching it off always has something to do.
bool isOn(const Option& option);
/// Something is loaded the option acts on, and the game does not run without graphics (graphicsMod::withoutGraphics)
bool isAvailable(const Option& option);
/// Sets the option with its partner in the settings and in the running game
void set(const Option& option, GraphicsModSettings& settings, bool isOn);

/// The settings as the running game applies them without graphics (graphicsMod::withoutGraphics): every option off
/// but power saving, the rest as saved
GraphicsModSettings getAppliedWithoutGraphics(const GraphicsModSettings& saved);

/// Texts in the language of the game
std::string getName(const Option& option);
std::string getTooltip(const Option& option);
std::string getSectionName(Section section);

} // namespace graphicsMod::playerOptions
