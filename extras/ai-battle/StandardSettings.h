// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "GamePlayer.h"
#include "helpers/EnumArray.h"
#include "world/GameWorld.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/PlayerState.h"
#include "gameTypes/VisualSettings.h"
#include <boost/nowide/iostream.hpp>
#include <stdexcept>
#include <string>
#include <vector>

/// The settings of each player (distribution, transport order, military, tools, build order) after setting up the
/// game, before an AI changes them, as GameClient keeps them. Header only, so ai-battle needs no further source file.
class StandardSettings
{
public:
    explicit StandardSettings(const GameWorld& world) : settings_(world.getNumPlayers())
    {
        for(unsigned playerId = 0; playerId < settings_.size(); ++playerId)
            world.getPlayer(playerId).fillVisualSettings(settings_[playerId]);
    }

    /// Set the settings of the given players back to these and make their slots human ones, for the slots a human
    /// takes over when loading the savegame (the server offers only human slots to join). Not a game command: call it
    /// after the game ended, it is only in the savegame written afterwards.
    void apply(GameWorld& world, const std::vector<unsigned>& playerIds) const
    {
        for(const unsigned playerId : playerIds)
            applyPlayer(world, playerId);
    }

private:
    void applyPlayer(GameWorld& world, const unsigned playerId) const
    {
        if(playerId >= settings_.size())
            throw std::runtime_error("No player " + std::to_string(playerId) + " to set the standard settings of");
        const VisualSettings& settings = settings_[playerId];
        GamePlayer& player = world.getPlayer(playerId);
        player.ChangeDistribution(settings.distribution);
        player.convertTransportData(settings.transport_order);
        player.changeMilitarySettings(settings.military_settings);
        const helpers::EnumArray<int8_t, Tool> noOrderChanges{};
        player.changeToolsSettings(settings.tools_settings, noOrderChanges);
        player.ChangeBuildOrder(settings.useCustomBuildOrder, settings.build_order);
        player.ps = PlayerState::Occupied;
        boost::nowide::cout << "Standard settings for player " << playerId << '\n';
    }

    std::vector<VisualSettings> settings_;
};
