// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include "graphicsMod/farview/FarViewRenderer.h"
#include <array>
#include <vector>

/// The overlay of the views of the far view: the spots of a frame (FarViewGame collects them) are drawn by the colour
/// pass of the map look (FarViewOverlay.glsl) over the ground only: buildings, trees, rocks and figures are not
/// touched, the marks (coins) shine over them. Display only: reads nothing of the game but what FarViewGame gave.
namespace graphicsMod::farView::overlay {

/// Most spots the shader holds (the rest of a frame is dropped)
constexpr unsigned MAX_SPOTS = 96;

/// The values of the settings in their units
struct Params
{
    float edgePx;  ///< "far_view_aura_edge_px": width of the bright edge in pixels of the world
    float fill;    ///< "far_view_aura_fill_percent" as a share: colour inside of the edge
    float flicker; ///< "far_view_aura_flicker_percent" as a share
    float merge;   ///< "far_view_aura_merge_percent" as a share: 0 maximum of the single auras, 1 sum of the field
};
Params getParams();

/// Seconds the views animate by: the game time with the time into the game frame while the frames are reproducible,
/// else the time since the first call
double getSeconds();

/// A new frame of objects starts: the spots of the frame before are gone
void begin();
/// A spot of this frame (centre as the objects draw it)
void add(const Spot& spot);
/// Spots collected in this frame
const std::vector<Spot>& getSpots();

/// Colour of the glow of a power from 0 (dark red, matt) over orange and gold to 1 (white hot): the brightness only
/// rises with the power, so it reads without telling the hues apart. The shader has the same ramp.
std::array<float, 3> getGlowColour(float power);
/// Number of lines of the lines look for a power from 0 to 1: one for the weakest, MAX_LINES for the strongest
constexpr unsigned MAX_LINES = 6;
unsigned getNumLines(float power);
/// The distance of a map offset (dx, dy in world pixels) to the centre of a building in nodes: the reach of the land
/// as a rounded hexagon (a node is 56 pixels wide and 28 high, the rows stand half a node apart). The shader has the
/// same measure.
float getReachDistance(float dx, float dy);
/// The distance of a map offset (dx, dy in world pixels) in nodes as the game counts it (World::calcDistance): a step
/// along a row or to a neighbour in the next row each counts one, so the nodes at one distance form a hexagon, flat at
/// the top and the bottom. The band of a reach (SpotKind::Band) has the same measure in the shader.
float getNodeDistance(float dx, float dy);

/// Sets the uniforms of the overlay of this frame in the colour program (bound): the spots moved by mapOffset (the
/// objects are drawn this far before the map), the values of the settings and the time. No spots: only the count 0.
void upload(unsigned program, const DrawPoint& mapOffset);

} // namespace graphicsMod::farView::overlay
