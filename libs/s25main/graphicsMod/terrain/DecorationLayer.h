// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/terrain/TerrainLayer.h"
#include <array>
#include <memory>
#include <utility>
#include <vector>

namespace graphicsMod {

struct DecorationData;
class GroundState;
struct TallGrassData;

/// Ground decoration (terrain/DecorationLayer.cpp): grass, flowers, pebbles, cracks on the land, left out where the
/// game shows something on the ground
class DecorationLayer final : public MapLayer
{
public:
    explicit DecorationLayer(const TerrainMap& map);
    ~DecorationLayer() override;
    /// Built again when the seam of the rock switches its stones at the foot (mountainLook::hasSeam)
    unsigned getKey() const override;
    void build() override;
    void beginFrame(const frame::FrameContext& context) override;
    bool wantsNodes() const override { return deco_ != nullptr; }
    void addNode(unsigned firstTriangle, const MapPos& posOffset) override;
    bool hasOverlays() const override;
    void draw(Stage stage) override;

    /// Profiles per node (only if the map has decorated terrain), nullptr: none
    DecorationData* getData() { return decoData_.get(); }
    const DecorationData* getData() const { return decoData_.get(); }
    /// This frame: the decoration is shown, nullptr: not
    const DecorationData* getShown() const { return deco_; }

private:
    void buildDecoration(const MapView& desc);
    /// Marks the nodes where the game shows something on the ground (road, flag, building, construction site, field,
    /// boundary stone), the ground decoration leaves them out
    void markDecorationBlocked(const std::vector<unsigned>& nodes);
    void drawDecoration();

    std::unique_ptr<DecorationData> decoData_;
    DecorationData* deco_ = nullptr;
};

/// Tall grass (terrain/DecorationLayer.cpp): on the meadows of the greenland or the tussocks of the wasteland
/// (graphicsMod/TallGrass) from the ground decoration of the nodes
class GrassLayer final : public MapLayer
{
public:
    /// ground: the ground layer the grass takes the color of (nullptr: none, the colors of the original)
    GrassLayer(const TerrainMap& map, DecorationLayer& decoration, const GroundState* ground);
    ~GrassLayer() override;
    /// The level of tallGrass::getFill (its patches)
    unsigned getKey() const override;
    /// (built again only if the map has decorated terrain)
    bool isRebuildDue() const override { return decoration_.getData() != nullptr; }
    void build() override;
    void beginFrame(const frame::FrameContext& context) override;
    bool wantsNodes() const override { return grass_ != nullptr; }
    void addNode(unsigned firstTriangle, const MapPos& posOffset) override;
    void trianglesChanged(unsigned node) override;
    bool hasOverlays() const override { return grass_ != nullptr; }
    void draw(Stage stage) override;

private:
    void buildTallGrass(const MapView& desc);
    void drawTallGrass();
    /// This frame: the tone of the ground (GroundState::getTone) over the clumps on each terrain
    std::array<float, 9> getGroundTone() const;

    DecorationLayer& decoration_;
    const GroundState* const ground_;
    /// Clumps of the tall grass per triangle (only if the map has meadows), this frame: shown
    std::unique_ptr<TallGrassData> grassData_;
    TallGrassData* grass_ = nullptr;
};

/// The visible triangles of a node that have clumps (firstClump: per triangle and one more at the end; also for the
/// plants at the water)
void addClumpTriangles(std::vector<std::pair<unsigned, MapPos>>& visible, const std::vector<unsigned>& firstClump,
                       unsigned firstTriangle, const MapPos& posOffset);

} // namespace graphicsMod
