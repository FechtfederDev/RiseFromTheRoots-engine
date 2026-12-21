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
    /// The build of the ground
    unsigned getKey() const override { return ground_.getGeneration(); }
    void build() override;
    void beginFrame(const frame::FrameContext& context) override;

    /// This frame: snow look shown (the field of the heights is bound for it)
    bool isShown() const { return snow_; }
    /// Per vertex of the arrays of the renderer (3 per triangle, the edges stay 0) the field as 4 floats
    const std::vector<float>& getAttributes() const { return data_.mount; }
    /// Counts the fills of getAttributes (with each build and change of heights)
    unsigned getVersion() const { return version_; }

private:
    /// Field of the heights from the heights of the map (changed: only around these nodes)
    void buildMountain(std::vector<unsigned>* changed);
    /// The per vertex arrays of the field from the fields of the nodes
    void fillMountainAttributes();

    /// The field per node, per vertex the field as 4 floats, the screen y of each node it was built for (the game
    /// changes heights, e.g. levelling for a building); per node the share of rock among the 6 triangles around it and
    /// the edge zone of the rock (terrainMountain::getEdgeZone)
    struct Data
    {
        terrainMountain::Field mountainField;
        std::vector<float> mount;
        std::vector<float> mountNodeY;
        std::vector<float> rockShare;
        std::vector<float> edgeZone;
    };
    const GroundState& ground_;
    Data data_;
    bool snow_ = false;
    unsigned version_ = 0;
};

} // namespace graphicsMod
