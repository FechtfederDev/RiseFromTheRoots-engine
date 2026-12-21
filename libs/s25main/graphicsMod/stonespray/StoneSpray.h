// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/clouds/CloudShadow.h"
#include <vector>

/// Spray of the waves at the stones of the shore (graphics mod, prototype, setting "water_surf_stone"): where a wave
/// hits a stone at the shore it breaks and throws spray that rises in front of the stone and over it and falls back.
/// The ground pass of the water already ends the swash at the foot of the stone and shows white water there; the
/// spray itself is drawn after the sprites (like the glow of the lava, in worldLook::DrawScope::finish) because it
/// rises over the stone, which the terrain pass cannot do, the stone is drawn later.
///
/// Per stone a small fixed number of drops, each with a seed from the node of the stone and the number of the wave, so
/// the drops are fixed to the world and the spray is a pure function of the flow phase of the water (nothing
/// flickers, scrolling and zooming change nothing but the place). Drops fly on a parabola from the foot of the stone,
/// shrink and fade; a few larger soft blobs at the foot make the white water of the breaking.
///
/// Display only: no game state, savegames, replays or network. Off (the default) nothing is collected or drawn.
namespace graphicsMod::stoneSpray {

/// Drops per stone and wave at full density
constexpr unsigned DROPS = 64;
/// Share of the wave cycle after the hit (plus the lead) over which the spray flies
constexpr float BURST = 0.5f;
/// Lead of the hit before the crest of the swash reaches the water line (the cycle share of the ground pass)
constexpr float LEAD = 0.04f;

/// One drop of a stone at a time of the burst
struct Drop
{
    float x, y;  ///< offset from the foot of the stone in world pixels (y down)
    float size;  ///< half width in world pixels
    float alpha; ///< opacity 0 to 1 before the strength
    /// Direction of the drop in flight (unit vector, y down) and half length along it in world pixels (at least the
    /// half width): a drop is a streak that is stretched along its flight, short at the top of its arc, long where it
    /// is fast. The foam at the foot lies flat, the veil is a round soft cloud
    float dirX, dirY, halfLength;
    float soft; ///< 0 hard edge streak ... 1 cloud of mist
};

/// Time of the burst 0 to 1 at a phase of the flow 0 to 1 (a stone with the share offset of its own); -1 outside
float getBurstTime(float flowPhase, float offset);

/// Drops of the stone with the seed at the burst time tt and the wave number. throwPx: reach of the spray to the side
/// and in height, footPx: radius of the foot, density 0 to 1: share of the drops that show
std::vector<Drop> getDrops(unsigned seed, unsigned wave, float tt, float throwPx, float footPx, float density);

/// Whether an object of the map is a stone for the spray: granite, the stone decorations of the map list (pebble 502,
/// rock 504 and 511, heaps of stones 551 to 555) and the stalagmites of the campaign set (file 1, even ids 0 to 12).
/// Never plants (cacti, bushes, grass), trees, mushrooms or bones. file 0xFFFF is the generic map list
bool isStone(bool granite, unsigned file, unsigned id);

/// Forgets the stones of the last frame
void beginFrame();

/// A stone at the shore at the world position, steps from the shore (0 = at the shore), seed from the node
void addStone(float x, float y, unsigned steps, unsigned seed);

/// Number of stones of the frame
unsigned getNumStones();

/// worldLook::DrawScope::finish: draws the spray of the stones collected in this frame into the bound framebuffer of
/// width x height pixels. Does nothing if switched off, without stones or unavailable.
void apply(const cloudShadow::View& view, unsigned width, unsigned height);

} // namespace graphicsMod::stoneSpray
