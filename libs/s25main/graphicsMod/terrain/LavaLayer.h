// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/LavaSurface.h"
#include "graphicsMod/terrain/GroundState.h"
#include "graphicsMod/terrain/TerrainLayer.h"
#include <memory>
#include <optional>
#include <vector>

namespace graphicsMod {

struct LavaSurfaceData;

/// Lava (terrain/LavaLayer.cpp): the lava surface shader, its rim and the charred seam on the ground next to it
class LavaLayer final : public MapLayer
{
public:
    LavaLayer(const TerrainMap& map, const GroundState* ground);
    ~LavaLayer() override;
    /// The level of the cobble ground at the lava (the color of the rim)
    unsigned getKey() const override;
    /// (built again only if the map has lava)
    bool isRebuildDue() const override { return lavaData_ != nullptr; }
    void build() override;
    void beginFrame(const frame::FrameContext& context) override;
    bool wantsNodes() const override { return lava_ != nullptr; }
    void addNode(unsigned firstTriangle, const MapPos& posOffset) override;
    bool hasOverlays() const override;
    void draw(Stage stage) override;

    /// This frame: the edge triangles touching the lava (index - firstEdge), nullptr: none
    const std::vector<bool>* getReplacedEdges(unsigned& firstEdge) const;
    void openScope(std::optional<lavaSurface::DrawScope>& scope, MapIdx<MapTerrain> t) const;

private:
    void buildLava(const MapView& desc, unsigned numTriangles);

    const GroundState* const ground_;
    /// Field of the lava and the edges it replaces (only if the map has lava)
    std::unique_ptr<LavaSurfaceData> lavaData_;
    /// This frame: lava surface shown
    LavaSurfaceData* lava_ = nullptr;
};

} // namespace graphicsMod
