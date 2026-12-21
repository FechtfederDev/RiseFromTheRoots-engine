// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include <cstddef>
#include <string>

class Window;
class ctrlComboBox;
class ctrlOptionGroup;
class ctrlText;
struct GraphicsModSettings;
namespace hdAssets {
struct PackageInfo;
}
namespace graphicsMod::menu {
struct Item;
}

/// Rows of the items of graphicsMod::menu in a window: the name of the item and a button for each of its stages, for
/// the developer menu (iwGraphicsMod), and parts of the rows for the page of the options (dskModSettings). A choice
/// acts at once in the running game and is saved. Display only: nothing here touches game state, savegames, replays or
/// network.
namespace graphicsMod::menuRows {

/// Height of the controls of a row
constexpr unsigned CTRL_HEIGHT = 22;
/// Width of the button of a stage with a short name and of one with a long name (on, off, named stages)
constexpr unsigned LEVEL_BUTTON_WIDTH = 28;
constexpr unsigned ON_OFF_BUTTON_WIDTH = 46;
constexpr unsigned BUTTON_SPACING = 2;

/// Name of a stage of the item on its button, inLong: with what it means (tooltip)
std::string getStageName(const menu::Item& item, unsigned value, bool inLong = false);
/// Width of the button of a stage: wide enough for its name
unsigned getStageButtonWidth(const menu::Item& item, unsigned value);
/// Width of all stage buttons of the item side by side
unsigned getStagesWidth(const menu::Item& item);
/// Name of an HD package in a list of packages
std::string getPackageLabel(const hdAssets::PackageInfo& package);

/// Adds the name of the item (control textId at pos) and its stage buttons (option group groupId, from stagesX on) to
/// the window, the default stage green
void addRow(Window& parent, unsigned textId, unsigned groupId, const menu::Item& item, const DrawPoint& pos,
            int stagesX);
/// Shows the stage of the item in the running game and greys its name out if nothing is loaded it acts on
void updateRow(ctrlText& name, ctrlOptionGroup& stages, const menu::Item& item);
/// Sets the item to the stage in the settings and in the running game and saves the settings
void choose(const menu::Item& item, unsigned value);

/// Selects the entry of a choice, none for a negative index
void showChoice(ctrlComboBox& choice, std::ptrdiff_t index);
/// Chooses the ground textures: 0 the original, else that entry of hdAssets::getGroundPackages() after the original
/// (not saved). Returns false and keeps the choice for a package that cannot be read.
bool selectGround(unsigned index, GraphicsModSettings& settings);
/// Index of the ground textures in use in the list of selectGround
std::ptrdiff_t getGroundIndex();

} // namespace graphicsMod::menuRows
