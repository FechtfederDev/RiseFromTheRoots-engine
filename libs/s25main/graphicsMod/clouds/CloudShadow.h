// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"

/// Shadows of clouds (graphics mod): large soft patches of shade that drift slowly with the wind over the whole world,
/// the terrain as well as buildings, trees and figures, but not over the interface. The clouds themselves are not
/// drawn, they would hide the game.
///
/// The pattern is a soft noise in world coordinates (the ground plane: screen y of the map times
/// frame::GROUND_Y_SCALE), so it stays fixed to the world while the view scrolls or zooms. It repeats with the map, so
/// it continues without a seam where the map wraps. Two layers drift with the wind at different speeds, so the patches
/// change their shape slowly while they move. The wind and its clock are those of the frame (frame::WIND_DIRECTION,
/// frame::getWindSeconds).
///
/// The pass is a full screen quad multiplied onto the world (blending, no copy of the image) after the shadows of the
/// objects, before the passes of the world look. The darkening is limited, so the colours of the players stay
/// readable, and a little less in blue (the light of the sky still falls into the shade).
///
/// Display only: no game state, only while the world look is shown and the switch (setting "cloud_shadow") is on.
/// Without it, nothing changes.
namespace graphicsMod::cloudShadow {

/// Setting "cloud_shadow": 0 off, 1 subtle, 2 stronger
constexpr unsigned MAX_LEVEL = 2;
/// Darkening in linear light under a full cloud for a level (0 for level 0)
float getStrength(unsigned level);

/// Size of a cell of the large layer of the pattern on the ground (world pixels): a patch of shade is about half of it,
/// so at zoom 1 to 3 a few large patches cover parts of the view
constexpr float CELL_PX = 1200.f;
/// Speed of the large layer (world pixels per second along the ground, along frame::WIND_DIRECTION); the small layer
/// drifts slower
constexpr float WIND_SPEED_PX = 30.f;

/// Number of cells of a layer along a side of the map of mapPx world pixels: about mapPx / cellPx, at least 1, so the
/// pattern repeats exactly with the map
unsigned getCells(float mapPx, float cellPx);
/// Shift of a layer drifting with velocity (world pixels per second) after seconds, wrapped into the map
/// [0, mapSize); in double, so a long session keeps its precision
PointF getDrift(double seconds, const PointF& velocity, const PointF& mapSize);

/// Where the world is on the screen in the frame drawn now
struct View
{
    /// World pixel at the centre of the view (GameWorldView offset plus half its size)
    PointF worldCenter;
    /// Centre of the view in pixels of the framebuffer (x right, y up)
    PointF screenCenter;
    /// Screen pixels per world pixel (zoom times the DPI scale)
    float screenPerWorld = 1.f;
    /// Size of the map in world pixels
    PointF mapSize;
};

/// True if the next frame wants the pass: switched on and not failed
bool isWanted();

/// worldLook::DrawScope::finish: multiplies the cloud shadows onto the world just drawn into the bound framebuffer of
/// width x height pixels (viewport at 0, 0). Does nothing if switched off or unavailable.
void apply(const View& view, unsigned width, unsigned height);

} // namespace graphicsMod::cloudShadow
