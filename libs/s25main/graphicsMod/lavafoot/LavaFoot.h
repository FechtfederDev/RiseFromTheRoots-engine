// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/frame/SpriteDraw.h"
#include "gameTypes/MapCoordinates.h"
#include <glad/glad.h>

class GameWorldBase;

/// Rocks standing in lava (graphics mod, setting "lava_foot"): granite, static and environment objects on a node
/// surrounded by lava stand in the melt instead of on it. Their rock is darker and warmer like the crust of the lava,
/// the glow of the lava lights it softly from below, its lowest pixels glimmer, and a narrow, irregular ring of melt
/// lies on the ground around its foot. The same sprite on sand or at the shore stays as it is.
///
/// The sprite of such an object is drawn with a GLSL program instead of the batch (spriteHook::collect): the program
/// reads the alpha of the sprite for the height of a pixel above the lower edge of the body in its column and for the
/// ring, which it draws on a quad a little wider and lower than the sprite. All distances are world pixels.
///
/// Display only: no game state; nothing while the setting is 0, without GLSL, or if the program fails (then the
/// sprite is drawn as before).
namespace graphicsMod::lavaFoot {

/// Setting "lava_foot": the effect on (1) or off (0)
constexpr const char* SETTING_KEY = "lava_foot";
/// Setting "lava_foot_ring": strength of the ring in percent
constexpr const char* RING_KEY = "lava_foot_ring";
constexpr unsigned MAX_PERCENT = 100;
/// Strength of the ring, read by its key: 0 while the effect is off or without the settings
unsigned getRingPercent();

/// Strength of the effect on a node with this many of its six triangles of lava: 0 at the shore with two or fewer, 1
/// with five or six
float getStrength(unsigned numLavaTriangles);
/// The same for node pt of the world
float getStrength(const GameWorldBase& world, MapPoint pt);
/// The mean of that over node pt and all nodes up to 2 steps away: groups of rocks at the edge of an island pass
/// into each other without steps from one node to the next
float getSmoothStrength(const GameWorldBase& world, MapPoint pt);

/// A sprite quad, axis aligned: its corners and the texture coordinates there (u0 at x0, v0 at y0)
struct Quad
{
    float x0 = 0.f, y0 = 0.f, x1 = 0.f, y1 = 0.f;
    float u0 = 0.f, v0 = 0.f, u1 = 0.f, v1 = 0.f;
};
/// The quad of the 4 vertices of a sprite (x0 < x1, y0 < y1 on the screen); empty if it has no area
Quad getQuad(const frame::SpriteArrays& arrays);
/// The quad widened by margin world pixels to the left, the right and below, its texture coordinates extrapolated
Quad extend(const Quad& quad, float margin);
/// World pixels the ring reaches beyond the body (the margin of the quad drawn)
float getRingReach();

/// GameWorldView::drawObject (objectHook::NodeScope): while an instance exists, the sprites drawn belong to a natural
/// object on node pt. Does nothing while the setting is 0 or the node is not in the lava.
class NodeScope
{
public:
    NodeScope(const GameWorldBase& world, MapPoint pt);
    ~NodeScope();
    NodeScope(const NodeScope&) = delete;
    NodeScope& operator=(const NodeScope&) = delete;

private:
    const GameWorldBase* prevWorld_;
    MapPoint prevPt_;
    bool prevIsKnown_;
    float prevStrength_;
};

/// True if the sprite drawn now stands in lava (inside a NodeScope on lava, switched on, not failed)
bool isInLava();
/// spriteHook::collect: draws the body of a sprite in lava with texture (4 vertices from arrays, texels with an alpha
/// at or below minAlpha left out) right away. The batch must be drawn before. False if the program is not available:
/// then nothing is drawn.
bool draw(unsigned texture, GLsizei numVertices, const frame::SpriteArrays& arrays, GLfloat minAlpha);

} // namespace graphicsMod::lavaFoot
