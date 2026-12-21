// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/TerrainSurface.h"
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace graphicsMod {

class MapGame;
class MapView;

/// What the ground layer of the terrain builds per map for the terrain surface shader (graphicsMod/TerrainSurface): the
/// look of each terrain, the soft transitions between the terrains (without the coast, with it, with the swamp as
/// water) and per node what the overlays of the coast and of the rock read
struct GroundSurface
{
    /// Material per terrain, nullopt: drawn without the shader (water, lava, animated terrain)
    std::vector<std::optional<terrainSurface::Material>> materials;
    /// Kind of fine detail of the ground per terrain (terrainDetail)
    std::vector<terrainDetail::Kind> details;
    /// Per terrain: the cobble ground at the lava (terrainLavaGround)
    std::vector<bool> lavaGround;
    /// Per terrain: the palette of the mountain meadow of the greenland (terrainMountainMeadow), nullopt: not it
    std::vector<std::optional<terrainMountainMeadow::Palette>> meadow;
    /// Largest texture coordinates of each terrain (its region in its texture) for the smooth magnification
    std::vector<std::array<float, 2>> textureExtents;
    /// Soft transitions without (terrain_blend 1) and with the beaches (terrain_blend 2, coast), the latter also with
    /// the swamp as water (waterSurface::getSwamp)
    std::array<terrainSurface::Transitions, 3> transitions;
    /// Per edge triangle (index - firstEdge): edge between two soft terrains, replaced by the soft transition (without
    /// and with the beaches, with the swamp as water)
    std::array<std::vector<bool>, 3> softEdges;
    /// Per edge triangle: edge between the swamp and the water, which are one surface with the swamp as water
    std::vector<bool> swampWaterEdges;
    unsigned firstEdge = 0;
    /// Terrain ids in the order their overlays are drawn (by family, then by id, as Transitions orders the layers)
    std::vector<uint16_t> drawOrder;
    /// Per terrain: ground only walked on that blends softly by terrainSurface::getDesertEdge (its narrower border)
    std::vector<bool> walkOnly;
    /// Coast (transitions[1], needs the water surface): all water but ice floes is one layer with this id, drawn with
    /// the water surface on top of the others
    std::optional<uint16_t> coastWater;
    /// Coast, per set (without and with the swamp as water): the triangles of the water layer, per node the edges
    /// between water and other triangles (triangleBorder::getRays, the edge of ice) and the share of ice among the land
    /// around it
    std::array<std::vector<bool>, 2> coastWaterTriangle;
    std::array<std::vector<uint8_t>, 2> shoreRays;
    std::array<std::vector<float>, 2> iceShare;
    /// Share of sand of the land around each node (the kind of shore of the coast)
    std::array<std::vector<float>, 2> sandShare;
    /// Coast: per node 1 where beach and land meet close to water (the border gets wider with tufts, appendOverlay)
    std::vector<float> beachBorder;
    /// Per node 1 where rock and other land meet and next to it (mountainLook::getBorder): the border of the rock with
    /// patches and flecks
    std::vector<float> rockBorder;
    /// Per terrain the mean color of the snow texture and whether it is rock; the map has snow terrain built with the
    /// snow look (soft, the top layer: the snow layer builds the field of the heights for it)
    std::vector<terrainMountain::Look> mountainLooks;
    bool hasSnow = false;
};

namespace groundSurface {
    /// The distances of the water to the shore the water layer has built (the coast is built only with the first, its
    /// set with the swamp as water only with both)
    struct Shores
    {
        bool hasWater = false;
        bool hasSwamp = false;
    };

    /// Builds the ground of a map with the snow look and the soft border of the ground only walked on as set now. Reads
    /// the textures of the snow and of the mountain meadow from the game
    GroundSurface build(const MapView& map, const MapGame& game, Shores shores);
    /// Sets the closeness to the lava per node for its glow (lavaGlow) and, where the map has it, for the cobble ground
    /// at the lava (terrainLavaGround; lavaGround: per terrain, GroundSurface::lavaGround)
    void setLavaFields(const MapView& map, const std::vector<bool>& lavaGround);
} // namespace groundSurface

} // namespace graphicsMod
