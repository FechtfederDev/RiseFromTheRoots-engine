// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstdint>
#include <vector>

namespace graphicsMod::frame {
struct WorldOnScreen;
}

/// Glow of the lava on its surroundings (graphics mod): the ground, rocks, buildings and figures close to
/// lava take on a warm orange-red light that flickers slowly and calmly, strongest at the lava and fading out over a
/// few nodes. The distance to the lava per node comes from terrainLavaGround::makeNearField (steps over the six
/// neighbours of the nodes that touch a lava triangle), read in the shader like the cobble ground does.
///
/// One full screen quad over the whole world (like the cloud shadows), after the passes of the world look and before
/// the colour balance: it is blended as light on the colour (dst * (1 + glow), so the dark and the bright parts keep
/// their relations, no fog over the shadows) and reads nothing but the field, so ground, objects and figures are lit
/// alike and the colours of the players stay readable (the strength is limited to MAX_GLOW). Without normals the light
/// falls by distance only; the side of an object facing the lava follows with the normals of the G-buffer (M4).
///
/// The flicker is a pattern of the world (periodic with the map, so it has no seam at the border of the map) in the
/// phase of a slow oscillation, so neighbouring places glow a little out of step and nothing shimmers while the view
/// scrolls or zooms. Time is the real time, with reproducible frames (devConfig::isReproducible) the time of the
/// game, so every recording shows the same glow.
///
/// Display only: no game state, savegames, replays or network. Off (setting "lava_glow" = 0) the pass is skipped and
/// the picture is exactly as without it. On by default, it acts only while the look of the world is shown.
namespace graphicsMod::lavaGlow {

/// Largest reach of the glow in nodes: the field holds the closeness over this many steps, the reach of the setting
/// "lava_glow_reach_nodes" is a part of it
constexpr float MAX_REACH_NODES = 16.f;
/// Gain of the red of the colours right at the lava at 100 percent strength (the colour times 1 + gain, tinted by TINT)
constexpr float MAX_GLOW = 1.6f;
/// Warm tint of the light (display colour)
constexpr float TINT[3] = {1.f, 0.36f, 0.07f};
/// Size of a cell of the pattern of the phases on the ground (world pixels): neighbouring places differ in phase over
/// about this length
constexpr float PHASE_CELL_PX = 320.f;
/// Weights of the two swings in the level of the flicker: the first swing leads, the second one breaks its regularity
constexpr double FIRST_SWING_WEIGHT = 0.65;
constexpr double SECOND_SWING_WEIGHT = 0.35;
/// Length of the second swing in periods of the first: no small whole ratio, so the two drift against each other
constexpr double SECOND_SWING_PERIODS = 1.7;
/// Phase of the second swing in turns: the phase of the place times the scale plus the offset, so the two swings of a
/// place rarely peak together
constexpr double SECOND_SWING_PHASE_SCALE = 1.9;
constexpr double SECOND_SWING_PHASE_OFFSET = 0.3;

/// The values of the settings in their units
struct Params
{
    float reachNodes;       ///< "lava_glow_reach_nodes": nodes from the lava to the end of the glow
    float strength;         ///< "lava_glow_strength_percent" as a share (1 = 100 %)
    float flickerDepth;     ///< "lava_glow_flicker_percent" as a share: how far the light dips below its peak
    float flickerPeriodSec; ///< "lava_glow_period_s": seconds of one swing of the flicker
};

/// Values of the settings now
Params getParams();

/// Closeness 0 to 1 of a place at distanceNodes from the lava for the reach: 1 at the lava, 0 at the reach, with a
/// soft end (the square of the linear fall). The shader computes the same.
float getGlow(float distanceNodes, float reachNodes);

/// Share of the peak the light has at a time: 1 - depth * (1 - level), level in 0 to 1 from two swings (periods
/// periodSec and SECOND_SWING_PERIODS times it) with the phase of the place (0 to 1). The shader computes the same.
float getFlicker(double seconds, float phase, float depth, float periodSec);

/// Gain of the colour at the peak of the flicker right at the lava for the settings (the light is TINT times it)
float getPeakGain(const Params& params);

/// Field of the distance to the lava of the map drawn now (width x height nodes as terrainLavaGround::makeNearField
/// with reach MAX_REACH_NODES); empty (0 x 0): no lava. Uploaded on first use after a change.
void setField(unsigned width, unsigned height, std::vector<uint8_t> field);

/// Distance to the lava in nodes of a byte of the field
float getDistanceOfByte(uint8_t value);

/// True if the next frame wants the pass: switched on, a field with lava and not failed
bool isWanted();

/// worldLook::DrawScope::finish: adds the glow to the world just drawn into the bound framebuffer of width x height
/// pixels (viewport at 0, 0). Does nothing if switched off, without lava or unavailable.
void apply(const frame::WorldOnScreen& view, unsigned width, unsigned height);

} // namespace graphicsMod::lavaGlow
