// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "UiMenuTree.h"
#include "gameTypes/AIInfo.h"
#include "gameTypes/Nation.h"
#include "gameTypes/PlayerState.h"
#include <string>
#include <utility>
#include <vector>

struct JoinPlayerInfo;

/// What the lists of the game lobby (uiLobbyPage) offer for a player
namespace graphicsMod::uiLobbyChoices {

uiMenuTree::Symbol getNationSymbol(Nation nation);
/// Short name of a player below a choice he has: AIs by their number, as their full names are long
std::string getOwnerName(const JoinPlayerInfo& player, unsigned playerId);
/// States the host can give a slot, in the order of dskGameLobby's button for them
std::vector<std::pair<PlayerState, AI::Info>> getPlayerStates(bool isSinglePlayer, bool isSavegame);

} // namespace graphicsMod::uiLobbyChoices
