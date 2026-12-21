// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

/// Ground apron of the buildings (graphics mod): a narrow strip of calm ground around the foot of every building.
/// There the pattern of the grass of the ground texture, the tall grass and the ground decoration give way to the mean
/// color of the ground around it, a little paler and more earthy, so a building stands on trodden ground instead of
/// floating on the grass that runs on below it. The strip fades out softly away from the foot and on bright ground
/// without colour (snow), which has no pattern to calm. Only the terrain changes: the sprite of a building with its
/// yard, its stone base and the plants on it stays as it is. The tall grass does not grow on the yard and the strip
/// (tallGrass::Obstacle::Building). Granite, static and environment objects get a narrower seam of the same calm ground
/// (getNatureWidth, setting "ground_apron_nature"), so the grass of the ground texture does not grow into the foot of
/// a rock either.
///
/// The pass reads the G-buffer of the mask pass (graphicsMod::gbuffer: absolute height and object id per pixel) and
/// the mask of the look (layers): the foot of a pixel of a building lies its height lower on
/// the screen, the yard of a building is its foot. The calm color comes from a coarse mipmap level of a copy of the
/// world drawn so far, averaged over points of the ground around the pixel (objects left out). All distances are world
/// pixels, so the apron keeps its size in the world at every zoom.
///
/// The pass is a full screen quad blended over the world after the objects and before the shadows of the objects on
/// each other and at their foot, which lie on the apron.
///
/// Display only: no game state, only while the world look with its mask pass is shown and the switch (setting
/// "ground_apron") is on; it switches the G-buffer on with it. Without it, nothing changes.
namespace graphicsMod::groundApron {

/// Setting "ground_apron": 0 off, 1 narrow, 2 medium, 3 wide
constexpr unsigned MAX_LEVEL = 3;
/// Width of the apron from the foot of a building in world pixels (0 for level 0)
float getWidth(unsigned level);
/// Narrower width of the apron from the foot of granite, static and environment objects (mask layer Nature) in world
/// pixels, a light seam that keeps the grass of the ground texture from growing into their foot (0 for level 0). Drawn
/// only while the setting "ground_apron_nature" is on (default on; off: the apron stays at the buildings only).
float getNatureWidth(unsigned level);
/// Mipmap level of the copy of the world the calm color is taken from at a zoom (screen pixels per world pixel)
float getCalmLod(float screenPerWorld);

/// Setting "ground_apron_walls_only": the ground drawn with the sprite of a building (its ground mask, hdAssets) is no
/// foot, the apron starts only at its walls and stays off the edge of that ground (default off: that ground is the
/// foot, the apron runs around it)
bool isWallsOnly();

/// True if the next frame wants the pass: switched on and the G-buffer can be drawn
bool isWanted();

/// worldLook::DrawScope::finish: blends the apron over the world just drawn into the bound framebuffer. The G-buffer
/// must come from the mask pass of the same frame, maskTexture is the mask of the look (layers, player colors), width
/// and height the size of the world (viewport at 0, 0), keep the share of the strength kept far out
/// (frame::FrameContext::farViewKeep). Does nothing if switched off or unavailable.
void apply(unsigned maskTexture, unsigned width, unsigned height, float keep);

} // namespace graphicsMod::groundApron
