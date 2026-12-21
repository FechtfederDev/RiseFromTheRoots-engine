// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Register.h"

struct GraphicsModSettings;

/// The factory settings of the graphics mod: what a fresh installation shows. The value of a switch is that of the
/// recommended look, without a package of the mod the default of the register, which is the original. Display only:
/// nothing here touches game state, savegames, replays or network.
namespace graphicsMod::factorySettings {

int getValue(reg::Key key);

/// The switch belongs to the graphics: not to the interface, the views of the far map or the power saving, which
/// restoreGraphics leaves as they are
bool isGraphics(reg::Key key);
/// Number of switches of the graphics that differ from the factory settings, in the settings or only in the running
/// game (a key of the mod switched the graphics off)
unsigned getNumChanged(const GraphicsModSettings& settings);
/// Sets the switches of the graphics to the factory settings, in the settings and in the running game. The graphics
/// set, the texture packs, the keys and the developer menu stay.
void restoreGraphics(GraphicsModSettings& settings);

} // namespace graphicsMod::factorySettings
