// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstdint>

/// Obstacles on a surface that waves break at (graphics mod, prototype, setting "water_surf_stone"). An obstacle knows
/// no medium: the surface takes the list and decides itself how it breaks there. The water (waterSurface::ShoreDistance
/// ::setObstacles, stoneSpray::Source) ends its waves at the footprint, breaks them with white water and spray thrown
/// back to where they came from and is calmer in the lee; a lava surface would take the same list and splash glow.
/// Nothing assumes a shore: an obstacle in the open water gets the breaking all around, strongest on the side the
/// waves come from. The stones at the shore are the first source (TerrainHookWater); ships, piers or harbour buildings
/// would be a source of their own that fills the same list.
namespace graphicsMod {

/// The ground an obstacle stands on: an ellipse around its centre in world pixels as drawn, with a semi-axis per side
/// (left and right of the centre, front: towards the viewer, back: away from him). All 0: none
struct Footprint
{
    uint8_t left = 0, right = 0, front = 0, back = 0;
    bool operator==(const Footprint& o) const
    {
        return left == o.left && right == o.right && front == o.front && back == o.back;
    }
    bool operator!=(const Footprint& o) const { return !(*this == o); }
};

/// An obstacle on a surface: where it stands, its ground and how hard the waves break at it
struct SurfaceObstacle
{
    /// its centre on the ground plane in node spacings: x to the right, y the row times the depth of a row
    /// (waterSurface::ShoreDistance::SURF_ROW)
    float x = 0.f, y = 0.f;
    Footprint foot;
    /// how hard the waves break at it, 0 to 1
    float strength = 1.f;
};

} // namespace graphicsMod
