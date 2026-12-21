// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "RTTR_Assert.h"
#include <array>
#include <cstdint>
#include <vector>

/// Rivers of the graphics mod: a river comes down from the mountains into the valley; without a flow it would be a flat
/// sheet of water, and the surf of the new look would run in lines across it towards its banks.
/// Once per map every node of the water gets a flow: how strong the water runs there (0..1) and where to (a unit
/// direction on the ground plane). A river is narrow water with a slope: the half width of the water a node belongs to
/// (the shore distance at the end of its steepest ascent, the middle of the river) up to HALF_FROM nodes is narrow,
/// from HALF_TO on it is wide; nodes with open sea within SEA_ROUNDS nodes (largest shore distance there from SEA_FROM
/// on) are never narrow. The slope comes from the heights of the nodes in the water (smoothed over the water, the nodes
/// at the bank take that of the water next to them), its direction downhill projected onto the axis of the river (the
/// part towards the nearest shore removed where that direction is clear), smoothed along the water. Strength = narrow
/// times the slope along the axis between SLOPE_FROM and SLOPE_TO heights per node spacing. Connected pieces with less
/// than MIN_DROP heights between their highest and lowest node stay calm (ponds and flat channels). The open sea and
/// wide lakes never get a flow, however uneven their ground. A piece with open water (half width from HALF_TO on)
/// within OPEN_GAP nodes through the water stays calm too: a river rises on land or in a lake and does not fall
/// straight into the sea (short steep pieces at mountain coasts among reefs, narrow straits over mountains between two
/// parts of the sea). A piece no longer along its flow than LAKE_SHAPE times its width across is a tilted lake, not a
/// river (crater lakes and the lakes of mountain maps): setting "water_river_lake" decides how it shows.
///
/// Display only: nothing in game state, savegames, replays or network changes. Game independent: the caller provides
/// the water per triangle (2 per node as in TerrainRenderer), the height per node and the shore distance
/// (waterSurface::ShoreDistance). External tools reproduce the field and read the constants here.
namespace graphicsMod::riverFlow {

/// Setting "water_river": 0 as before (default, bit identical), 1 no surf where the water flows (the breaking waves of
/// water_surf ran across rivers towards their banks), the more the stronger the flow; 2 the water flows as well (waves
/// carried down the river, whitewater where it runs steep, streaks of foam along its banks;
/// waterSurface::RIVER_STAGES), 3 the same with more whitewater and foam
constexpr unsigned MAX_LEVEL = 3;
void setLevel(unsigned level);
unsigned getLevel();
/// Setting "water_river_lake": how tilted lakes show (pieces of flow no longer than LAKE_SHAPE times their width):
/// 0 as rivers, a cascade (default, as before), 1 a calm cascade (strength times LAKE_CALM: slow, no whitewater),
/// 2 calm (no flow)
constexpr unsigned MAX_LAKE = 2;
void setLake(unsigned mode);
unsigned getLake();
/// Data view (runtime switch "water_river_view", not saved): the water shows the field instead of its look, the hue
/// the direction of the flow, the brightness its strength, narrow calm water dark blue, wide water grey
void setView(bool on);
bool isViewOn();
/// True if the field is needed: level > 0 or the data view
bool isWanted();

// BEGIN RIVER CONSTANTS (parsed by external tools)
constexpr float HALF_FROM = 2.0f;
constexpr float HALF_TO = 4.0f;
constexpr unsigned SEA_ROUNDS = 8;
constexpr float SEA_FROM = 6.0f;
constexpr float SEA_TO = 10.0f;
constexpr unsigned ALTITUDE_ROUNDS = 6;
constexpr unsigned DIRECTION_ROUNDS = 3;
constexpr float SLOPE_FROM = 0.3f;
constexpr float SLOPE_TO = 1.0f;
constexpr float MIN_DROP = 5.0f;
constexpr unsigned OPEN_GAP = 3;
constexpr float LAKE_SHAPE = 1.3f;
constexpr float LAKE_CALM = 0.35f;
constexpr float WILD_FROM = 1.6f;
constexpr float WILD_TO = 2.6f;
// END RIVER CONSTANTS
/// Texels of the field per node spacing and per row of nodes (as the surf distance, ShoreDistance::SURF_TEXELS)
constexpr unsigned TEXELS = 2;
/// Row spacing of the nodes on the ground plane in node spacings
constexpr float ROW = 0.8660254f;

/// Flow of a map (wrapping around like it). Nodes in rows of width, odd rows shifted half a node to the right.
class Field
{
public:
    /// isWater: 2 per node (2 * i: node, south west, south east; 2 * i + 1: node, south east, east). altitude: height
    /// per node. steps: shore distance per node in steps (ShoreDistance::getNodeDistance, 0 at nodes touching land).
    /// shoreFlow: 2 per node, direction to the nearest shore (ShoreDistance::getNodeFlow).
    void build(unsigned width, unsigned height, const std::vector<bool>& isWater, const std::vector<float>& altitude,
               const std::vector<unsigned char>& steps, const std::vector<float>& shoreFlow);
    unsigned getWidth() const { return width_; }
    unsigned getHeight() const { return height_; }
    /// Strength of the flow at a node, 0..1 (tilted lakes as setLakes says)
    float getStrength(unsigned x, unsigned y) const { return strength_[index(x, y)]; }
    /// The node belongs to a tilted lake (a piece of flow no longer than LAKE_SHAPE times its width)
    bool isLake(unsigned x, unsigned y) const { return lake_[index(x, y)] != 0; }
    /// How tilted lakes show (see setLake): the strengths and the texture change (and the serial) if the mode does
    void setLakes(unsigned mode);
    /// Unit direction of the flow on the ground plane (x right, y down; 0 without flow)
    std::array<float, 2> getDirection(unsigned x, unsigned y) const
    {
        return {{direction_[index(x, y) * 2], direction_[index(x, y) * 2 + 1]}};
    }
    /// Wildness of the flow at a node, 0..1: narrowness times the slope between WILD_FROM and WILD_TO (whitewater;
    /// 0 without flow and in calm tilted lakes)
    float getWild(unsigned x, unsigned y) const { return wild_[index(x, y)]; }
    /// How narrow the water at a node is, 0 wide (sea, wide lakes) .. 1 narrow; 0 on land
    float getNarrow(unsigned x, unsigned y) const { return narrow_[index(x, y)]; }
    /// Smoothed height of the water at a node (as the slope sees it)
    float getWaterHeight(unsigned x, unsigned y) const { return waterHeight_[index(x, y)]; }
    /// Nodes with a flow
    unsigned getNumFlowing() const { return numFlowing_; }
    /// Texture of the field: RGBA8, TEXELS per node spacing (rows: per row of nodes), linear between the nodes; red
    /// and green 0.5 + 0.5 * direction * strength, blue the strength, alpha half the narrowness of calm water and
    /// 0.5 + 0.5 * wildness of flowing water
    const std::vector<uint8_t>& getTexture() const { return texture_; }
    std::array<unsigned, 2> getTextureSize() const { return textureSize_; }
    /// Changes with every build (the shader uploads the texture again)
    unsigned getSerial() const { return serial_; }

private:
    /// Index of node (x, y) in the arrays per node
    unsigned index(unsigned x, unsigned y) const
    {
        RTTR_Assert(x < width_ && y < height_);
        return y * width_ + x;
    }

    unsigned width_ = 0, height_ = 0;
    std::vector<float> strength_, direction_, narrow_, waterHeight_, wild_;
    /// Strength and wildness before the mode of the tilted lakes, the nodes of tilted lakes and the mode
    std::vector<float> riverStrength_, riverWild_;
    std::vector<uint8_t> lake_;
    unsigned lakeMode_ = 0;
    unsigned numFlowing_ = 0;
    void applyLakes();
    std::vector<uint8_t> texture_;
    std::array<unsigned, 2> textureSize_ = {{0, 0}};
    unsigned serial_ = 0;
    void buildTexture();
};

} // namespace graphicsMod::riverFlow
