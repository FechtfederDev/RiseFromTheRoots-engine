// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <vector>

/// Distance to the logical border of a set of terrain triangles (water, lava, ...) on the triangle lattice of the map,
/// for shaders that draw an edge off the triangle edges without moving the logical border (the edge of ice of the water
/// surface, the rim of the lava surface). Game independent: only the lattice of TerrainRenderer (2 triangles per node:
/// triangle 2 i with the corners node, south west, south east; 2 i + 1 with node, south east, east; odd rows shifted
/// half a node to the right; the map wraps around).
///
/// Per corner the edges of the border that start at it ("rays", one bit per direction), per point of a triangle the
/// signed distance to the nearest of these edges on the undistorted lattice (node spacing 1), exact while the border is
/// nearer than about half a node. The nodes on the border keep a small area outside around them (figures stand there).
namespace graphicsMod::triangleBorder {

/// Directions from a node in the order of the bits of getRays: east, south east, south west, west, north west, north
/// east (60 degrees apart, y down)
constexpr unsigned NUM_NODE_DIRECTIONS = 6;

/// Edges from node (x, y) between a triangle inside and one outside: bit k for direction k (see above). inside: 2
/// triangles per node (see above)
unsigned getRays(unsigned width, unsigned height, const std::vector<bool>& inside, unsigned x, unsigned y);

/// Signed distance of a point of a triangle to the border in node spacings (positive inside), as the shader computes
/// it (getGlsl): the nearest of the border edges starting at the corners (rays per corner as getRays). Corners on the
/// border keep the outside within nodeRadius. secondTriangle: triangle 2 i + 1 of a node (corners node, south east,
/// east), otherwise 2 i (node, south west, south east); bary per corner.
float getSignedDistance(bool secondTriangle, bool inside, const std::array<unsigned, 3>& rays,
                        const std::array<float, 3>& bary, float nodeRadius);

/// GLSL 1.20 functions without #version (also valid GLSL 3.30), to be put in front of a shader:
///   float triangleBorderDistance(vec3 rays, float cell, vec3 bary, float nodeRadius)
/// rays: getRays of the three corners (whole numbers), cell: 1 for the second triangle of a node plus 2 if inside,
/// bary: barycentric coordinates per corner. Same as getSignedDistance.
const char* getGlsl();

} // namespace graphicsMod::triangleBorder
