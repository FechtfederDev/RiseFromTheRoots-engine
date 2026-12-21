// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/SoftRoads.h"
#include "graphicsMod/terrain/MapGame.h"
#include "graphicsMod/terrain/TerrainLayer.h"
#include <vector>

namespace graphicsMod {

/// Soft roads (terrain/RoadsLayer.cpp): rounded bends, soft edges, procedural material (graphicsMod/SoftRoads); they
/// stay on the flags visible to the player
class RoadsLayer final : public MapLayer
{
public:
    explicit RoadsLayer(const TerrainMap& map) : MapLayer(map) {}
    void build() override;
    void beginFrame(const frame::FrameContext& context) override;
    bool wantsNodes() const override { return roads_ && game_.hasViewer(); }
    void addNode(unsigned firstTriangle, const MapPos& posOffset) override;

    /// This frame: soft roads shown
    bool isShown() const { return roads_; }
    /// Look per road index (landscape and road type), the positions of the visible flags of this frame
    const std::vector<softRoads::Group>& getGroups() const { return roadGroups_; }
    const std::vector<softRoads::Vec2>& getFlags() const { return roadFlags_; }

private:
    /// Looks of the soft roads per road index, colors from the original road textures
    void buildRoads(const MapView& desc);

    std::vector<softRoads::Group> roadGroups_;
    /// This frame: soft roads shown, all nodes visible, positions of the visible flags
    bool roads_ = false;
    bool roadsAllVisible_ = false;
    std::vector<softRoads::Vec2> roadFlags_;
};

} // namespace graphicsMod
