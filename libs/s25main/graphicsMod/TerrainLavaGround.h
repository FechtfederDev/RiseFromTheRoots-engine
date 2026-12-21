// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <cstdint>
#include <vector>

/// Look of the cobble ground around the lava of the wasteland for the terrain surface shader of the graphics mod: the
/// ground keeps the structure of its texture but looks richer and darker, so the transitions to the lava are more
/// believable.
///
/// The ground is the terrain "alpine pasture" of the wasteland (S2 terrain 0x12, dark green cobbles, buildable): the
/// same cobbles as the lava with many stones that surrounds the lava. Display only, three parts, all keeping the
/// structure of the original texture (brightness only, no new texture):
///  - tone: darker, by a factor on the color
///  - material: local contrast around the mean of the texel and its neighbours (the cobbles and the dark joints stand
///    out more) and a relief lit from the side of the light of the look (the brightness of the texture as a height)
///  - scorch: towards the lava (distance in nodes to the nearest lava triangle, REACH_NODES) the ground becomes darker
///    and warmer, so it flows into the lava with stones and the rim of the lava (their stones get the same tone,
///    getStoneTone), instead of a bright ground against a dark rim
///
/// Game independent: the caller says which terrain is this ground and which nodes touch lava. Own switch
/// "terrain_lava_ground" in the graphics mod settings, level 0 is the look as before (bit identical).
namespace graphicsMod::terrainLavaGround {

/// Setting "terrain_lava_ground": 0 as before, 1 mild, 2 medium, 3 strong
constexpr unsigned DEFAULT_LEVEL = 0;
constexpr unsigned MAX_LEVEL = 3;
void setLevel(unsigned level);
unsigned getLevel();
/// True if the look is drawn (level > 0; the terrain surface itself decides if it is shown)
bool isOn();

/// Parameters of a level, exposed for tests and the benchmark
struct Params
{
    float darken;   ///< factor on the color of the ground (1: as before)
    float contrast; ///< extra deviation of the brightness from the local mean (0: none)
    float relief;   ///< weight of the lit and shaded flanks of the cobbles (brightness of the texture as a height)
    float scorch;   ///< factor on the color at the lava (reached over REACH_NODES, with the warm tint SCORCH_TINT)
};
Params getParams(unsigned level);
/// Warm tint of the scorched ground (relative to the red channel, like the sear of the rim of the lava)
constexpr std::array<float, 3> SCORCH_TINT = {{1.f, 0.9f, 0.8f}};
/// Distance from the lava in nodes over which the ground is scorched (0 at this distance, full at the lava)
constexpr float REACH_NODES = 3.f;

/// The map as the shaders read it: ground x = node x * frame::NODE_DX, ground y = node row * NODE_DY * GROUND_Y_SCALE
constexpr float NODE_DY = 28.f;

/// Tone of the cobbles of the lava with stones (same as the ground at the lava: darker and scorched), 1 at level 0
std::array<float, 3> getStoneTone(unsigned level);

/// True for the terrain this look applies to: the alpine pasture of the wasteland (not winter)
bool isGroundTerrain(bool winter, unsigned landscapeS2Id, uint8_t s2Id);

/// Closeness to the lava per node (0 far, 255 at a node that touches a lava triangle): lavaNode per node of the map
/// (width x height, rows of width nodes, odd rows shifted half a node to the right, the map wraps around), by the
/// steps over the 6 neighbours: 1 - steps / reachNodes (the closeness reaches 0 at reachNodes steps)
std::vector<uint8_t> makeNearField(unsigned width, unsigned height, const std::vector<bool>& lavaNode,
                                   float reachNodes = REACH_NODES);
/// Field of the map drawn now (uploaded on first use after a change; empty: no lava, the ground is not scorched)
void setNearField(unsigned width, unsigned height, std::vector<uint8_t> field);

/// GLSL 1.20 (footprint: size of a screen pixel in world pixels): uniforms and vec3 terrainLavaGround(sampler2D tex,
/// vec3 texColor, vec2 uv, vec2 ground, float footprint), the color of the ground before the shading; placed in the
/// fragment shader of the terrain surface before main
const char* getGlsl();

/// Texture unit of the field of the closeness to the lava while the ground is drawn
constexpr unsigned NEAR_UNIT = 4;

/// For terrainSurface::DrawScope: sets the uniforms of the look in the current program (locations by name) and binds
/// the field. Returns false (uniform uLavaGround = 0) if off or not this ground. textureExtent: largest texture
/// coordinates of the terrain in the texture bound on unit 0 (its region in it, as terrainDetail::apply); {0, 0} for
/// the edge textures of the ground: only the tone and the scorch, no contrast and relief
bool apply(unsigned program, bool ground, const std::array<float, 2>& textureExtent);

} // namespace graphicsMod::terrainLavaGround
