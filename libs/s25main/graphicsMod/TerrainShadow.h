// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "RTTR_Assert.h"
#include <array>
#include <cstdint>
#include <vector>

namespace graphicsMod::frame {
struct FrameContext;
}

/// Cast shadow of the terrain (graphics mod): long shadows of the mountains, buildings on a shaded slope lit only at
/// the top. The sun stands still, so once per map every node is tested along the direction
/// of the sun: up to which height above its ground does the terrain block the sun (horizon test of any length on the
/// height field, in world pixels with HEIGHT_FACTOR)? That is the shadow height of the node, together with the width of
/// its soft edge (penumbra, growing with the distance to the blocking terrain). Ground in the shadow (height 0 below
/// the shadow height) is darkened after the terrain and the roads are drawn; objects can be lit per pixel by their
/// height above their foot (graphicsMod::wallLight).
///
/// The direction of the sun on the ground is that of the cast shadows of the objects (frame::getSun: for the sun of the
/// original the light comes from the front left). Its elevation is lower than the one of the shadows of the original
/// sprites: with that steep sun no hill of the maps would throw a shadow at all. The length of the shadow per pixel of
/// height is LENGTH for the sun of the original and grows with its shadows (frame::getSunLengthScale).
///
/// The shadow heights are kept per node and computed again only where the game changes heights (the leveller at
/// construction sites): for the nodes in the shadow direction behind the changed node. Display only: nothing in game
/// state, savegames, replays or network changes. Without the setting nothing is computed or drawn.
namespace graphicsMod::terrainShadow {

/// Setting "terrain_shadow": 0 off (default, bit identical), 1..3 darkness of the ground in the shadow of the terrain
/// (brightness relative to flat ground: SHADE)
constexpr unsigned MAX_LEVEL = 3;
constexpr std::array<float, MAX_LEVEL + 1> SHADE = {1.f, 0.7f, 0.55f, 0.43f};
void setLevel(unsigned level);
unsigned getLevel();
/// Length of the shadow on the ground per pixel of height for the sun of the original
constexpr float LENGTH = 2.5f;
/// True if the ground shadow is drawn now: level > 0, the world look applies and not the mask pass of the capture mode
bool isShown(const frame::FrameContext& context);
/// True if the shadow heights are wanted this frame: for the ground (isShown) or for the objects (wallLight)
bool isFieldWanted(const frame::FrameContext& context);

/// Soft edge: width of the penumbra at the blocking terrain (pixels of height) and its growth per pixel of distance on
/// the ground, relative to the slope of the sun ray (the sun is not a point; a wide edge keeps steps away)
constexpr float MIN_SOFT = 6.f;
constexpr float SOFT_PER_DISTANCE = 0.25f;
/// Step of the horizon test on the ground in pixels
constexpr float STEP = 6.f;

/// Shadow of one node: up to this height above the ground (world pixels, negative: the sun has room) the terrain
/// blocks the sun, with a soft edge of this width
struct NodeShadow
{
    float height = -1e4f;
    float soft = MIN_SOFT;
};
/// Share of the sun at a height h above the ground (0 shadow, 1 sun): linear over the soft edge
float getLit(const NodeShadow& s, float h);
/// Brightness factor of the ground at a node (multiplies the image): towards the shade of the level where the node is
/// in shadow, never darker than that through the slope shading of the original (nodeShade: groundShade of the node,
/// 1 flat), no factor above 1
float getGroundFactor(float lit, float nodeShade, unsigned level);
/// Brightness of the slope shading of the original at a node relative to flat ground, from its shadow value 0..128 as
/// TerrainRenderer::updateVertexColor (the same as wallLight::groundShade)
float getNodeShade(unsigned shadow);

/// Shadow heights of a map (wrapping around like the map). Heights per node in world pixels (altitude *
/// HEIGHT_FACTOR), index y * width + x.
class Field
{
public:
    /// Along the direction of the sun of now (frame::getSunOnScreen), kept for the updates
    void build(unsigned width, unsigned height, const std::vector<float>& heights, float length);
    /// Heights changed at these nodes (new heights of all nodes): only the nodes whose ray may cross them again
    /// (returns how many nodes were computed)
    unsigned update(const std::vector<unsigned>& changed, const std::vector<float>& heights);
    bool empty() const { return nodes_.empty(); }
    unsigned getWidth() const { return width_; }
    unsigned getHeight() const { return height_; }
    float getShadowLength() const { return length_; }
    const NodeShadow& get(unsigned node) const
    {
        RTTR_Assert(node < nodes_.size());
        return nodes_[node];
    }
    /// Height of the terrain at a point of the flat map (x, y in pixels without the heights), linear on the triangles
    float getTerrainHeight(float x, float y) const;
    /// The horizon test of one node
    NodeShadow computeNode(unsigned x, unsigned y) const;
    /// Slope shading of the original at a node from the heights (World::recalcShadow), 0..128
    unsigned getShadowValue(unsigned node) const;

private:
    float heightAt(int x, int y) const;
    unsigned width_ = 0, height_ = 0;
    float length_ = 0.f;
    /// Unit direction towards the sun on the screen at the build
    std::array<float, 2> sunDir_ = {{0.f, 0.f}};
    float maxHeight_ = 0.f;
    std::vector<float> heights_;
    std::vector<NodeShadow> nodes_;
};

/// Statistics (control channel)
struct Stats
{
    /// Field built for the map shown, its nodes in shadow at the ground (lit < 1)
    bool built = false;
    unsigned shadedNodes = 0;
    /// CPU time of the last full build and of the last update after a change of heights (ms), nodes computed then
    float buildMs = 0.f;
    float updateMs = 0.f;
    unsigned updateNodes = 0;
    /// Triangles darkened in the last frame
    unsigned triangles = 0;
};
Stats getStats();
void setBuildStats(bool built, unsigned shadedNodes, float buildMs);
void setUpdateStats(float updateMs, unsigned nodes, unsigned shadedNodes);

/// Darkens the image under the triangles (positions in world pixels, three per triangle, one factor per corner) by
/// multiplying with the factors. Fixed function, GL state as before afterwards.
void drawGround(const std::vector<std::array<float, 2>>& positions, const std::vector<float>& factors);

} // namespace graphicsMod::terrainShadow
