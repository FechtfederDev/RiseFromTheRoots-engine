// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "RTTR_Assert.h"
#include <array>
#include <vector>

/// Field of the heights of the map for the terrain surface shader of the graphics mod: on the CPU, once per map, the
/// heights of the nodes give a field per node: a slope shading with a light from the front left (the side light of the
/// look) with soft cast shadows and a little occlusion in hollows, how exposed the node is (high and convex vs. low and
/// concave) and how steep it is. The snow look (terrainSnow) reads it per vertex; the materials of the snow and the
/// wasteland ground take its light.
///
/// Display only. Game independent: the caller gives the heights of the nodes (laid out as in terrainSurface: rows of
/// width nodes, odd rows shifted half a node to the right) and the shading of the original per node.
namespace graphicsMod::terrainMountain {

/// Geometry of the map: distance of two rows on the ground (world pixels times sqrt(3), as the ground position of the
/// terrain surface; nodes in a row are frame::NODE_DX apart), height per unit of the altitude of a node in the same
/// units (the map shows 5 screen pixels per unit, seen from 35.3 degrees: 5 / cos 35.3)
constexpr float NODE_DY = 48.497423f;
constexpr float HEIGHT_PER_UNIT = 6.1237244f;

/// Light from the sun, normalized: x to the right, y towards the viewer (down the screen), z up; on the ground towards
/// the sun (frame::getSunOnGround), lower than it by the same factor (frame::getSunLengthScale)
std::array<float, 3> getLight();

/// Field per node, the attribute per vertex of the shader (vec4 on ATTRIBUTE_UNIT)
struct NodeField
{
    float height;   ///< height in world pixels (for the layers along the contour lines)
    float exposure; ///< 0 low and in hollows .. 1 high and on ridges and tops
    float shade;    ///< factor on the shading of the original: slope light, cast shadow and occlusion of the new look
                    ///< divided by the shading of the original (so fog of war stays as it is)
    float steep;    ///< 0 flat .. 1 at 45 degrees and steeper
};

/// Shading of the original by the shadow value of a node (0..128) relative to a flat node (64): the vertex color of
/// RttR before the fog of war
float getOriginalShade(float shadow);

/// Fields of all nodes of a map. Built once per map; refresh(...) after the height of a node changed.
class Field
{
public:
    /// altitude: per node (row major, width * height), in units of the game. shadow: per node the shading of the
    /// original (0..128, flat 64), see getOriginalShade
    void build(unsigned width, unsigned height, const std::vector<float>& altitude, const std::vector<float>& shadow);
    /// The altitude (and the shadow of the original) of some nodes changed: recompute the nodes around them
    void refresh(const std::vector<unsigned>& nodes, const std::vector<float>& altitude,
                 const std::vector<float>& shadow);
    const NodeField& get(unsigned node) const
    {
        RTTR_Assert(node < fields_.size());
        return fields_[node];
    }
    bool empty() const { return fields_.empty(); }
    unsigned getWidth() const { return width_; }
    unsigned getHeight() const { return height_; }
    /// Light of the slope at a node without cast shadow and occlusion (relative to flat ground), for tests
    float getSlopeLight(unsigned node) const;
    /// 1 where the node lies in the cast shadow of higher ground towards the light, 0 in the light, for tests
    float getCastShadow(unsigned node) const;

private:
    /// Recompute everything for the nodes in the window of radius r around (x, y) (all with r = 0)
    void compute(int x0, int y0, int radius);

    unsigned width_ = 0, height_ = 0;
    std::vector<float> altitude_, shadow_;
    /// Stages: heights in world pixels, smoothed, broad mean (exposure), slope light, cast shadow
    std::vector<float> z_, z1_, broad_, slope_, cast_;
    float minZ_ = 0.f, maxZ_ = 0.f;
    std::vector<NodeField> fields_;
};

/// Attribute per vertex: texture coordinate unit (vec4) the terrain surface reads the field from
constexpr unsigned ATTRIBUTE_UNIT = 7;

/// While drawing terrain: the field per vertex (4 floats per vertex, parallel to the vertex arrays drawn) on
/// ATTRIBUTE_UNIT; nothing if data is nullptr
class AttributeScope
{
public:
    explicit AttributeScope(const float* data);
    ~AttributeScope();
    AttributeScope(const AttributeScope&) = delete;
    AttributeScope& operator=(const AttributeScope&) = delete;

private:
    bool active_;
};

/// Look of a terrain for terrainSurface::DrawScope (the snow look takes the mean color of the snow texture)
struct Look
{
    bool rock = false;          ///< rock (not the mountain meadow): the edge zone of the field
    bool isRockTerrain = false; ///< a rock terrain, also without the field: the colour of the mountains acts on it
    std::array<float, 3> meanColor = {{0.5f, 0.5f, 0.5f}}; ///< mean color of its texture (0..1)
};

/// Zone at the border of the rock per node (0 deep in the rock .. 1 away from it) from the share of rock among the 6
/// triangles around each node (one blur over the neighbours; rockShare has width * height entries, else all 1)
std::vector<float> getEdgeZone(unsigned width, unsigned height, const std::vector<float>& rockShare);
/// Damps exposure and steepness of the field in the zone, with the strength of the edge of the mountains at
/// level 2 (the snow look reads the field)
void applyEdgeZone(NodeField& field, float zone);

/// GLSL 1.20: the declaration of the field of the vertex shader (varying vec4 vMount) for the fragment shader of the
/// terrain surface, placed before main
const char* getGlsl();

} // namespace graphicsMod::terrainMountain
