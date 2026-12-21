// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "gameTypes/MapCoordinates.h"
#include <cstdint>
#include <vector>

class GameWorldViewer;
enum class FrontierDistance : uint8_t;

/// The zones of the land on the map table of the military view. A node of the own land lies in the zone of the nearest
/// own building holding land round it: that of a military building by its distance to the enemy as the game keeps it
/// (its flag shows it), the land of the headquarters and the harbours inland. The land of a player the viewer is not
/// allied with is marked where the viewer sees it now or remembers it under the fog of war, with the owner he saw.
/// Display only: of other players nothing but the owner of the land the viewer sees, nothing of their buildings or
/// troops.
namespace graphicsMod::farView::militaryZones {

/// The zone of a node of the own land, the nearer the enemy the higher
enum class Zone : uint8_t
{
    Inland,
    Middle,
    Border
};

/// The code of a node in the texture of the ground of the map table (FarViewMilitaryZones.glsl): none, a zone of the
/// own land (1 + Zone) or the land of an enemy (ENEMY_CODE + his player number)
constexpr uint8_t NO_CODE = 0;
constexpr uint8_t ENEMY_CODE = 4;

/// The zone of the land a military building holds by its distance to the enemy: the border next to him, the middle
/// within his reach or where he can come by sea (a harbour), inland far from him
Zone getZone(FrontierDistance distance);
uint8_t getCode(Zone zone);

/// The codes of the nodes pts for the viewer, in their order: the zone of a node of the own land, the land of an enemy
/// where it is seen or remembered, else NO_CODE
std::vector<uint8_t> getCodes(const GameWorldViewer& viewer, const std::vector<MapPoint>& pts);

} // namespace graphicsMod::farView::militaryZones
