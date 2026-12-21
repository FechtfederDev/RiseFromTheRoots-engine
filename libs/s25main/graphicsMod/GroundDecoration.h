// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace graphicsMod::frame {
struct FrameContext;
}

/// Ground decoration of the graphics mod: fine tufts of grass, single blades, small flowers and pebbles on meadows,
/// dry tufts, stones, cracks and dust on dry land. Drawn procedurally by a GLSL shader on top of the terrain (no
/// sprites, no assets): the tufts sit on a lattice of cells fixed to the world with a random offset each, all values
/// come from a hash of the cell (which wraps with the map), so the same place always shows the same decoration. The
/// only animation is a subtle sway of the blades in the wind, driven by the game time.
///
/// Decoration only: it is not game content, never covers game elements and is left out where the
/// game shows something on the ground. The terrain renderer draws it right after the terrain triangles, before the
/// edges between terrains, the roads and all objects, and gives each corner an amount (0 where a road, flag, building,
/// construction site, field or boundary stone is, fading over the triangles next to it).
///
/// Display only: nothing in game state, savegames, replays or network changes. Like the water it belongs to the world
/// look and is shown only while the world look is shown (the shader key switches both, FrameContext::isLookActive), and
/// while its own switch (deco in the graphics mod settings) is on. Without it, when the OpenGL driver lacks shaders or
/// when built without the CMake option RTTR_GROUND_DECORATION, nothing is drawn.
///
/// Game independent: the caller provides the triangles to decorate (positions in world pixels, the shading of the
/// corners) and per corner the profile of the decoration (densities and look, see NodeProfile).
namespace graphicsMod::groundDecoration {

/// Switch of the graphics mod (setting "deco"), default on
void setEnabled(bool enabled);
bool isEnabled();
/// Density (setting "deco_density"): 0 sparse, 1 default, 2 dense
constexpr unsigned DEFAULT_DENSITY = 1;
constexpr unsigned MAX_DENSITY = 2;
void setDensity(unsigned density);
unsigned getDensity();
/// Factor of the density of tufts and pebbles of a density stage
float getDensityFactor(unsigned density);
/// Sway of the blades in the wind (setting "deco_wind"), default on
void setWind(bool wind);
bool getWind();
/// Look of the wasteland (setting "deco_wasteland_look"): grass, dark stones, short cracks and dust, with the stones,
/// cracks and dust fewer and fainter by the stage: 0 much weaker, 1 weaker (default), 2 full.
constexpr unsigned DEFAULT_WASTELAND_LOOK = 1;
constexpr unsigned MAX_WASTELAND_LOOK = 2;
void setWastelandLook(unsigned look);
unsigned getWastelandLook();
/// Look of 0043 (0 to 2): factors of the density and of the opacity of the stones, cracks, dust and bare patches
/// ({1, 1} for 2)
std::array<float, 2> getWastelandCalm(unsigned look);
/// True if built with RTTR_GROUND_DECORATION
bool isAvailable();
/// True if the decoration is drawn now: available, switched on, the world look applies and the shader did not fail so
/// far (never in the mask pass of the capture mode, which keeps the logical terrain)
bool isShown(const graphicsMod::frame::FrameContext& context);

/// What grows and lies on a terrain. Densities are 0..1 (1 the most the shader draws), the look values scale the
/// tufts. A terrain without decoration has no profile.
struct Profile
{
    float grass;   ///< density of tufts and single blades
    float stones;  ///< density of pebbles and stones
    float cracks;  ///< density of cracks in dry ground
    float dust;    ///< fine light specks of dust and sand
    float height;  ///< height of the tufts (1: about 5 pixels at zoom 1)
    float dry;     ///< 0 lush green, 1 straw and dry grass
    float flowers; ///< share of tufts with small flowers
    float size;    ///< size of the stones (1: pebbles of 1..3 pixels)
};
/// Landscape of the terrain (the caller decides by the landscape data of the game): the colors of grass and stones
enum class Landscape
{
    Greenland,
    Wasteland,
    Winter
};
/// Decoration per landscape (settings deco_greenland, deco_wasteland, deco_winter), default on: a fallback per
/// landscape for the demo
void setLandscapeEnabled(Landscape landscape, bool enabled);
bool isLandscapeEnabled(Landscape landscape);
/// Profile of a terrain by landscape and the terrain number of the original game (s2Id), nullopt: no decoration
/// (water, lava, swamp, snow, mountains and the winter world). With deco_bare > 0 the second desert of the
/// greenland (7) is decorated like the first (4). With deco_sand 0 the sand (4 and 7 of the greenland and the
/// wasteland) has none
std::optional<Profile> getProfile(Landscape landscape, unsigned s2Id);
/// Setting "deco_sand", looked up by its key (1 without it): 0 no decoration on the sand of the greenland and the
/// wasteland, 1 decorated by its profile
bool hasSandDecoration();

/// Floats per vertex of the profile (texture units 1 and 2): grass, stones, cracks, dust | height, dry, flowers, size
constexpr unsigned PROFILE_FLOATS = 8;

/// Profile of a map node from the terrains of the 6 triangles around it (nullopt: no decoration there). Densities are
/// the mean over all 6 triangles times the share of decorated triangles (a node touching water or a mountain gets
/// less, so the decoration fades out towards it over most of the triangle); the look values are the mean over the
/// decorated triangles.
std::array<float, PROFILE_FLOATS> getNodeProfile(const std::array<std::optional<Profile>, 6>& triangles);

/// Patches (many fine grasses, randomly spread): the density of the grass and the share of flowers vary
/// from node to node by a hash of the node, so meadows get denser and sparser patches and patches of flowers. The
/// mean stays the same.
void addPatches(std::array<float, PROFILE_FLOATS>& profile, unsigned x, unsigned y);
/// Random value in [0, 1) of a node (integer hash, the same on every platform)
float getNodeRandom(unsigned x, unsigned y, unsigned salt);

/// Large scale variation (against a uniform look: some grasses longer, now and then a small patch with little
/// grass): per node four smooth fields of noise fixed to the map (value noise on lattices a few to about
/// ten nodes wide, several octaves, wrapping with the map): length of the grass, density, bare patches and islands of
/// flowers. applyVariation turns them into tussocks of long grass, stretches of short lawn, small bare patches of
/// earth (dust in the wasteland) and islands of flowers instead of evenly spread ones.
/// Strength (setting "deco_variation"): 0 none, 1 weak, 2 medium (default), 3 strong
constexpr unsigned DEFAULT_VARIATION = 2;
constexpr unsigned MAX_VARIATION = 3;
void setVariation(unsigned variation);
unsigned getVariation();
float getVariationStrength(unsigned variation);
/// Bare patches from noise fixed to the world (setting "deco_bare"; without it their pattern repeats and they end in
/// straight lines on the triangle edges). 0: the
/// border and the tone of the patches from periodic sine patterns (a visible lattice of diamonds), the second desert
/// of the greenland (S2 terrain 7, the same texture) without decoration. 1 to 3: border and tone from gradient noise on
/// rotated lattices (worldNoise), the border meanders further with each level (it breaks the straight contours of the
/// bare share interpolated per node), and the second desert decorated like the first
constexpr unsigned MAX_BARE = 3;
void setBare(unsigned level);
unsigned getBare();
/// Amplitude of the noise of the border at a level (0: the sine patterns as before)
float getBareAmplitude(unsigned level);
/// Cell sizes in ground pixels of the layers of the noise of the bare patches: coarse and fine border, tone
constexpr std::array<float, 3> BARE_CELL_PX = {{38.f, 15.f, 6.f}};
/// The fields of node (x, y) on a map of width x height nodes: length, density (about -1..1), bare, flowers (0..1)
constexpr unsigned VARIATION_FLOATS = 4;
std::array<float, VARIATION_FLOATS> getVariationField(unsigned x, unsigned y, unsigned width, unsigned height);
/// A finer field of the same kind (value noise on lattices of 4 and 2 nodes, about -1..1, its own salt): fills the
/// large gaps between the patches of the tall grass with small patches (tallGrass::getPatch, setting deco_grass_fill)
float getFineVariation(unsigned x, unsigned y, unsigned width, unsigned height);
/// Apply the variation of a node to its profile (getNodeProfile): height, density of grass, stones, flowers and dust;
/// returns the share of bare ground at the node (0..1, drawn as earth or dust)
float applyVariation(std::array<float, PROFILE_FLOATS>& profile, const std::array<float, VARIATION_FLOATS>& field,
                     unsigned variation);

/// Cells of the tufts, pebbles and cracks across the map: a whole number, so they wrap with it (sizes in world pixels,
/// x and y as drawn, i.e. y not scaled to the ground plane)
constexpr std::array<float, 2> GRASS_CELL_PX = {{8.f, 11.f}};
constexpr std::array<float, 2> STONE_CELL_PX = {{15.f, 9.f}};
constexpr std::array<float, 2> CRACK_CELL_PX = {{26.f, 15.f}};
std::array<float, 2> getCellCount(const std::array<float, 2>& cellPx, const std::array<float, 2>& periodPx);
/// Lattices of cells: each has a texture with 8 random values per cell (two RGBA texels side by side), the shader reads
/// them instead of hashing (texture units 3, 4, 5, restored after drawing)
enum class Lattice : unsigned
{
    Grass,
    Stones,
    Cracks
};
/// Random value k (0..7) of cell (x, y) of a lattice in [0, 1], as the texture holds it (before rounding to 8 bits)
float getCellRandom(Lattice lattice, unsigned x, unsigned y, unsigned k);

/// Wind: a slow sway of the blades (largest offset of the tip as a share of its height, period in seconds) and slow
/// gusts running across the land
constexpr float WIND_SWAY = 0.05f;
constexpr double WIND_PERIOD_S = 3.1;
constexpr double GUST_PERIOD_S = 11.;

/// Colors of a landscape at neutral shading: lush grass, dry grass, stones, cracks, dust
struct Colors
{
    std::array<float, 3> lush;
    std::array<float, 3> dry;
    std::array<float, 3> stone;
    std::array<float, 3> crack;
    std::array<float, 3> dust;
    std::array<float, 3> bare;
};
// BEGIN DECO COLORS (parsed by external benchmarks)
constexpr Colors COLORS_GREENLAND = {{{0.31f, 0.49f, 0.05f}}, {{0.62f, 0.56f, 0.22f}}, {{0.46f, 0.42f, 0.35f}},
                                     {{0.16f, 0.13f, 0.09f}}, {{0.66f, 0.60f, 0.46f}}, {{0.44f, 0.36f, 0.21f}}};
/// Wasteland (default)
constexpr Colors COLORS_WASTELAND = {{{0.27f, 0.30f, 0.12f}},   {{0.47f, 0.42f, 0.29f}}, {{0.30f, 0.28f, 0.26f}},
                                     {{0.08f, 0.065f, 0.055f}}, {{0.58f, 0.54f, 0.46f}}, {{0.50f, 0.45f, 0.36f}}};
// END DECO COLORS
const Colors& getColors(Landscape landscape);

/// Time of the wind in seconds: the game time of the graphics mod (gameTime::getSeconds)
double getTime();
/// Phase in [0, 2 pi) of a cycle of the given length at the given time, with double precision
float getPhase(double seconds, double period);

/// GLSL sources (GLSL 1.20), exposed for tests and benchmarks
const char* getVertexShader();
const char* getFragmentShader();
/// The same for the wasteland in the look of 0043 (CALM defined): stones, cracks, dust and bare patches fewer and
/// fainter by the uniform uCalm (getWastelandCalm)
const char* getCalmWastelandFragmentShader();

/// Swamp plants: reeds, rushes and sedges in and at the rim of the swamp, which the
/// water surface shows as standing water. Dense at the rim of the swamp (where it meets the land), sparser towards
/// the open water, none far out in it; in clumps of varying height with small gaps, swaying in the wind as the grass.
/// Unlike the grass they are not drawn on a lattice over the triangles but as one quad per clump: the clumps are few
/// (only at the swamp), tall (a lattice would need many rows of cells per fragment) and stand on a point of their
/// triangle (barycentric), so they follow the heights of the map and each clump looks the same from all its fragments.
/// Setting "deco_swamp": 0 off, 1 on (default), 2 denser. Shown with the ground decoration (deco) and only
/// where the swamp is drawn as water (the caller decides).
constexpr unsigned DEFAULT_SWAMP = 1;
constexpr unsigned MAX_SWAMP = 2;
void setSwamp(unsigned stage);
unsigned getSwamp();
/// Factor of the density of the clumps of a stage (0 for stage 0)
float getSwampDensityFactor(unsigned stage);
/// True if the swamp plants are drawn now: the ground decoration is shown and the stage is not 0
bool isSwampShown(const graphicsMod::frame::FrameContext& context);

/// Reeds and rushes at the green coasts of lakes and seas, not as many as in the swamp. The same plants and the same
/// drawing as the swamp plants, in few groups with gaps at the shore of meadow in the greenland (no sand, no ice, no
/// wasteland), thinner than in the swamp. Setting "deco_coast": 0 off, 1 on, 2 denser, 3 about 40 percent of stage 2
/// and fewer on small lakes, so they do not grow full (default), 4 as 3 and in addition tufts of reeds and sedges on
/// the rim of the land next to the shore (the transition from the bank to the meadow). Shown with the ground decoration
/// (deco) and the coast.
constexpr unsigned DEFAULT_COAST = 3;
constexpr unsigned MAX_COAST = 4;
/// First stage with the lake size scale and with the tufts on the rim of the land
constexpr unsigned COAST_SCALED = 3;
constexpr unsigned COAST_RIM = 4;
void setCoast(unsigned stage);
unsigned getCoast();
/// Factor of the density of the clumps of a coast stage (0 for stage 0; as getSwampDensityFactor)
float getCoastDensityFactor(unsigned stage);
/// True if the coast plants are drawn now: the ground decoration is shown and the stage is not 0
bool isCoastShown(const graphicsMod::frame::FrameContext& context);

/// Where a node lies: on land (no water triangle around it), at the shore (water and land around it) or in the water
enum class SwampPlace
{
    Land,
    Shore,
    Water
};
/// Plants per node: densities of reeds, rushes and sedges (0..1 and a little more where clumps vary) and the height
constexpr unsigned SWAMP_FLOATS = 4;
/// landDistance: smoothed distance to land in nodes (waterSurface::ShoreDistance with the swamp as water, 0 at the
/// shore), swampShare: share of swamp at the node (0..1; on land the largest share of the neighbours in the water),
/// field: the large scale variation of the node (getVariationField) for clumps and gaps. Reeds stand in the shallow
/// water near the land (thickest within about a node of the shore, fading out over three, scattered clumps a little
/// further), rushes right at the shore line, sedges on the wet rim of the land. Without swamp nothing.
std::array<float, SWAMP_FLOATS> getSwampNodeProfile(SwampPlace place, float landDistance, float swampShare,
                                                    const std::array<float, VARIATION_FLOATS>& field);
/// Plants per node at a green coast (getSwampNodeProfile for a shore without swamp): a narrow belt in the shallow
/// water, rushes at the shore line, sedges on the rim of the land, all in groups (the field of the node) with gaps in
/// between
std::array<float, SWAMP_FLOATS> getCoastNodeProfile(SwampPlace place, float landDistance,
                                                    const std::array<float, VARIATION_FLOATS>& field);
/// Kind of a clump
enum class SwampPlant : unsigned
{
    Reed,
    Rush,
    Sedge
};
/// Heights of the plants at height 1 in world pixels (at zoom 1)
constexpr std::array<float, 3> SWAMP_HEIGHT_PX = {{11.f, 7.f, 4.6f}};
/// Candidate places per triangle: the triangle split into SWAMP_SLOTS_SIDE^2 small triangles, one place in each
constexpr unsigned SWAMP_SLOTS_SIDE = 4;
/// A clump of plants on a triangle: its place (barycentric weights of the corners 0 and 1 of the triangle, corner 2
/// gets the rest), kind, height in world pixels, 4 random values for its shape and a value deciding whether it grows
/// at a density stage (grows if presence < getSwampDensityFactor(stage))
struct SwampClump
{
    unsigned triangle;
    float b0, b1;
    SwampPlant kind;
    float height;
    std::array<float, 4> random;
    float presence;
    /// Coast, stages from COAST_SCALED on: factor on the density by the size of the lake (1 for the swamp)
    float lake = 1.f;
    /// Coast: a tuft on the rim of the land, only from COAST_RIM on
    bool rim = false;
};
/// Adds the clumps of a triangle (random from the triangle number, the same on every platform) from the profiles of
/// its corners (getSwampNodeProfile) in the order of the corners as drawn. Only clumps that grow at the densest stage.
/// saltOffset: another set of places and values on the same triangle (the tufts on the rim of the land)
void addSwampClumps(std::vector<SwampClump>& clumps, unsigned triangle,
                    const std::array<std::array<float, SWAMP_FLOATS>, 3>& corners, unsigned saltOffset = 0);
/// Plants per node on the rim of the land next to a green coast (stage COAST_RIM): reeds, rushes and sedges in tufts
/// with gaps, thinning out over `ring` nodes from the shore (0 at the shore, 1 and 2 on the land)
std::array<float, SWAMP_FLOATS> getCoastRimNodeProfile(unsigned ring, const std::array<float, VARIATION_FLOATS>& field);
/// Counts of the coast clumps of the map per stage and its shore nodes, for the status
void reportCoastStats(const std::array<unsigned, 5>& clumps, unsigned shoreNodes);
/// Lake scale of the density by the length of its shore in nodes (stage COAST_SCALED on)
float getCoastLakeScale(unsigned shoreNodes);
/// Clumps that grow at a coast stage (with the lake scale of each clump), as the draw counts them
unsigned countCoastClumps(const std::vector<SwampClump>& clumps, unsigned stage);
/// Extent of the quad of a clump around its root in world pixels: half width, height above the root, depth below
std::array<float, 3> getSwampClumpExtent(SwampPlant kind, float height);

/// Vertex of a swamp clump (interleaved client array, 4 per clump): position in world pixels, vertex color (red:
/// shading and fog of war at the root, green: share left free by the game at the root as for the grass), root of the
/// clump, its height and kind, its random values
struct SwampVertex
{
    float x, y;
    float r, g, b;
    float rootX, rootY, height, kind;
    std::array<float, 4> random;
};
/// Draw the swamp clumps (4 vertices each, drawn as two triangles, back to front as given), blended over what is
/// drawn as draw()
void drawSwamp(const graphicsMod::frame::FrameContext& context, const std::vector<SwampVertex>& vertices,
               float shadeScale);
const char* getSwampVertexShader();
const char* getSwampFragmentShader();

/// State for status displays
struct Info
{
    bool available = false;
    bool enabled = false;
    unsigned density = DEFAULT_DENSITY;
    unsigned variation = DEFAULT_VARIATION;
    std::array<bool, 3> landscapes = {{true, true, true}};
    unsigned wastelandLook = DEFAULT_WASTELAND_LOOK;
    bool wind = true;
    /// The shader could not be set up with this driver (nothing is drawn), see error
    bool failed = false;
    std::string error;
    /// Last frame drawn: triangles and the CPU time the caller needed to build them (reportFrame)
    unsigned triangles = 0;
    double cpuMs = 0.;
    /// Swamp plants: stage (setting deco_swamp), clumps drawn in the last frame and the CPU time for them
    unsigned swamp = DEFAULT_SWAMP;
    unsigned coast = DEFAULT_COAST;
    unsigned swampClumps = 0;
    double swampCpuMs = 0.;
    /// Coast: clumps of the whole map per stage 0 to 4 and shore nodes of all lakes (reportCoastStats), for the density
    std::array<unsigned, 5> coastClumps{};
    unsigned coastShoreNodes = 0;
    bool swampFailed = false;
    std::string swampError;
};
Info getInfo();
/// The caller reports the triangles of the last frame and the CPU time it needed to build them (status displays and
/// measurements)
void reportFrame(unsigned triangles, double cpuMs);
/// The same for the swamp plants
void reportSwampFrame(unsigned clumps, double cpuMs);

/// Vertex of the decoration (interleaved client array): position in world pixels, vertex color (red: shading and fog
/// of war; green: share of the node left free by the game, 1 where the game shows nothing on the ground, 0 at a road,
/// flag, building, construction site, field or boundary stone; the shader fades the decoration out over the half of
/// the triangle next to a corner with 0; blue: bare ground, applyVariation), the profile of the node (getNodeProfile
/// with applyVariation). One vertex per map node, shared by
/// its triangles.
struct Vertex
{
    float x, y;
    float r, g, b;
    std::array<float, PROFILE_FLOATS> profile;
};
/// Draw the decoration of the triangles (indices into vertices, 3 per triangle), blended over what is drawn (needs
/// blending on; sets its own client arrays: the caller sets its vertex arrays again afterwards). periodPx: size of the
/// map in world pixels (it wraps around), shadeScale: factor of the vertex colors as in the fixed function path
/// (GL_RGB_SCALE), fade: share of the decoration shown (far zoom simplification, 1 all)
void draw(const graphicsMod::frame::FrameContext& context, const std::vector<Vertex>& vertices,
          const std::vector<unsigned>& indices, const std::array<float, 2>& periodPx, float shadeScale,
          Landscape landscape, float fade = 1.f);

} // namespace graphicsMod::groundDecoration
