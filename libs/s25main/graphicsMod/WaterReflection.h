// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"

namespace graphicsMod::frame {
struct FrameContext;
}

/// Reflections of the shore in the water (graphics mod, prototype): trees, buildings, rocks and raised banks mirror
/// faintly in the water in front of them, broken up by small ripples.
///
/// Screen space reflection in the iso view: a point at height z above the water level H_w shows on the screen 2 (z -
/// H_w) world pixels above its mirror image. For a water pixel the pass marches upwards on the screen: at the screen
/// distance 2 u (world pixels times zoom) the reflected ray is u above the water. The first pixel of the G-buffer
/// (graphicsMod::gbuffer, absolute height per pixel) there that is higher than the ray, but not more than THICKNESS,
/// and belongs to a building, tree, object of nature or to terrain clearly above the water, is the one reflected; its
/// colour comes from a copy of the world just drawn. Objects only mirror in water in front of their foot node (the
/// object id of the G-buffer names its row; compared on level ground, not by rows, so the water right in front of an
/// object standing in it mirrors it too), at the level of the last water the march passed (the water drawn on sloped
/// ground lies lower away from the shore: measured from there, the reflection would begin below the foot); terrain
/// fades in with its height above the water. Level 1: figures, flags,
/// signs and borders are never reflected. Level 2: figures (their bodies go into the G-buffer, gbuffer::FigureScope, at
/// their walking position, so the reflection moves with them) and flags are reflected too, objects far behind the
/// shore fade, lower banks and a farther zoom show reflections, the swamp of the greenland drawn as water receives them
/// too (calmer; marked in the G-buffer, gbuffer::SWAMP_ID). Besides it, the water itself is the only
/// receiver. Ripples (sines in world coordinates, game time) shift the sample sideways, more with the distance; bright
/// water (foam, glints) keeps its colour, far out (zoom below 1) the reflections fade.
///
/// Display only: no game state, only while the world look with its mask pass and the new water
/// (waterSurface::isShown) are shown and the switch (setting "water_reflection") is on; it switches the G-buffer on
/// with it. Without it, nothing changes.
namespace graphicsMod::waterReflection {

/// Setting "water_reflection": 0 off (default), 1 on (prototype), 2 also figures and flags, from a farther zoom
/// on, low banks too, objects far behind the shore fade (prototype)
constexpr unsigned MAX_LEVEL = 2;
void setLevel(unsigned level);
unsigned getLevel();
/// Share of the reflected colour on calm, dark water at zoom 1 and above
constexpr float STRENGTH = 0.36f;
/// Steps and range of the march (world pixels of height above the water), thickness of the reflected surfaces
constexpr unsigned STEPS = 28;
constexpr float U_MAX = 84.f;
constexpr float THICKNESS = 20.f;
/// Level 2: thickness of figures and flags (thin, just over a step of the march), their reflection fades with the
/// height above the water from FIGURE_FADE_START to FIGURE_FADE_END (world pixels)
constexpr float FIGURE_THICKNESS = 4.f;
constexpr float FIGURE_FADE_START = 16.f;
constexpr float FIGURE_FADE_END = 56.f;
/// Level 2: the sides of the reflection of figures and flags are soft over this many world pixels
constexpr float FIGURE_SOFT = 1.5f;
/// Thickness of trees: they are drawn upright without depth and the ray passes between their leaves, so they are as
/// thin as figures (with THICKNESS a ray through a gap would take the next leaf above it and fill the water under the
/// crown with stripes)
constexpr float TREE_THICKNESS = 4.f;
/// Terrain is reflected from this height above the water (world pixels) on, fully from TERRAIN_FULL (mountains)
constexpr float TERRAIN_MIN = 4.f;
constexpr float TERRAIN_FULL = 12.f;
/// Level 2: lower banks
constexpr float TERRAIN_MIN_WIDE = 2.f;
constexpr float TERRAIN_FULL_WIDE = 8.f;
/// Zoom (screen pixels per world pixel) where the reflections start to fade and where they are gone
constexpr float FADE_FULL = 1.f;
constexpr float FADE_GONE = 0.6f;
/// Level 2: visible farther out (fully from zoom 0.75 on); below FADE_GONE_WIDE (far out, zoom 0.5, where nobody
/// notices) there is no pass and no figure in the G-buffer at all
constexpr float FADE_FULL_WIDE = 0.75f;
constexpr float FADE_GONE_WIDE = 0.55f;
/// Strength of the reflections at the level for screenPerWorld screen pixels per world pixel (0 far out)
float getZoomFade(float screenPerWorld, unsigned level = 1);
/// Start of a frame drawn with the look at screenPerWorld screen pixels per world pixel: true if it wants the pass
/// (switched on, the new water is shown in the context, the G-buffer can be drawn and the zoom shows the
/// reflections); else neither the pass nor the figures in the G-buffer are needed. wasShown() is false until apply()
/// runs.
bool beginFrame(const frame::FrameContext& context, float screenPerWorld);
/// worldLook::DrawScope::finish: mirrors the shore into the water of the world just drawn into the bound framebuffer.
/// The G-buffer must come from the mask pass of the same frame, maskTexture is the mask of the look, width and height
/// the size of the world (viewport at 0, 0), worldCenter the world position (pixels) at the centre of the view,
/// mapHeight the rows of the map, keep the share of the strength kept far out (frame::FrameContext::farViewKeep).
/// Does nothing if switched off or unavailable.
void apply(unsigned maskTexture, unsigned width, unsigned height, const PointF& worldCenter, unsigned mapHeight,
           float keep);
/// Last error (empty: none); after an error the switch stays without effect
const char* getError();
/// The pass ran in the last frame drawn with the look (control channel)
bool wasShown();

} // namespace graphicsMod::waterReflection
