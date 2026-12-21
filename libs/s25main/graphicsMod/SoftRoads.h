// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace graphicsMod::frame {
struct FrameContext;
}

/// Soft roads of the graphics mod: instead of straight texture strips from node to node, roads are drawn by a GLSL
/// shader as a soft band along their route, with irregular soft edges and a procedural material (packed earth with
/// wheel ruts and pebbles, gravel for donkey roads, flagstones on mountains, dusty in the wasteland). The colors come
/// from the original road texture of the landscape and road type, so the roads keep their colors and stay readable.
///
/// Where exactly two road pieces meet at a node that is not fixed (no flag there), the bend is rounded like the
/// waterways (graphicsMod/RoundedPath): an arc tangent to both pieces, its distance from the node limited to a few
/// pixels (getMaxDeviation), because carriers walk straight from node to node. Fixed nodes (flags, junctions, ends)
/// keep the road on the node with a round cap. Everything depends only on the world position (noise and cells fixed to
/// the world, wrapping with the map), so the roads do not move or flicker while scrolling. No animation.
///
/// Display only: nothing in game state, savegames, replays or network changes. Like water, terrain, lava and the ground
/// decoration it belongs to the world look and is shown only while the world look is shown (shader key, --shaders) and
/// its own switch (roads in the graphics mod settings) is on. Without it, when the driver lacks shaders, in the mask
/// pass of the capture mode or when built without the CMake option RTTR_SOFT_ROADS, the original roads are drawn.
///
/// Game independent: the caller gives the road pieces (node positions in world pixels, shading at both ends, a group
/// with the look of the piece) and the fixed nodes.
namespace graphicsMod::softRoads {

using Vec2 = std::array<float, 2>;

/// Switch of the graphics mod (setting "roads"), default on
void setEnabled(bool enabled);
bool isEnabled();
/// Rounding of the bends (setting "roads_round"): 0 none, 1 default, 2 stronger
constexpr unsigned DEFAULT_ROUND = 1;
constexpr unsigned MAX_ROUND = 2;
void setRound(unsigned round);
unsigned getRound();
/// Largest distance of the rounded road from the node of a bend in world pixels (= screen pixels at zoom 1) for a
/// rounding stage, 0 without rounding
float getMaxDeviation(unsigned round);
/// Strength of the details of the material (setting "roads_detail"): 0 subtle, 1 default, 2 strong
constexpr unsigned DEFAULT_DETAIL = 1;
constexpr unsigned MAX_DETAIL = 2;
void setDetail(unsigned detail);
unsigned getDetail();
float getDetailFactor(unsigned detail);
/// How worn and overgrown the roads look (setting "roads_wild"): 0 clean, 1 slightly, 2 medium, 3 strongly (default;
/// the medium stage still looks too orderly), 4 very strongly (for comparisons, not shown to players): the band
/// wanders to both sides and changes its width, the edge frays more and dips into sharper, still soft indentations,
/// grass grows into it, stones at the edge are gone, more of them missing, moss in the joints
constexpr unsigned DEFAULT_WILD = 3;
constexpr unsigned MAX_WILD = 4;
void setWild(unsigned wild);
unsigned getWild();
float getWildFactor(unsigned wild);
/// Sparse structural holes in the middle of the road where the ground shows through (setting "roads_holes"),
/// independent of the wild stage so the same wild stage can be compared with and without them. World-fixed,
/// soft round shapes (no pixel noise), never closer to a fixed node (flag, junction) than about two road widths, so
/// the road stays readable as one continuous connection. Needs a wild stage above 0 (getWildFactor(wild) > 0).
constexpr bool DEFAULT_HOLES = true;
void setHoles(bool holes);
bool getHoles();
/// True if built with RTTR_SOFT_ROADS
bool isAvailable();
/// True if the soft roads are drawn now: available, switched on, the world look applies, not in the mask pass and the
/// shader did not fail so far
bool isShown(const graphicsMod::frame::FrameContext& context);

/// Material of a road type
enum class Style
{
    Earth,  ///< normal road: packed earth, wheel ruts, a few pebbles
    Gravel, ///< donkey road: fine gravel
    Stone   ///< road on a mountain: flagstones
};
/// Landscape: grass fringe on the greenland, dusty and dry in the wasteland, cold in the winter world
enum class Landscape
{
    Greenland,
    Wasteland,
    Winter
};
/// Colors of the original road texture: mean of the darkest and the lightest third and of all opaque pixels
struct Palette
{
    std::array<float, 3> dark = {{0.f, 0.f, 0.f}};
    std::array<float, 3> mid = {{0.f, 0.f, 0.f}};
    std::array<float, 3> light = {{0.f, 0.f, 0.f}};
};
/// Palette from RGBA pixels (8 bit), pixels with alpha 0 are left out. All black without opaque pixels.
Palette makePalette(const std::vector<std::array<uint8_t, 4>>& pixels);

/// Half the width of the road in world pixels (the original strip is 6 to 8.5 pixels wide)
constexpr float HALF_WIDTH = 3.9f;

/// A piece of road between two neighbouring nodes
struct Segment
{
    Vec2 from, to;        ///< node positions in world pixels
    float shade1, shade2; ///< vertex colors of the terrain at both ends (shading, fog of war)
    unsigned group;       ///< look of the piece (index into the groups given to draw)
};

/// Corner of the quad drawn for a piece (GL_QUADS, 4 per piece), interleaved client arrays: position in world pixels,
/// vertex color (shade), unit 0: both nodes, units 1 and 2: the ends (arc center, radius, mode), unit 3: the normals
/// splitting the pixels at both ends between this piece and the next one
struct Vertex
{
    float x, y;
    float r, g, b;
    std::array<float, 4> nodes;
    std::array<float, 4> end0;
    std::array<float, 4> end1;
    std::array<float, 4> split;
};
/// Mode of an end (w of end0/end1)
constexpr float END_CAP = 0.f;   ///< fixed node or end: round cap, the pixels are not split
constexpr float END_SPLIT = 1.f; ///< continues without rounding: split along the bisector, round join
constexpr float END_ARC = 2.f;   ///< continues with a rounded bend: arc (center xy, radius z), split along the bisector

/// What buildQuads did (status display and measurement)
struct Stats
{
    unsigned segments = 0;
    unsigned bends = 0;       ///< nodes where two pieces continue (not fixed)
    unsigned rounded = 0;     ///< of these rounded
    float maxDeviation = 0.f; ///< largest distance of a rounded road from its node (world pixels)
};

/// Quads of the pieces and what building them did
struct Quads
{
    std::vector<Vertex> vertices;
    Stats stats;
};

/// Quads of the pieces in the order given. fixedNodes: positions of nodes where the road stays on the node (flags),
/// compared exactly. maxDeviation: limit of the rounding (0: none). halfExtent: how far the quads reach to both sides
/// of the route (at least the half width plus the edge).
Quads buildQuads(const std::vector<Segment>& segments, const std::vector<Vec2>& fixedNodes, float maxDeviation,
                 float halfExtent);

/// Look of a group of pieces
struct Group
{
    Style style = Style::Earth;
    Landscape landscape = Landscape::Greenland;
    Palette palette;
};

/// Draw the roads (needs the vertex, texture coordinate and color arrays enabled, blending on; changes their pointers,
/// the alpha of the target stays). Pieces are drawn by group; groups[segment.group] must exist. periodPx: size of the
/// map in world pixels (it wraps around), shadeScale: factor of the vertex colors as in the fixed function path
/// (GL_RGB_SCALE).
void draw(const graphicsMod::frame::FrameContext& context, const std::vector<Segment>& segments,
          const std::vector<Vec2>& fixedNodes, const std::vector<Group>& groups, const std::array<float, 2>& periodPx,
          float shadeScale);

/// GLSL sources (GLSL 1.20) as the program compiles them, exposed for tests. The fragment shader includes the functions
/// of worldNoise::getGlsl().
const char* getVertexShader();
const char* getFragmentShader();

/// State for status displays
struct Info
{
    bool available = false;
    bool enabled = false;
    unsigned round = DEFAULT_ROUND;
    unsigned detail = DEFAULT_DETAIL;
    unsigned wild = DEFAULT_WILD;
    bool holes = DEFAULT_HOLES;
    /// The shader could not be set up with this driver (the original roads are drawn), see error
    bool failed = false;
    std::string error;
    /// Last frame drawn
    Stats stats;
    double cpuMs = 0.;
};
Info getInfo();

} // namespace graphicsMod::softRoads
