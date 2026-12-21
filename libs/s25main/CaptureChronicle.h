// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "gameTypes/BuildingType.h"
#include "gameTypes/MapCoordinates.h"
#include <vector>

class World;

/// The settlement of one player at one game frame as plain data: what an external tool needs to write the course of a
/// game (a chronicle of buildings, roads, flags, carriers and borders) while it replays it. Reading only.
namespace capture {

struct ChronicleSnapshot
{
    struct Building
    {
        MapPoint pos;
        BuildingType type;
        /// Still a building site
        bool isSite;
    };
    std::vector<Building> buildings;
    std::vector<MapPoint> flags;
    /// Each road as its points from the first flag to the other end (a flag or the door of a building)
    std::vector<std::vector<MapPoint>> roads;
    /// Positions of the carriers and donkeys of the roads
    std::vector<MapPoint> carriers;
    /// Nodes of the territory with at least one neighbour outside of it
    std::vector<MapPoint> border;
};

ChronicleSnapshot takeChronicleSnapshot(const World& world, unsigned char player);

} // namespace capture
