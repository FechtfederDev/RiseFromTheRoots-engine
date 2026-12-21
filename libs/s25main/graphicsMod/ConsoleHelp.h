// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "ConsoleMessage.h"
#include <string>
#include <vector>

/// The answers of the console of the graphics mod (graphicsMod::switchConsole) to "help", made from the register: the
/// commands and every key with its value now, its range and, where it differs, its factory setting
namespace graphicsMod::consoleHelp {

/// The commands, the one that restores the graphics first
std::vector<switchConsole::Message> getCommands();
/// Every key a player can set whose name, group or text contains the word (in the language of the game or in English),
/// by its group in the order of the menu. All keys for an empty word.
std::vector<switchConsole::Message> getKeys(const std::string& word);
/// What a key does, its value now, its range, its factory setting and the keys that begin with its name
std::vector<switchConsole::Message> getDetails(const std::string& key);

} // namespace graphicsMod::consoleHelp
