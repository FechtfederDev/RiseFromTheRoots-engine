// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/WaterSurface.h"
#include "graphicsMod/clouds/CloudShadow.h"
#include "gameData/MapConsts.h"
#include <vector>

/// Spray of the waves at the stones of the shore (graphics mod, prototype, setting "water_surf_stone"): where a wave
/// hits a stone at the shore it breaks at its foot and its water runs out flat over the surface: a crown of foam that
/// spreads from the face of the stone over the water and thins out, a few drops that skim low over the water and
/// fall back onto it, a thin low mist. In the oblique view of the game nothing stands up high. The ground pass of the
/// water ends the swash and the breakers at the foot of the stone (its ground as drawn, waterSurface::Footprint) and
/// shows white water there; the spray itself is drawn after the sprites (like the glow of the lava, in
/// worldLook::DrawScope::finish), the stone is drawn after the terrain.
///
/// Per stone a small fixed number of drops, each with a seed from the node of the stone and the number of the wave, so
/// the drops are fixed to the world and the spray is a pure function of the flow phase of the water (nothing
/// flickers, scrolling and zooming change nothing but the place).
///
/// Display only: no game state, savegames, replays or network. Off (the default) nothing is collected or drawn.
namespace graphicsMod::stoneSpray {

/// Drops per stone and wave at full density (few: a wave tears off a handful of tufts, not a rain)
constexpr unsigned DROPS = 24;
/// Bunches the drops tear off in (drops of a bunch share direction and time, so the spray rips apart in tufts)
constexpr unsigned BUNCHES = 6;
/// Pieces of the crown of foam that runs out over the water (they overlap to a band along the arc)
constexpr unsigned CROWN = 20;
/// Softness of a piece of foam on the water (Drop::soft): flat inside, a soft rim (the shader draws it so)
constexpr float FOAM_SOFT = 0.9f;
/// Softness of a piece of the crown (Drop::soft): soft across only, so that the pieces join to one band along the arc
constexpr float BAND_SOFT = 0.8f;
/// Highest a drop flies over the water as a share of the reach of the spray: it skims, it does not stand up
constexpr float SKIM_HEIGHT = 0.22f;
/// Depth on the screen of a length of the ground (world pixels as drawn: a node spacing is TR_W wide, a row TR_H high
/// and waterSurface::ShoreDistance::SURF_ROW deep)
constexpr float GROUND_DEPTH =
  static_cast<float>(TR_H) / (static_cast<float>(TR_W) * waterSurface::ShoreDistance::SURF_ROW);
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
    float soft; ///< 0 hard edge streak, BAND_SOFT a piece of a band, FOAM_SOFT a flat patch of foam, 1 cloud of mist
};

/// Time of the burst 0 to 1 at a phase of the flow 0 to 1 (a stone with the share offset of its own); -1 outside
float getBurstTime(float flowPhase, float offset);

/// Drops of the stone with the seed at the burst time tt and the wave number. throwPx: how far the water runs out over
/// the surface, footPx: radius of the foot, density 0 to 1: share of the drops that show, dirX, dirY: direction to
/// the water on the ground (x right, y towards the viewer, any length; 0, 0: towards the viewer), the spray runs out
/// to that side, never over the land behind the stone. The offsets are from the origin of the spray (at the edge of
/// the foot on the side of the water, see addStone) in world pixels as drawn (y down, the ground foreshortened by
/// GROUND_DEPTH)
std::vector<Drop> getDrops(unsigned seed, unsigned wave, float tt, float throwPx, float footPx, float density,
                           float dirX = 0.f, float dirY = 1.f);
/// Whether an object of the map is a stone for the spray: granite, the stone decorations of the map list (pebble 502,
/// rock 504 and 511, heaps of stones 551 to 555) and the stalagmites of the campaign set (file 1, even ids 0 to 12).
/// Never plants (cacti, bushes, grass), trees, mushrooms or bones. file 0xFFFF is the generic map list
bool isStone(bool granite, unsigned file, unsigned id);

/// How exposed a stone at the shore is to the waves, 0 (calm water: a pond, a lake, a narrow channel) to 1 (a beach at
/// open water): the openness of the water in front of the shore times its share of sand, weighted like the surf of the
/// ground pass (a grass shore gets waterSurface::SURF_GRASS of the surf of a beach). sand and open as
/// waterSurface::ShoreDistance::getNodeSurf, 0 to 1
float getExposure(float sand, float open);
/// Size of the spray at an exposure (getExposure) as factors of the full spray: reach of the spray, share of the drops
/// and opacity. A beach at open water gets the full spray, calm water a small splash only
struct SpraySize
{
    float throwShare, densityShare, alphaShare;
};
SpraySize getSpraySize(float exposure);
/// Forgets the stones of the last frame
void beginFrame();

/// Extent of the sprite of a stone from its node in world pixels as drawn: to the left, to the right and below
struct Sprite
{
    float left = 0.f, right = 0.f, below = 0.f;
};
/// The ground a stone stands on after its sprite: a little inside its width to the sides, as deep as it is wide to
/// the back (round on the ground), to the front no farther than the sprite reaches down (the waves end where the stone
/// shows). reachPx (water_surf_stone_reach_px) is the least radius, for small stones and unknown sprites
waterSurface::Footprint getFoot(const Sprite& sprite, float reachPx);
/// Distance from the node to the edge of the foot in the direction dirX, dirY on the screen (world pixels as drawn,
/// y down, any length): where the spray starts on the side of the water
float getFootReach(const waterSurface::Footprint& foot, float dirX, float dirY);
/// Radius of the foam at the impact and of the mist along the face of an obstacle, world pixels: half the width of its
/// foot, at most reachPx (water_surf_stone_reach_px). A stone at the shore is never narrower than that, a small border
/// stone in the water gets short patches at its foot instead of the long ones of a rock
float getSprayFootPx(const waterSurface::Footprint& foot, float reachPx);
/// Where the waves break at an obstacle in the water and throw spray (graphicsMod::SurfaceObstacle, here as drawn):
/// the spray only knows this, not what the obstacle is. The stones at the shore are the first source
struct Source
{
    float x, y;    ///< world position of its centre
    unsigned seed; ///< fixed to the world (the node of a stone)
    /// direction to the sea in world pixels (x right, y down, any length; 0, 0 if unknown: against the run of the
    /// swell, waterSurface::getWaveDirection), where the waves come from: the spray starts at the edge of the foot on
    /// that side and is thrown back to the sea, never towards the land behind it
    float seaX = 0.f, seaY = 0.f;
    /// how exposed it is to the waves (getExposure): the spray is smaller at calm water (getSpraySize)
    float exposure = 1.f;
    /// its ground (getFoot for a stone), all 0: a foot of water_surf_stone_reach_px
    waterSurface::Footprint foot = {};
    /// how hard the waves break at it, 0 to 1 (graphicsMod::SurfaceObstacle::strength)
    float strength = 1.f;
};
void addObstacle(const Source& source);

/// Number of obstacles of the frame
unsigned getNumObstacles();

/// worldLook::DrawScope::finish: draws the spray of the stones collected in this frame into the bound framebuffer of
/// width x height pixels. Does nothing if switched off, without stones or unavailable.
void apply(const cloudShadow::View& view, unsigned width, unsigned height);

} // namespace graphicsMod::stoneSpray
