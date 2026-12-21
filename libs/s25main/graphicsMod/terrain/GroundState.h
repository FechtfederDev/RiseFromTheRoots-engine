// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/TerrainMountain.h"
#include <array>
#include <vector>

namespace graphicsMod {
namespace hdGround {
    struct Tile;
}

/// What the layers of the terrain read of the ground layer (the terrain surface with its coast, in the terrain hook):
/// the snow its looks per terrain, the lava the cobble ground at it and its HD stones
class GroundState
{
public:
    virtual ~GroundState() = default;

    /// Counts the builds of the data (the snow builds its field again with each)
    virtual unsigned getGeneration() const = 0;
    /// This frame: the terrain surface is shown
    virtual bool isShown() const = 0;
    /// The data was built with the snow look and the map has snow terrain; the looks per terrain
    virtual bool hasSnow() const = 0;
    /// The data was built and the map has rock (terrainMountain::Look::rock)
    virtual bool hasRock() const = 0;
    virtual const std::vector<terrainMountain::Look>& getMountainLooks() const = 0;
    /// The terrain is the cobble ground at the lava (terrainLavaGround)
    virtual bool isLavaGround(unsigned terrain) const = 0;
    /// This frame: color matrix from the original color of the terrain to the color its ground is drawn in (the HD
    /// ground, hdGround::getTone; the identity: the original)
    virtual std::array<float, 9> getTone(unsigned terrain) const = 0;
    /// This frame: the HD texture of the stones of a lava terrain (hdGround::findLava), nullptr: its original stones
    virtual const hdGround::Tile* getHdLavaStones(unsigned terrain) const = 0;
};

} // namespace graphicsMod
