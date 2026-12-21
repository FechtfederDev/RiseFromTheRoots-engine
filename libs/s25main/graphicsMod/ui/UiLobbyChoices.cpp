// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UiLobbyChoices.h"
#include "JoinPlayerInfo.h"
#include "helpers/EnumArray.h"
#include "helpers/format.hpp"
#include <mygettext/mygettext.h>

namespace graphicsMod::uiLobbyChoices {

namespace {
    constexpr helpers::EnumArray<uiMenuTree::Symbol, Nation> NATION_SYMBOLS = {
      uiMenuTree::Symbol::Africans, uiMenuTree::Symbol::Japanese, uiMenuTree::Symbol::Romans,
      uiMenuTree::Symbol::Vikings, uiMenuTree::Symbol::Babylonians};
} // namespace

uiMenuTree::Symbol getNationSymbol(const Nation nation)
{
    return NATION_SYMBOLS[nation];
}

std::string getOwnerName(const JoinPlayerInfo& player, const unsigned playerId)
{
    return player.ps == PlayerState::AI ? helpers::format("%s %u", _("AI"), playerId) : player.name;
}

std::vector<std::pair<PlayerState, AI::Info>> getPlayerStates(const bool isSinglePlayer, const bool isSavegame)
{
    std::vector<std::pair<PlayerState, AI::Info>> states;
    // Free slots of single player games get an AI anyway
    if(!isSinglePlayer)
        states.emplace_back(PlayerState::Free, AI::Info());
    for(const auto level : {AI::Level::Easy, AI::Level::Medium, AI::Level::Hard})
        states.emplace_back(PlayerState::AI, AI::Info(AI::Type::Default, level));
    states.emplace_back(PlayerState::AI, AI::Info(AI::Type::Dummy));
    // The server does not lock slots of saved games, it makes them a computer player again
    if(!isSavegame)
        states.emplace_back(PlayerState::Locked, AI::Info());
    return states;
}

} // namespace graphicsMod::uiLobbyChoices
