// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Register.h"
#include <array>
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
};
constexpr unsigned NUM_OPTIONS = 6;

/// The options in the order shown, those of a section side by side
const std::array<Option, NUM_OPTIONS>& getOptions();

/// The option is on and shown: the all key may hide the interface and the font although they are chosen
bool isOn(const Option& option);
/// Something is loaded the option acts on
bool isAvailable(const Option& option);
/// Sets the option in the settings and in the running game
void set(const Option& option, GraphicsModSettings& settings, bool isOn);

/// Texts in the language of the game
std::string getName(const Option& option);
std::string getTooltip(const Option& option);
std::string getSectionName(Section section);

} // namespace graphicsMod::playerOptions
