// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "gameTypes/MapCoordinates.h"
#include <cstdint>
#include <vector>

namespace graphicsMod::frame {
struct FrameContext;
}

class GameWorldViewer;

/// Fish under the water surface (graphics mod, prototype): dark, soft silhouettes that show the fish of the
/// nodes the fishers can reach.
///
/// Shore: a water node with fish (MapNode::resources, ResourceType::Fish) next to land that can be walked on. Few of
/// them show a small group (mostly 1 or 2 fish) at a time, the more likely the more fish the node has, never one
/// without fish. A group may swim to a neighbouring node and back, but only if that node has fish too (checked every
/// frame, so it keeps off a node as soon as it is empty). Open water (no node around that is not water): now and then
/// a larger fish, only for the mood, whatever the resource. Only on nodes the player sees (the fog of war hides the
/// fish of the others). The fish swim in loops around their node and turn now and then; their shape is shifted a bit
/// by the waves above them (refraction). They darken the water drawn so far (a copy of it, so foam and glints stay
/// bright), after the water layer of the coast and under the edges, the roads, the swash, the objects, the figures and
/// the ships.
///
/// Display only: the fish only read the resource and the visibility, they never use the random numbers of the game
/// (a hash per node and slot of time, see getNodeFish) and change nothing in game state, savegames, replays or
/// network. Drawn only while the new water is shown (waterSurface::isShown: with the world look, not in the mask
/// pass) and the switch (setting "water_fish") is on. Without it, nothing changes.
namespace graphicsMod::waterFish {

/// Setting "water_fish": 0 off (default), 1 on (prototype), 2 as 1 with more, larger open water fish plus now
/// and then a whale and, very rarely, a sea monster to be guessed at (prototype)
constexpr unsigned MAX_LEVEL = 2;
void setLevel(unsigned level);
unsigned getLevel();

/// Kind of a water node for the fish
enum class Water : uint8_t
{
    /// No fish (land, water next to land without fish, water next to land that cannot be walked on)
    None,
    /// Water next to land that can be walked on (the fishers reach it): fish only if the node has fish
    Shore,
    /// Water with only water around it: larger fish now and then, whatever the resource
    Open,
    /// Open water with water several nodes around it (level 2: a whale or a sea monster may pass)
    Deep
};

/// Squeeze of the vertical axis of the ground in the iso view (rows TR_H apart, an equilateral grid would have them
/// TR_W * sqrt(3) / 2 apart)
constexpr float ISO = 0.57735f;
/// Length of a fish (world pixels) at the shore and in the open water
constexpr float SHORE_LENGTH = 10.f;
constexpr float OPEN_LENGTH = 19.f;
/// Share of the slots of time in which a shore node shows a group, per fish of the node (4 fish: 4 times as often)
constexpr float SHORE_CHANCE_PER_FISH = 0.035f;
/// Share of the slots in which an open water node shows a large fish
constexpr float OPEN_CHANCE = 0.004f;
/// Length of a slot of time (seconds) at the shore and in the open water, time to fade in and out at its ends
constexpr float SHORE_SLOT = 18.f;
constexpr float OPEN_SLOT = 28.f;
constexpr float FADE = 2.5f;
/// Opacity of the silhouettes (the open water fish swim deeper)
constexpr float SHORE_OPACITY = 0.55f;
constexpr float OPEN_OPACITY = 0.7f;
/// Level 2: open water fish 50 % more often, larger and darker; whales and sea monsters
constexpr float OPEN_CHANCE_2 = 0.006f;
constexpr float OPEN_LENGTH_2 = 25.f;
constexpr float OPEN_OPACITY_2 = 0.82f;
/// Nodes of open water around a node (in the grid) for a whale or a monster
constexpr int DEEP_RADIUS = 3;
/// Share of the slots of a deep node with a whale (about one in thirty of the events of the open water fish), a fifth
/// of them is a monster instead
constexpr float WHALE_CHANCE = 0.0004f;
constexpr float MONSTER_SHARE = 0.2f;
constexpr float WHALE_SLOT = 50.f;
constexpr float WHALE_LENGTH = 72.f;
constexpr float MONSTER_LENGTH = 120.f;
/// Kind of a fish to draw
enum class Shape : uint8_t
{
    Fish,
    Whale,
    Monster
};

/// One fish to draw: position (world pixels, as the vertices of the terrain), heading on the ground (radians, 0 east,
/// pi/2 south), length (world pixels), opacity 0..1, phase of the beat of the tail 0..1, softness of the outline
struct Fish
{
    PointF pos;
    float heading = 0.f;
    float length = 0.f;
    float opacity = 0.f;
    float phase = 0.f;
    float softness = 0.f;
    Shape shape = Shape::Fish;
    /// 0..1: breaks the surface (ripple of the fin or the back, level 2)
    float surface = 0.f;
};

/// Hash of a node and a number (e.g. the slot of time), 0..2^32-1
uint32_t hashNode(MapPoint pt, uint32_t salt);
/// The fish of one node at this time (seconds of graphicsMod::gameTime) appended to out. home is the position of the
/// node, neighbour that of a neighbouring node with fish the group may swim to (nullptr: none; only used at the
/// shore). amount is the fish of the node (only the shore reads it: 0 never shows a fish).
void getNodeFish(std::vector<Fish>& out, Water kind, unsigned amount, MapPoint pt, const PointF& home,
                 const PointF* neighbour, double seconds, unsigned level = 1);

/// TerrainHook::beginFrame: true if this frame draws the fish (switched on, the new water shown, waterSurface::isShown:
/// the look is shown and this is not the mask pass); the fish of the last frame are dropped
bool beginFrame(const frame::FrameContext& context);
/// TerrainHook::addNode: a visible node of the view at pos (world pixels, as the vertices of the terrain, including
/// the offset it is drawn with)
void addNode(const GameWorldViewer& viewer, MapPoint pt, const PointF& pos);
/// TerrainHook::drawOverlays: draws the fish collected in this frame (alpha blending on, matrices of the terrain)
void draw();
/// Fish drawn in the last frame (control channel)
unsigned getNumDrawn();
/// Visible water nodes of the last frame drawn with the fish (control channel): at the shore with and without fish,
/// open water
struct NodeCounts
{
    unsigned shore = 0, shoreEmpty = 0, open = 0;
};
NodeCounts getNodeCounts();
/// Last error (empty: none); after an error the switch stays without effect
const char* getError();

} // namespace graphicsMod::waterFish
