// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/terrain/GroundState.h"
#include "graphicsMod/terrain/TerrainLayer.h"
#include <vector>

namespace graphicsMod {

/// Snow (terrain/SnowLayer.cpp): the field of the heights for the snow look (terrainMountain) per node from the heights
/// of the map, built with each build of the ground that has snow and again where the game changes heights
class SnowLayer final : public MapLayer
{
public:
    SnowLayer(const TerrainMap& map, const GroundState& ground) : MapLayer(map), ground_(ground) {}
    /// The build of the ground and whether the material of the rock is shown (it needs the field too)
    unsigned getKey() const override;
    void build() override;
    void beginFrame(const frame::FrameContext& context) override;

    /// This frame: snow look shown (the field of the heights is bound for it)
    bool isShown() const { return snow_; }
    /// This frame: the material of the rock is shown (mountainLook; the field is bound for the rock as well)
    bool isRockShown() const { return rock_; }
    /// Per vertex of the arrays of the renderer (3 per triangle, the edges stay 0) the field as 4 floats
    const std::vector<float>& getAttributes() const { return data_.mount; }
    /// The same for the rock and its overlays (mountainLook material): the edge zone towards the land only and the
    /// strength of the material instead of the shade (mountainLook::getMaterialStrength); empty without the material
    const std::vector<float>& getRockAttributes() const { return data_.rockMount; }
    /// Counts the fills of getAttributes (with each build and change of heights)
    unsigned getVersion() const { return version_; }

private:
    /// Field of the heights from the heights of the map (changed: only around these nodes)
    void buildMountain(std::vector<unsigned>* changed);
    /// The per vertex arrays of the field from the fields of the nodes
    void fillMountainAttributes();

    /// The field per node, per vertex the field as 4 floats, the screen y of each node it was built for (the game
    /// changes heights, e.g. levelling for a building); per node the share of rock among the 6 triangles around it and
    /// the edge zone of the rock (terrainMountain::getEdgeZone); for the material of the rock its vertices, edge zone
    /// and strength per node
    struct Data
    {
        terrainMountain::Field mountainField;
        std::vector<float> mount;
        std::vector<float> mountNodeY;
        std::vector<float> rockShare;
        std::vector<float> edgeZone;
        std::vector<float> rockMount;
        std::vector<float> rockZone;
        std::vector<float> rockStrength;
    };
    const GroundState& ground_;
    Data data_;
    bool snow_ = false;
    bool rock_ = false;
    unsigned version_ = 0;
};

} // namespace graphicsMod
