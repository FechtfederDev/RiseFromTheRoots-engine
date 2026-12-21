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

/// Tall grass of the graphics mod: tussocks of long grass, grasses with seed heads and now and then a herb with small
/// flowers on the free meadows of the greenland, so they do not look plain in the higher zoom levels. A layer of the
/// ground decoration above the fine tufts: one quad per clump, drawn from an atlas of clumps that is painted once on
/// the CPU (blades as bent ribbons in 3D, lit from the front left as the world, dark gaps inside the clump, the short
/// shadow of each blade cast to the right and back as castShadow). No assets: the atlas comes from code and a fixed
/// hash, the same on every platform.
///
/// Decoration only: never on roads, flags, buildings, construction sites, fields, beaches, water or
/// rock, it fades out well before a road or flag, and it is drawn with the terrain, so every game element (figures,
/// trees, buildings, flags, roads) is drawn over it. Hence nothing grows on the foot of an object or so tall in front
/// of it that the object would seem to stand on the grass (getScaleAtObstacle).
///
/// Meadows instead of single bushes: the
/// clumps grow in patches of the large scale variation of the ground decoration (where its grass is long), dense
/// inside, with ragged rims of smaller clumps and gaps between them. Stable over the zoom (the grass does not change
/// when zooming in): the clumps are fixed on the map, the zoom only changes how fine they are drawn. Far out, where a
/// clump gets too small for the CPU and the eye, the patches fade into a tint of the ground with the mean color and
/// coverage of their clumps (a level of detail, the shape of the patches stays).
///
/// Display only: nothing in game state, savegames, replays or network changes. Shown with the ground decoration (deco,
/// world look) and its own setting deco_grass (default 2); stage 0
/// draws nothing and changes no GL state.
///
/// Wind: the clumps sway with the rhythm of the trees of the game (GameClient::getGlobalAnimation(8, 7 - x % 2,
/// 3 + y % 3, ...), noTree::Draw), as a tree at their node would; the caller passes the six phases of the frame.
namespace graphicsMod::tallGrass {

/// Profiles of the tall grass: the meadows of the greenland (setting deco_grass) and the tussocks of dry bunch grass in
/// the wasteland (setting deco_wasteland_grass, wastelandGrass): each with its own atlas, placement and stage
enum class Profile : uint8_t
{
    Meadow,
    Wasteland
};

/// Setting "deco_grass": 0 off, 1 sparse, 2 medium (default), 3 dense
constexpr unsigned DEFAULT_STAGE = 2;
constexpr unsigned MAX_STAGE = 3;
void setStage(unsigned stage);
unsigned getStage();
/// Share of the clumps of the densest stage that grow at a stage (0 for stage 0)
float getStageFactor(unsigned stage);
/// True if the tall grass is drawn now: the ground decoration is shown, the stage is not 0 and the shader did not fail
bool isShown(const graphicsMod::frame::FrameContext& context);
/// The same for a profile (the wasteland: its own stage, the ground decoration of the wasteland shown)
bool isShown(const graphicsMod::frame::FrameContext& context, Profile profile);
/// Stage of a profile (deco_grass, deco_wasteland_grass)
unsigned getStage(Profile profile);

/// Level of detail by the scale (screen pixels per world pixel: zoom times GUI scale): the opacity of the clumps, 0 up
/// to LOD_LOW (not built at all), 1 from LOD_HIGH on. The same clumps at every scale, they only fade into the tint.
/// Zoom 0.75 shows only the tint: a 4K screen of meadow would need up to 250 000 clumps there, rebuilt on the CPU in
/// every frame while scrolling
constexpr float LOD_LOW = 0.8f;
constexpr float LOD_HIGH = 0.95f;
float getClumpFade(float scale);
/// Opacity of the tint of the patches at a scale, as a share of the coverage of their clumps (getCoverage): TINT_BASE
/// under the clumps (it binds a patch together), TINT_FAR where the clumps are faded out. TINT_FAR is measured: the
/// ground changes on the mean as much as with the clumps and the tint under them at zoom 1 (measured at
/// zoom 0.5 and 1: 0.72 in a town, 0.9 in open land; the tint lies smoother over the rims and gaps than the clumps)
constexpr float TINT_BASE = 0.35f;
constexpr float TINT_FAR = 0.8f;
float getTintShare(float scale);

/// Terrains with tall grass: the meadows of the greenland (S2 terrains 0x08, 0x09, 0x0A and the meadow with flowers
/// 0x0F), not the winter world; 0 for all others
float getMeadowShare(bool greenland, unsigned s2Id);

/// Tall grass per node: density (0 none, 1 the usual meadow, more in the cores of the patches), share of herbs with
/// flowers, the patch field (getPatchFill)
struct NodeGrass
{
    float density = 0.f;
    float herbs = 0.f;
    float patch = -1.f;
};
/// From the ground decoration of the node: its grass density (profile[0] with the patches), its share of flowers
/// (profile[6]) and the large scale variation field (groundDecoration::getVariationField, lattices of 10, 5 and 2.5
/// nodes): the patches of tall grass where its grass is long (field[0]), none on its bare patches (field[2])
NodeGrass getNodeGrass(float grass, float flowers, const std::array<float, 4>& field);
/// The same with the patch field of the node given (getPatch instead of field[0]: the cores of the patches follow it)
NodeGrass getNodeGrass(float grass, float flowers, const std::array<float, 4>& field, float patch);
/// Share of a place inside a patch of tall grass by the patch field: 0 in the gaps, 1 inside, a soft rim (each clump
/// adds a jitter of PATCH_JITTER to the field, so the rim is ragged)
constexpr float PATCH_LOW = -0.1f;
constexpr float PATCH_HIGH = 0.25f;
constexpr float PATCH_JITTER = 0.3f;
float getPatchFill(float patch);

/// Fewer large gaps (setting "deco_grass_fill"; on a large meadow the gaps of the patch
/// field reach up to 10 nodes away from the next patch, half of the meadow bare). A fine field of value noise
/// (groundDecoration::getFineVariation, lattices of 4 and 2 nodes) fills the large gaps with small patches:
/// patch = max(field[0], fine - FILL_OFFSET); the small gaps stay. 0 as before (the patches of field[0] only), 1 the
/// fine field, 2 the same and the short lawn of the ground decoration follows the same field (no smoother, lighter
/// spots left where the large gaps were), 3 as 2 with more grass (FILL_OFFSET_MORE, thresholds lowered by
/// FILL_SHIFT_MORE)
constexpr unsigned MAX_FILL = 3;
constexpr float FILL_OFFSET = 0.45f;
constexpr float FILL_OFFSET_MORE = 0.4f;
constexpr float FILL_SHIFT_MORE = 0.1f;
void setFill(unsigned level);
unsigned getFill();
/// The patch field of a node from the large scale field (field[0]) and the fine field at a level of deco_grass_fill
/// (the lowered thresholds of level 3 as a shift of the field: getPatchFill stays the same)
float getPatch(float field0, float fine, unsigned fill);
/// The short lawn of the ground decoration follows the patch field (getPatch) at this level
bool isLawnFilled(unsigned fill);
/// Opacity by the share of the free corners at a place (weights of the corners the game shows nothing at): stricter
/// than the fine grass, only well away from roads, flags and buildings. The tint of the patches fades the same way per
/// fragment with the same constants (terrain/TallGrass.tint.frag.glsl)
constexpr float FREE_LOW = 0.55f;
constexpr float FREE_HIGH = 0.95f;
float getFreeFade(float free);
/// Left out less (setting "deco_grass_free"; in a typical town 46 % of the meadow is left out, mostly
/// along the roads and the rows of boundary stones). 0 as before, 1 boundary stones do not leave out the tall grass
/// (they stand on it as on the original ground, the border stays readable), 2 the opacity by the free share starts
/// earlier (FREE_LOW_OPEN to FREE_HIGH_OPEN, as wide as before), 3 both. Roads, flags, buildings and fields stay free
constexpr unsigned MAX_FREE = 3;
constexpr float FREE_LOW_OPEN = 0.35f;
constexpr float FREE_HIGH_OPEN = 0.75f;
void setFree(unsigned level);
unsigned getFree();
/// Boundary stones leave out the tall grass at this level
bool isLeftOutAtStones(unsigned level);
/// The shift of the free share at this level: getFreeFade(free + shift) is the opacity (the tint adds it to the free
/// share of its vertices, so its shader stays the same)
float getFreeShift(unsigned level);
/// Clumps in the gaps between the patches, as a share of those inside
constexpr float GAP_SHARE = 0.03f;
/// Clumps per triangle at the densest stage expected at a node (the mean of addClumps), in clumps of the mean size
/// (larger in the cores of the patches, smaller at their rims)
float getNodeAmount(const NodeGrass& node, Profile profile = Profile::Meadow);
/// Share of the ground the clumps cover at a node (amount: getNodeAmount, stageFactor: getStageFactor), the mean over
/// the places of the clumps and their alpha in the atlas
float getCoverage(float amount, float stageFactor, Profile profile = Profile::Meadow);

/// Kinds of clumps in the atlas
enum class Kind : unsigned
{
    Tussock, ///< a dense tussock of long arching blades
    Seed,    ///< sparser blades and a few tall stalks with seed heads
    Herb     ///< a low rosette of leaves and a few stems with small flowers
};
constexpr unsigned NUM_VARIANTS = 16;
Kind getVariantKind(unsigned variant);
/// Tussocks of the wasteland: all variants are tussocks of dry bunch grass, the last WASTELAND_STALK_VARIANTS with a
/// few tall stalks with seed heads
constexpr unsigned WASTELAND_STALK_VARIANTS = 4;

/// Atlas: ATLAS_COLS x ATLAS_ROWS cells of CELL_TEXELS^2, TEXELS_PER_PX texels per world pixel, so a cell spans
/// CELL_PX world pixels; the root of the clump lies at ROOT_PX in its cell (the clump grows up to ROOT_PX[1], its
/// shadow to the right)
constexpr unsigned ATLAS_COLS = 8;
constexpr unsigned ATLAS_ROWS = 2;
constexpr unsigned CELL_TEXELS = 64;
constexpr float TEXELS_PER_PX = 3.2f;
constexpr float CELL_PX = CELL_TEXELS / TEXELS_PER_PX;
constexpr std::array<float, 2> ROOT_PX = {{7.f, 18.2f}};
constexpr unsigned ATLAS_WIDTH = ATLAS_COLS * CELL_TEXELS;
constexpr unsigned ATLAS_HEIGHT = ATLAS_ROWS * CELL_TEXELS;
/// The atlas, RGBA with premultiplied alpha, all mip levels from ATLAS_WIDTH x ATLAS_HEIGHT down to 1 x 1 (painted on
/// the first call, then kept)
struct Atlas
{
    std::vector<std::vector<uint8_t>> levels;
};
const Atlas& getAtlas(Profile profile = Profile::Meadow);

/// Mean clump of the atlas (the variants weighted as addClumps picks them, at the mean scale): the area it covers in
/// world pixels (sum of its alpha) and its color at neutral shading (not premultiplied, with the mean dry share)
struct MeanClump
{
    float area;
    std::array<float, 3> color;
};
const MeanClump& getMeanClump(Profile profile = Profile::Meadow);

/// A clump on a triangle: its place (barycentric weights of the corners 0 and 1, corner 2 the rest), variant in the
/// atlas, scale, the value deciding the stage it grows at (grows if presence < getStageFactor(stage)), the strength of
/// its sway, its tone (dry share, brightness) and the corner whose node gives the rhythm of the wind
struct Clump
{
    unsigned triangle;
    float b0, b1;
    unsigned variant;
    float scale;
    float presence;
    float sway;
    float dry;
    float bright;
    unsigned corner;
};
/// Candidate places per triangle (stratified)
constexpr unsigned SLOTS_SIDE = 4;
/// Clumps per candidate place at density 1 inside a patch at the densest stage
constexpr float MAX_SHARE = 0.6f;
/// Adds the clumps of a triangle from the tall grass of its corners (in the order of the corners as drawn): dense
/// inside the patches, smaller and sparser at their ragged rim, hardly any in the gaps. Random from the triangle number
/// (the same on every platform); only clumps that grow at the densest stage.
void addClumps(std::vector<Clump>& clumps, unsigned triangle, const std::array<NodeGrass, 3>& corners,
               Profile profile = Profile::Meadow);
/// Tussocks of the wasteland per candidate place relative to the meadows (looser: single tussocks with ash between
/// them)
constexpr float WASTELAND_SHARE = 0.8f;
/// Scale of the clumps of each profile on the size they are painted at in the atlas: the meadows smaller, so that the
/// clumps stay an accent of the ground; the tussocks of the wasteland larger
constexpr float MEADOW_SCALE = 0.7f;
constexpr float WASTELAND_SCALE = 1.05f;

/// Objects standing among the tall grass (trees, felled trees, fields and decoration objects). The clumps are drawn
/// with the terrain, under every object, so the lower part of an object would cover a clump rooted in front of it, as
/// if the object stood on top of the clump. Hence no clump grows on the foot of an object, and in front of it a clump
/// is only as tall as it stays below the lower outline of the object on the screen (shorter towards the object, left
/// out where it would be tiny). Behind and beside an object the clumps stay: the object covers them as it should. The
/// kinds of objects with their outline:
enum class Obstacle : uint8_t
{
    None,
    Tree,   ///< a tree of any age: the trunk on the foot, the crown above it
    Small,  ///< mushrooms, flowers, stones, bushes, stumps (environment objects), signs, skeletons
    Medium, ///< static objects of size 1 (big stones, dead trees, stalagmites)
    Large,  ///< static objects of size 2 (ruins, castles)
    Stone,  ///< granite
    Field,  ///< grain and grape fields, harvested ones as well
    /// a building, a building site or a node of a large building (only with the ground apron of the buildings, the
    /// calm ground at their foot): no clump on the ground of its yard and the strip around it
    Building
};
/// Lower outline of an object of a kind in world pixels from the node it stands on: an ellipse on the ground (half
/// width rx, half height ry on the screen) where nothing grows and whose front edge is the bottom of the object, above
/// it a body (the crown of a tree) whose bottom lies bodyHeight above the node within bodyHalfWidth
struct Footprint
{
    float rx, ry;
    float bodyHalfWidth, bodyHeight;
};
Footprint getFootprint(Obstacle obstacle);
/// The yard of a building and the strip around it lie further behind its node than the foot of other objects: the
/// center of the ellipse of Obstacle::Building is this many world pixels behind (above) the node
constexpr float BUILDING_BACK = 8.f;
/// Columns of one world pixel of a cell of the atlas
constexpr unsigned CELL_COLUMNS = 20;
/// Height of the blades of a variant per column of its cell above the root, in world pixels at scale 1 (0 where there
/// is no blade; the shadow on the ground does not count), from the atlas
const std::array<float, CELL_COLUMNS>& getVariantHeights(unsigned variant, Profile profile = Profile::Meadow);
/// Space kept between the top of a clump and the bottom of an object in front of which it grows, in world pixels
constexpr float OBSTACLE_MARGIN = 0.5f;
/// A clump that would have to shrink below this share of its scale is left out
constexpr float OBSTACLE_MIN_SHARE = 0.35f;
/// Steps of the scale between OBSTACLE_MIN_SHARE and the full scale of a clump in front of an object
constexpr unsigned OBSTACLE_STEPS = 24;
/// The scale a clump grows at next to an object of a kind that stands dx, dy world pixels away from the root of the
/// clump (the root minus the node of the object, dy > 0: the clump grows in front of it): clump.scale, smaller in front
/// of the object, 0 on its foot or where it would be tiny
float getScaleAtObstacle(const Clump& clump, Obstacle obstacle, float dx, float dy, Profile profile = Profile::Meadow);
/// The objects on the three corners of the triangle of a clump and the root of the clump minus each corner (dx, dy as
/// in getScaleAtObstacle; 0 where no object stands)
struct CornerObstacles
{
    std::array<Obstacle, 3> obstacles;
    std::array<float, 3> dx, dy;
    /// The same objects at the same distances, bit for bit
    bool isSame(const CornerObstacles& other) const;
};
/// The scale a clump grows at between the objects on its corners: the smallest of getScaleAtObstacle over them
float getScaleAtCorners(const Clump& clump, const CornerObstacles& corners, Profile profile = Profile::Meadow);

/// Wind: the bend of the trees of the original (8 frames per cycle; the bend of the 3D trees
/// with the harmonics 1 and 2) at the phase of a tree at node (x, y). phases: the share of the cycle of the frame for
/// the six rhythms of the trees, index (x % 2) * 3 + y % 3. Returns the sway (offset of the tip by its height)
constexpr float WIND_SWAY = 0.045f;
float getSway(const std::array<float, 6>& phases, unsigned x, unsigned y, float strength);
/// The bends of the wind of one frame for every rhythm of the trees (the phases of getSway and the offset of the node):
/// the same for all clumps of the frame, so the sway of each clump needs no sine
constexpr unsigned NUM_BENDS = 6 * 8;
using Bends = std::array<float, NUM_BENDS>;
Bends getBends(const std::array<float, 6>& phases);
/// getSway with the bends of the frame (the same value)
float getSway(const Bends& bends, unsigned x, unsigned y, float strength);
/// The rhythm of a tree at node (x, y): numerator and denominator of the 630 ms unit of the game, the offset in frames
/// (noTree::Draw with a tree type of 1)
std::array<unsigned, 3> getTreeRhythm(unsigned x, unsigned y);

/// Vertex (interleaved client array, 4 per clump): position in world pixels, position in the atlas, color (red:
/// shading of the terrain at the root, green: opacity (the share left free by the game at the root and the level of
/// detail), blue: dry share, alpha: brightness)
struct Vertex
{
    float x, y;
    float u, v;
    float r, g, b, a;
};
/// The four vertices of a clump with its root at (x, y) in world pixels, the sway of this frame, shading and opacity
void appendQuad(std::vector<Vertex>& out, const Clump& clump, float x, float y, float sway, float shade, float opacity);
/// Draw the clumps (4 vertices each, back to front as given), blended over what is drawn as the swamp plants, their
/// colors through the color matrix tone (the ground they grow on against the original, hdGround::getTone)
void draw(const graphicsMod::frame::FrameContext& context, const std::vector<Vertex>& vertices, float shadeScale,
          const std::array<float, 9>& tone, Profile profile = Profile::Meadow);
/// Draw the tint of the patches in the mean color of the clumps (getMeanClump), before the clumps: triangles of nodes
/// (indices, 3 per triangle) with per node its position in world pixels (positions: x, y), the shading of the terrain
/// and 1 where the game shows nothing there, else 0 (colors: shading, free, any; both at the given stride in bytes, the
/// free share faded per fragment as getFreeFade) and the coverage of the clumps (cover, getCoverage), times share
/// (getTintShare), its color through tone as the clumps. Drawn with the vertices of the ground decoration, no work per
/// node on the CPU
void drawTint(const graphicsMod::frame::FrameContext& context, const float* positions, const float* colors,
              unsigned stride, const std::vector<float>& cover, const std::vector<unsigned>& indices, float share,
              float shadeScale, const std::array<float, 9>& tone, Profile profile = Profile::Meadow);

/// GLSL sources (GLSL 1.20), exposed for tests and benchmarks
const char* getVertexShader();
const char* getFragmentShader();
const char* getTintFragmentShader();

/// State for status displays
struct Info
{
    unsigned stage = DEFAULT_STAGE;
    bool failed = false;
    std::string error;
    /// Last frame: clumps drawn, CPU time to build them, scale (screen pixels per world pixel)
    unsigned clumps = 0;
    double cpuMs = 0.;
    float scale = 0.f;
    /// Clumps of the whole map per stage 0 to 3 (reportMap)
    std::array<unsigned, MAX_STAGE + 1> mapClumps{};
};
Info getInfo();
void reportFrame(unsigned clumps, double cpuMs, float scale);
void reportMap(const std::array<unsigned, MAX_STAGE + 1>& clumps);

} // namespace graphicsMod::tallGrass

/// Tussocks of dry bunch grass in the wasteland (a profile of the tall grass, here with it): the pioneer vegetation of
/// volcanic land (La Geria and the lava fields of Iceland as models) instead of a green meadow, so the
/// land does not look flat. A profile of the tall grass
/// (tallGrass::Profile::Wasteland): straw yellow to ochre tussocks, larger and looser than the grass of the meadows,
/// light on the dark ash, in the wind as the trees.
///
/// Where they grow tells what happened: none at the lava and at the mud (bare and scorched, the closeness by the steps
/// over the nodes as terrainLavaGround::makeNearField), more further away, most in hollows where water and fine ash
/// gather, fewer on ridges. In patches of the large scale variation of the ground decoration (no evenly spread dots:
/// shapes large enough, not cellular or dotted).
///
/// Display only: nothing in game state, savegames, replays or network changes. Own switch "deco_wasteland_grass" in
/// the graphics mod settings, shown with the ground decoration of the wasteland; level 0 draws nothing (bit identical
/// to the look without it).
namespace graphicsMod::wastelandGrass {

/// Setting "deco_wasteland_grass": 0 off (default), 1 sparse, 2 medium, 3 dense (tallGrass::getStageFactor)
constexpr unsigned DEFAULT_STAGE = 0;
constexpr unsigned MAX_STAGE = 3;
void setStage(unsigned stage);
unsigned getStage();

/// Share of a terrain of the wasteland (S2 id) that carries tussocks: the pastures fully, the steppes less, the sandy
/// wasteland a little; none on the cobbles at the lava (0x12, terrainLavaGround) and on all other terrains
float getTerrainShare(unsigned s2Id);

/// Steps over the nodes to the nearest bare node (lava or mud around it), at most reach: bare per node of the map
/// (width x height, rows of width nodes, odd rows shifted half a node to the right, the map wraps around), as
/// terrainLavaGround::makeNearField
std::vector<uint8_t> makeSteps(unsigned width, unsigned height, const std::vector<bool>& bare, unsigned reach);
/// Nodes over which the tussocks come back away from lava and mud: none up to BARE_STEPS, all from FULL_STEPS on
constexpr float BARE_STEPS = 1.f;
constexpr float FULL_STEPS = 5.f;
constexpr unsigned REACH = 5;
float getStepsFactor(unsigned steps);

/// Hollows and ridges: the mean altitude of the six neighbours minus the altitude of the node (in altitude units of
/// the map, positive in a hollow). More tussocks in hollows, fewer on ridges: a factor from HOLLOW_LOW on a ridge to
/// HOLLOW_HIGH in a hollow (1 on flat ground), over -HOLLOW_RANGE to HOLLOW_RANGE
constexpr float HOLLOW_LOW = 0.55f;
constexpr float HOLLOW_HIGH = 1.5f;
constexpr float HOLLOW_RANGE = 2.f;
float getHollowFactor(float hollow);

/// The patch field of a node: the large scale variation (field[0]) with its large gaps filled by the fine field as
/// the meadows with deco_grass_fill 1 (tallGrass::getPatch)
float getPatch(float field0, float fine);

/// The stages let the patches grow outwards instead of thinning them out evenly (areas, not dots): the
/// value deciding the stage a tussock grows at (tallGrass::Clump::presence) from the patch field at its place (with
/// the jitter of the rim) and a random value of its own. Stage 1 only the cores of the patches, stage 3 up to their
/// ragged rims: dense from tallGrass::PATCH_LOW to PRESENCE_CORE, PRESENCE_RANDOM of it at random
constexpr float PRESENCE_CORE = 0.7f;
constexpr float PRESENCE_RANDOM = 0.2f;
float getPresence(float patch, float random);
/// Expected share of the tussocks of a node shown at a stage factor (tallGrass::getStageFactor) by its patch field:
/// the tint of the patches follows them (tallGrass::getCoverage)
float getStageShare(float patch, float stageFactor);

/// Tussocks per node: grass of the ground decoration (profile[0] of the wasteland, 0 next to water and lava), the
/// large scale variation (field), the patch field (getPatch), the steps to lava and mud (makeSteps) and the hollow
/// (getHollowFactor). No herbs
tallGrass::NodeGrass getNodeGrass(float grass, const std::array<float, 4>& field, float patch, unsigned steps,
                                  float hollow);

} // namespace graphicsMod::wastelandGrass
