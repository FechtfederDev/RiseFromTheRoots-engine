// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "RTTR_Assert.h"
#include "graphicsMod/core/TriangleBorder.h"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace graphicsMod::frame {
struct FrameContext;
}

/// Lava surface of the graphics mod: lava terrain is drawn with a GLSL shader instead of the palette-animated
/// texture: slowly flowing molten rock under a dark crust of plates with glowing cracks, fixed to the world and
/// animated by the game time, with a charred, glowing seam where it meets the land. Lava with stones (terrains whose
/// texture shows stones in the lava) keeps the stones of its texture and lets the lava flow around them.
///
/// Display only: nothing in game state, savegames, replays or network changes. Like the water it belongs to the world
/// look and is shown only while the world look is shown (the shader key switches both, FrameContext::isLookActive), and
/// while its own switch (lava in the graphics mod settings) is on. Without it, when the OpenGL driver lacks shaders or
/// when built without the CMake option RTTR_LAVA_SHADER, lava is drawn as before.
///
/// Game independent: the terrain renderer provides the triangles (2 per map node as in TerrainRenderer) and which of
/// them are lava, and binds its own vertex arrays. The shader reads the vertex position (world pixels), the vertex
/// color (shading, fog of war), the texture on unit 0 (stones) and the attributes of LavaField on units 1 and 2. It
/// binds small textures of its own: the random values of the plates of the crust (unit 3, one texel per plate), a
/// table of random values (unit 4) and, for the basalt look, the detail of the rock (unit 5).
namespace graphicsMod::lavaSurface {

/// Switch of the graphics mod (setting "lava"), default on
void setEnabled(bool enabled);
bool isEnabled();
/// Style (setting "lava_style"): 0 calm (more crust, dimmer, slower), 1 default, 2 hot (less crust, brighter, faster)
constexpr unsigned DEFAULT_STYLE = 1;
constexpr unsigned MAX_STYLE = 2;
void setStyle(unsigned style);
unsigned getStyle();
/// Brightness stage (setting "lava_bright"; without it the lava looks darker than the ground):
/// 0 as before, 1 brighter, 2 brighter still (the crust and the ash more than the glow)
constexpr unsigned DEFAULT_BRIGHT = 0;
constexpr unsigned MAX_BRIGHT = 2;
void setBright(unsigned bright);
unsigned getBright();
/// Factors of a brightness stage: rock (crust, ash), glow
std::array<float, 2> getBrightFactors(unsigned bright);
/// Rim of the lava (setting "lava_rim"): 0 charred crust and ash of its own (it looks alien next to the ground
/// textures); 1 the soft border made from the neighbouring ground (its texture on the land, its mean color inside the
/// lava triangles), scorched towards the lava (darker and warmer), larger breaks and fine noise at the molten edge, the
/// scorched band and the lip wander with noise in the world over the border (the same on the ground and in the lava), a
/// wider band of cooled rock, a soft glowing lip with gaps.
constexpr unsigned DEFAULT_RIM = 1;
constexpr unsigned MAX_RIM = 1;
constexpr unsigned RIM_SOFT = 1;
/// Factor on the breaks of the rim with the soft border
constexpr float RIM_SOFT_BREAK_SCALE = 1.25f;
/// Factor on the breaks of the rim of the current stage
float getRimBreakScale();
void setRim(unsigned rim);
unsigned getRim();
/// Look of the lava (setting "lava_look"): 0 smooth plates; 1 basalt: a rough crust of rock (fine relief, small
/// cracks, torn edges of the plates), glowing cracks with a gradient of temperature that bleeds into the crust, and a
/// molten surface with skins drifting on it; 2 and 3 basalt, and the stones of lava with stones in the tone of the
/// cobbles of the ground: 2 melt with skins drifting on it between the stones (no plates of the crust), 3 the crust of
/// the plain lava going on between the stones in the same pattern, a little warmer, closing towards the ground. Each
/// look is its own program. Without the switch the basalt look.
constexpr unsigned MAX_LOOK = 3;
constexpr unsigned LOOK_BASALT = 1;
constexpr unsigned LOOK_STONES_MELT = 2;
constexpr unsigned LOOK_STONES_CRUST = 3;
unsigned getLook();
/// True if built with RTTR_LAVA_SHADER
bool isAvailable();
/// True if lava drawn now uses the shader: available, switched on, the world look applies and the shader did not fail
/// so far (never in the mask pass of the capture mode, which keeps the logical terrain)
bool isShown(const graphicsMod::frame::FrameContext& context);

/// Kind of a triangle for the lava field
enum class Kind : uint8_t
{
    Ground, ///< not lava, gets the charred seam next to lava
    Other,  ///< not lava and no seam (water)
    Lava,   ///< molten lava
    Stones  ///< lava with stones: the stones of the texture stay, the lava flows around them
};

/// Directions from a node as for triangleBorder::getRays: east, south east, south west, west, north west, north east
/// (60 degrees apart, y down)
constexpr unsigned NUM_NODE_DIRECTIONS = triangleBorder::NUM_NODE_DIRECTIONS;
/// Signed distance of a point of a triangle to the border of the lava in node spacings (positive in lava), as the
/// shader computes it (triangleBorder::getSignedDistance, rays per corner from triangleBorder::getRays of the lava
/// triangles). Corners on the border keep ground within NODE_KEEP_RADIUS (figures stand on the nodes).
float getBorderSignedDistance(bool secondTriangle, bool lava, const std::array<unsigned, 3>& rays,
                              const std::array<float, 3>& bary);

/// Edge of the lava (not bound to the triangle edges, but the logical border does not move): the
/// molten lava starts RIM_BIAS plus the breaks inside the lava triangles, so everything logically ground shows as
/// ground; between the border and the molten lava lies a rim of cooled, charred rock glowing towards the lava. The rim
/// breaks into angular pieces on several scales (cells fixed to the world with a random offset and tilt each, as the
/// edge of ice of the water surface), the nodes on the border keep ground around them. All in node spacings.
constexpr float RIM_BIAS = 0.03f;
constexpr float NODE_KEEP_RADIUS = 0.1f;
/// Scales of the breaks: cell size in ground pixels, largest offset of the edge
struct RimBreak
{
    float cellPx;
    float amp;
};
constexpr unsigned NUM_RIM_BREAKS = 3;
// BEGIN LAVA RIM BREAKS (parsed by external benchmarks)
constexpr std::array<RimBreak, NUM_RIM_BREAKS> RIM_BREAKS = {{{34.f, 0.06f}, {14.f, 0.035f}, {6.f, 0.015f}}};
// END LAVA RIM BREAKS
/// Farthest the molten lava starts off the logical border into the lava, in node spacings (bias plus all breaks)
float getRimReach();
/// Width of the charred ground outside the lava (seam, drawn on the land next to the lava), in node spacings; the glow
/// on the ground fades over about the same width
constexpr float SEAM_NODES = 0.45f;

/// Distance, flow and border of the lava per map node, as vertex attributes for the shader. Map nodes are laid out as
/// in RttR: rows of width nodes, odd rows shifted half a node to the right.
class LavaField
{
public:
    /// Depth into the lava counted up to this many nodes (the middle of a lake is hotter than its rim)
    static constexpr unsigned MAX_DEPTH = 6;
    /// Rounds of smoothing the depth over the neighbours
    static constexpr unsigned SMOOTHING = 4;
    /// Floats per vertex of getVertexAttributes: unit 1 (depth, flow x, flow y, share of lava), unit 2 (packed rays of
    /// the three corners, cell, corner, share of stones), unit 3 (color of the ground next to the node r, g, b; 1 if
    /// known, else 0)
    static constexpr unsigned VERTEX_FLOATS = 12;
    /// Rounds the color of the ground is carried into the lava from the nodes at its border
    static constexpr unsigned GROUND_ROUNDS = MAX_DEPTH + 2;

    /// kind per triangle, size 2 * width * height. groundColor: mean color of the texture per triangle (used for the
    /// ground triangles, the rim of the lava is made from it; negative: not known), empty or of the size of kind
    void build(unsigned width, unsigned height, const std::vector<Kind>& kind,
               const std::vector<std::array<float, 3>>& groundColor = {});
    /// True if there is no lava on the map (nothing to draw)
    bool empty() const { return !hasLava_; }
    unsigned getWidth() const { return width_; }
    unsigned getHeight() const { return height_; }
    /// Smoothed depth of a node into the lava in nodes: 0 at nodes touching ground, at most MAX_DEPTH
    float getDepth(unsigned x, unsigned y) const { return depth_[index(x, y)]; }
    /// Direction the lava flows at a node on the ground plane (x, y * frame::GROUND_Y_SCALE), length up to 1: along the
    /// rim (the depth gradient turned by 90 degrees), so the lava circles in lakes and runs along streams
    std::array<float, 2> getFlow(unsigned x, unsigned y) const
    {
        return {{flow_[index(x, y) * 2], flow_[index(x, y) * 2 + 1]}};
    }
    /// Border edges at a node (triangleBorder::getRays)
    unsigned getRays(unsigned x, unsigned y) const { return rays_[index(x, y)]; }
    /// Border edges at a node towards plain lava only (the seam is drawn there; lava with stones meets the ground as in
    /// the original, with the edges of the terrain)
    unsigned getPlainRays(unsigned x, unsigned y) const { return plainRays_[index(x, y)]; }
    /// Share of lava and of lava with stones among the triangles around a node
    float getLavaShare(unsigned x, unsigned y) const { return lavaShare_[index(x, y)]; }
    float getStoneShare(unsigned x, unsigned y) const { return stoneShare_[index(x, y)]; }
    /// Color of the ground at a node: mean of the ground triangles around it, inside the lava carried in from the
    /// nearest nodes at its border; r, g, b and 1 if known, else all 0
    std::array<float, 4> getGroundColor(unsigned x, unsigned y) const
    {
        const float* c = &groundColor_[index(x, y) * 4];
        return {{c[0], c[1], c[2], c[3]}};
    }
    /// Attributes per vertex of the triangles of the nodes (3 vertices per triangle, 2 triangles per node, in the
    /// order of the vertex arrays of TerrainRenderer), VERTEX_FLOATS each; empty without lava
    const std::vector<float>& getVertexAttributes() const { return attributes_; }
    /// True if triangle t is not lava but touches the border of plain lava (the charred seam is drawn on it)
    bool isSeamTriangle(unsigned triangle) const { return !seam_.empty() && seam_[triangle]; }

private:
    /// Index of node (x, y) in the arrays per node
    unsigned index(unsigned x, unsigned y) const
    {
        RTTR_Assert(x < width_ && y < height_);
        return y * width_ + x;
    }

    unsigned width_ = 0, height_ = 0;
    bool hasLava_ = false;
    std::vector<float> depth_;
    std::vector<float> flow_;
    std::vector<uint8_t> rays_;
    std::vector<uint8_t> plainRays_;
    std::vector<float> lavaShare_;
    std::vector<float> stoneShare_;
    std::vector<float> groundColor_;
    std::vector<float> attributes_;
    std::vector<bool> seam_;
};

/// Landscape of a lava terrain: each has its own profile (the caller decides by the landscape data of the game)
enum class Landscape
{
    Greenland,
    Winter,
    Wasteland
};
/// Look of the lava of a landscape: wasteland threatening (thick dark crust, deep red, slow and
/// viscous, a strong slow pulse), greenland friendlier (warmer and brighter, more molten and orange, less crust),
/// winter in between. One shader, only these values differ.
struct LavaProfile
{
    float crust;  ///< how much of the surface is crust (0 molten, 1 all crust with thin cracks)
    float heat;   ///< temperature of the molten lava (0 dark red, 1 yellow white)
    float glow;   ///< strength of the glow of the molten lava and of the seam on the ground
    float pulse;  ///< strength of the slow pulse of the glow
    double speed; ///< speed of the flow (and of the pulse)
};
// BEGIN LAVA PROFILES (parsed by external benchmarks)
constexpr LavaProfile PROFILE_GREENLAND = {0.12f, 0.74f, 1.1f, 0.12f, 1.0};
constexpr LavaProfile PROFILE_WINTER = {0.42f, 0.56f, 1.0f, 0.15f, 0.9};
constexpr LavaProfile PROFILE_WASTELAND = {0.62f, 0.36f, 0.95f, 0.3f, 0.7};
// END LAVA PROFILES
const LavaProfile& getProfile(Landscape landscape);
/// Rim and seam of a landscape (in the greenland a black rim would not fit the light mountains, a hard edge would
/// let the tiles show): color of the charred ground and rock, how the seam fades (exponent of its
/// coverage, 1 soft, 0.5 dark far out), how far the edge of the molten lava wanders into the lava (nodes, still noise,
/// hides the straight edges of the triangles; never out of the lava), how much redder and freer of crust the lava is
/// far from its rim (0..1, like the deep water) and a factor of the width of the seam. The rim from the ground
/// (lava_rim 1, 2) uses sear instead of ash: the factor of the color of the ground where it is scorched most, at the
/// border (darker and warmer: less blue than red), and lip, the width of the glowing lip at the molten lava in nodes.
struct RimLook
{
    std::array<float, 3> ash;
    float fade;
    float wander;
    float farFade;
    float seamWidth;
    std::array<float, 3> sear;
    float lip;
};
// BEGIN LAVA RIM LOOKS (parsed by external benchmarks)
// (the lip is wide enough to span a few screen pixels at usual zoom levels; narrower it reads as a hard bright fringe
// instead of a soft glow, see LavaSurface.cpp insideAA)
constexpr RimLook RIM_GREENLAND = {{{0.27f, 0.245f, 0.215f}}, 1.0f, 0.16f, 1.0f, 1.3f, {{0.80f, 0.71f, 0.60f}}, 0.12f};
constexpr RimLook RIM_WINTER = {{{0.19f, 0.175f, 0.16f}}, 0.75f, 0.17f, 1.0f, 1.15f, {{0.78f, 0.71f, 0.64f}}, 0.12f};
constexpr RimLook RIM_WASTELAND = {{{0.105f, 0.088f, 0.075f}}, 0.5f, 0.12f, 1.0f, 1.0f, {{0.78f, 0.68f, 0.58f}}, 0.11f};
// END LAVA RIM LOOKS
const RimLook& getRimLook(Landscape landscape);
/// Factors of a style on top of the profile (lava_style): crust, glow, speed
struct StyleFactors
{
    float crust;
    float glow;
    double speed;
};
StyleFactors getStyleFactors(unsigned style);
/// Flow: the lava moves FLOW_PX ground pixels per second at full flow and profile speed 1; a flow map with two phases
/// of FLOW_CYCLE_S seconds each keeps the crust from stretching
constexpr float FLOW_PX = 5.f;
constexpr double FLOW_CYCLE_S = 12.;
/// Slow pulse of the glow, seconds per cycle at profile speed 1 (its phase varies across the lava)
constexpr double PULSE_PERIOD_S = 7.;
/// Phase in [0, 1) of a cycle of the given length at the given time, with double precision
float getPhase(double seconds, double period);

/// Mean color of the opaque texels of a texture (read once from the GPU and cached), nullopt without texture
std::optional<std::array<float, 3>> getTextureMeanColor(unsigned texture);

/// Random offset (x, y in 0..1) and value of a cell of the plates of the crust (cells wrapped to the map), as the
/// texture of the cells holds them
std::array<float, 3> getCellRandom(unsigned x, unsigned y);

/// Time of the lava animation in seconds: the game time of the graphics mod (gameTime::getSeconds), so it pauses with
/// the game, runs faster with a faster game and two sessions at the same game frame show the same image
double getTime();

/// GLSL sources (GLSL 1.20), exposed for tests and benchmarks. The fragment shader includes the
/// functions of worldNoise::getGlsl(); look chooses its variant (lava_look).
const char* getVertexShader();
const char* getFragmentShader(unsigned look = 0);

/// State for status displays
struct Info
{
    bool available = false;
    bool enabled = false;
    unsigned style = DEFAULT_STYLE;
    unsigned bright = DEFAULT_BRIGHT;
    unsigned rim = DEFAULT_RIM;
    /// The shader could not be set up with this driver (lava is drawn as before), see error
    bool failed = false;
    std::string error;
};
Info getInfo();

/// The stones of lava with stones for DrawScope
struct Stones
{
    /// Texture of the stones, 0 plain lava: the texture of the terrain (first animation frame: the stones do not move,
    /// the lava in it is told by its red color) or an HD texture (hdGround::findLava: color in RGB, cover in A)
    unsigned texture = 0;
    /// HD texture: ground position -> uv (row major 2 x 2, hdGround::Lattice::uv); all 0: the texture of the terrain,
    /// read with its texture coordinates
    std::array<float, 4> hdUv = {};
    /// Factor on the color of the stones (terrainLavaGround: the cobbles of the ground at the lava get the same tone
    /// as the ground), 1 unchanged
    std::array<float, 3> tone = {{1.f, 1.f, 1.f}};
};

/// While it exists, drawing lava terrain uses the shader (inactive when not shown, see above).
/// Needs the vertex arrays of the terrain bound (position, texture coordinates, color). Binds its own program, the
/// arrays of texture units 1 and 2, its textures on units 3 to 5 and, for lava with stones, the texture on unit 0, and
/// restores them.
class DrawScope
{
public:
    /// periodPx: size of the map in world pixels (it wraps around), shadeScale: factor of the vertex colors as in the
    /// fixed function path (GL_RGB_SCALE), landscape: chooses the profile, stones: of lava with stones
    DrawScope(const graphicsMod::frame::FrameContext& context, const LavaField& field,
              const std::array<float, 2>& periodPx, float shadeScale, Landscape landscape, const Stones& stones = {});
    ~DrawScope();
    DrawScope(const DrawScope&) = delete;
    DrawScope& operator=(const DrawScope&) = delete;

    bool isActive() const { return active_; }

private:
    bool active_;
    int prevTexture_ = -1;
    /// Textures bound before on the units of the plates, of the table of random values and of the detail of the rock
    int prevCells_ = 0, prevRandom_ = 0, prevDetail_ = -1;
};

/// Vertex of the seam on the ground next to the lava (interleaved client array): position in world pixels, vertex
/// color (shading), the attributes of the triangle as LavaField::getVertexAttributes
struct SeamVertex
{
    float x, y;
    float r, g, b;
    std::array<float, LavaField::VERTEX_FLOATS> attr;
};
/// Append the 3 vertices of the seam on triangle t (positions in world pixels and vertex colors per corner)
void appendSeam(std::vector<SeamVertex>& out, const LavaField& field, unsigned triangle,
                const std::array<std::array<float, 2>, 3>& pos, const std::array<float, 3>& shade);
/// Draw the seam: charred ground and the glow of the lava on it, blended over what is drawn (needs blending on; sets
/// its own client arrays: the caller sets its vertex arrays again afterwards). With the rim from the ground (lava_rim
/// 1, 2) the seam multiplies the ground drawn (it is scorched, its texture stays) and lights it with the glow.
void drawSeam(const graphicsMod::frame::FrameContext& context, const std::vector<SeamVertex>& vertices,
              const std::array<float, 2>& periodPx, float shadeScale, Landscape landscape);

} // namespace graphicsMod::lavaSurface
