// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

/// The game found no graphics set at its start: it runs as Return to the Roots. The options of the players are off in
/// the running game and cannot be switched on (no menu, no key, no console), see
/// playerOptions::getAppliedWithoutGraphics. The settings keep the choices of the player for the next start with a
/// graphics set.
/// Display only: nothing here touches game state, savegames, replays or network.
namespace graphicsMod::withoutGraphics {

/// Set by the start (graphicsMod::startOptions), never with reproducible frames: the capture mode shows any switch
void setOn(bool isOn);
bool isOn();

} // namespace graphicsMod::withoutGraphics
