// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "TerrainDetail.h"
#include "TerrainMountain.h"
#include "TerrainMountainMeadow.h"
#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace graphicsMod::frame {
struct FrameContext;
}
namespace graphicsMod::hdGround {
struct Paint;
}

/// Terrain surface of the graphics mod: land terrain is drawn with a GLSL shader that adds large scale variation
/// (lighter, darker and yellowish patches a few nodes apart, from noise in world coordinates) and blends neighbouring
/// terrains softly with a noise mask across the triangle edges instead of the hard edge textures.
///
/// Display only: nothing in game state, savegames, replays or network changes. Like the water surface it belongs to
/// the world look and is shown only while the world look is shown (the look key switches both,
/// FrameContext::isLookActive), and while its own switch (terrain in the graphics mod settings) is on. Without it, when
/// the OpenGL driver lacks shaders or when built without the CMake option RTTR_TERRAIN_SHADER, terrain is drawn as
/// before.
///
/// Game independent: the terrain renderer provides the triangles (2 per map node as in TerrainRenderer), an id of the
/// terrain of each triangle, which terrains blend softly and the material of each terrain. The shader reads the vertex
/// position (world pixels), the vertex color (shading, fog of war), the texture on unit 0 and, for the soft
/// transitions, the attributes on texture unit 1 and the alpha of the vertex color (see OverlayVertex).
namespace graphicsMod::terrainSurface {

/// Switch of the graphics mod (setting "terrain"), default on
void setEnabled(bool enabled);
bool isEnabled();
/// Large scale variation (setting "terrain_variation"): 0 none, 1 subtle, 2 stronger
constexpr unsigned DEFAULT_VARIATION = 1;
constexpr unsigned MAX_VARIATION = 2;
void setVariation(unsigned variation);
unsigned getVariation();
/// Transitions between terrains (setting "terrain_blend"): 0 original edge textures, 1 soft noise mask between the land
/// that can be built on or mined, 2 also soft beaches (desert close to water) and the soft edge of the water on the
/// land (waterSurface::ShoreEdge, drawn with the water surface)
constexpr unsigned DEFAULT_BLEND = 2;
constexpr unsigned MAX_BLEND = 2;
constexpr unsigned BLEND_COAST = 2;
void setBlend(unsigned blend);
unsigned getBlend();
/// Material of the ice (Material::Ice), on by default. Off, ice is drawn as land (variation only): the base of
/// measurements of cut lines in winter scenes, so the material of the ice does not count as a transition.
/// Only for development (control channel), not a setting.
void setIceMaterial(bool on);
bool isIceMaterialOn();
/// Border of the ground that can only be walked on (setting "terrain_desert_edge"; desert, the walkable wasteland,
/// ice): 0 its triangle edges with the edge textures as before, 1 to 3 soft like the other ground (the
/// game shows where to build with the space key), the border narrower than theirs: 1 about a quarter of a triangle, 2
/// half, 3 as wide as theirs. Only with the soft transitions (terrain_blend > 0)
constexpr unsigned MAX_DESERT_EDGE = 3;
void setDesertEdge(unsigned level);
unsigned getDesertEdge();
/// Bank between land and ice (setting "terrain_ice_rim"): the border of the ice one screen pixel wide and
/// the ice along it shaded where the land lies towards the sun (graphicsMod::frame::getSun). widthPx: width of the
/// shade in world pixels ("terrain_ice_rim_px" at the measured sun, longer with a lower one by
/// frame::getSunLengthScale; 0: off, the border as the other ground), shade: darkening of the ice at the border
/// ("terrain_ice_rim_shade", 0..1)
struct IceRim
{
    float widthPx;
    float shade;
};
IceRim getIceRim();
/// Shift of the mipmap level of the HD ground textures in levels (setting "terrain_hd_mip_bias_percent"; negative
/// sharper, 0 the level the driver picks)
float getHdMipBias();
/// Factor of the noise amplitude and the half width of the border of these terrains at a level (1 at level 0 and 3).
/// Beaches keep their border (the shader fades the factor to 1 with their beach attribute)
float getDesertEdgeNarrowing(unsigned level);
/// True if built with RTTR_TERRAIN_SHADER
bool isAvailable();
/// True if terrain drawn now uses the shader: available, switched on, the world look applies (see above) and the
/// shader did not fail so far
bool isShown(const graphicsMod::frame::FrameContext& context);
/// True if the soft transitions are drawn now (shown and terrain_blend > 0): the caller leaves out the edge textures
/// between two soft terrains and draws the overlays
bool isBlendShown(const graphicsMod::frame::FrameContext& context);
/// True if also beaches and the edge of the water are soft now (shown and terrain_blend >= BLEND_COAST)
bool isCoastShown(const graphicsMod::frame::FrameContext& context);

/// Material of a terrain: sets how strongly and in which way it varies
enum class Material : uint8_t
{
    Plain,    ///< drawn with the shader, but without variation (e.g. terrain the shader should not tint)
    Land,     ///< meadow, steppe, swamp...: lighter, darker and dry (yellowish) patches
    Sand,     ///< desert and beach (land only walked on): no large scale variation
    Mountain, ///< rock: lighter and darker, a little warm
    Snow,     ///< only slightly lighter and darker
    Ice       ///< frozen water: texture structure, fine noise, frost grain, a matte sheen, no dry tint
};

/// Parameters of the variation of a material at a variation level, exposed for tests
struct MaterialParams
{
    float brightness; ///< relative change of the brightness at the extremes of the noise (+-)
    float dryness;    ///< weight of the yellowish tint in dry patches (0..1)
    float ice;        ///< strength of the material of ice: sheen, noise, grain (0..1)
};
MaterialParams getMaterialParams(Material material, unsigned variation);

/// Noise layer on a rotated lattice that still wraps around with the map: lattice coordinates are q = B * p with
/// p = ground / period * cells and an integer matrix B (a rotation times sqrt(det)); the hash of a lattice point is
/// taken modulo the lattice B * cells, so the noise repeats after one map period in both directions.
struct NoiseLayer
{
    float cellSize;             ///< size of a noise cell in ground pixels
    std::array<int, 4> lattice; ///< B = ((a, b), (c, d)), row major
};
constexpr unsigned NUM_NOISE_LAYERS = 10;
const std::array<NoiseLayer, NUM_NOISE_LAYERS>& getNoiseLayers();
/// Determinant of the lattice matrix of a layer (> 0)
int getDeterminant(const NoiseLayer& layer);
/// Angle of the lattice against the map axes in degrees
float getAngle(const NoiseLayer& layer);
/// Number of periods of p across one map period (at least 1): cell size in ground pixels ~ layer.cellSize
std::array<float, 2> getCells(const NoiseLayer& layer, const std::array<float, 2>& periodPx);
/// Noise of a layer as the shader computes it (value noise in [-1, 1]), for tests
float evalNoise(const NoiseLayer& layer, const std::array<float, 2>& cells, const std::array<float, 2>& periodPx,
                float groundX, float groundY);

/// Soft transitions between terrains. Map nodes are laid out as in RttR: rows of width nodes, odd rows shifted half a
/// node to the right. Triangle 2*i of node i has the corners (node, south west, south east), triangle 2*i+1 (node,
/// south east, east).
///
/// Every soft terrain X gets a weight per node: its share of the soft triangles around the node (triangles of terrains
/// that keep their edges do not count), and a weight per edge: its share of the soft triangles on both sides of the
/// edge. Interpolated quadratically over the triangle (P2: the node weights at the corners, the edge weights at the
/// middle of the edges) this is continuous across all edges, and an edge between two triangles of the same terrain
/// stays that terrain in its middle (with linear node weights alone such an edge showed a seam of the terrain around
/// its end nodes, e.g. sand lines between meadow triangles).
///
/// Terrains that look alike form a family (e.g. the meadows, given by the caller): families compete as a whole, so
/// several meadows around a node do not lose against one other terrain there. The soft terrains at the corners of a
/// triangle are drawn as layers by their order, then by family, then by id. A family F covers the families below with
/// c = smoothstep(W_F / C_F + noise), where W_F is the weight of the family and C_F the sum of the weights of it and
/// the families below; within a family the terrains share linearly by their weights. The coverage of the layer of
/// terrain X (weight w, S the sum of the weights of X and the members of its family below it) is then
/// w c / (W_F (1 - c) + S c) (see getLayerAlpha). A family covers fully where the lower ones are missing. The coverages
/// depend only on the nodes, the edges and the world position, not on the triangle, so both sides of every edge show
/// the same (with three or more terrains and next to terrains that keep their edges, too) and the border meanders
/// around the triangle edges. A triangle draws its own terrain first and gets an overlay for every present terrain, its
/// own too, except the lowest if that is its own. Triangles of a family that is rare around them (single triangles,
/// narrow tips) keep their terrain in the middle (lonely), so no terrain disappears.
/// Order of the layers of the soft transitions (the order of Transitions::build, drawn from the lowest): the land, the
/// snow and the ground only walked on above it, the ice above all land and the water of the coast on top. The ice is
/// the top layer of the land because its overlays are drawn after those of the land
enum class SoftLayer : uint8_t
{
    Land,
    AboveLand,
    Ice,
    Water
};

class Transitions
{
public:
    struct Overlay
    {
        uint16_t terrain;            ///< terrain X drawn on top
        std::array<float, 3> value;  ///< weight of X per corner
        std::array<float, 3> below;  ///< sum of the weights of X and the members of its family below it per corner
        std::array<float, 3> family; ///< weight of the family of X per corner
        std::array<float, 3> total;  ///< sum of the weights of the family of X and the families below it per corner
        /// The same in the middle of the edge opposite corner i
        std::array<float, 3> valueEdge, belowEdge, familyEdge, totalEdge;
        float keep; ///< -1..1: how strongly the family of X is kept in (> 0) or out of (< 0) the middle
    };

    /// terrain[t]: id of the terrain of triangle t, size 2 * width * height. soft[id]: the terrain blends softly with
    /// other soft terrains (ids beyond the size are not soft). softTriangles (optional, one per triangle): further
    /// triangles that blend softly although their terrain does not (e.g. a beach: desert close to water). top
    /// order (optional, per id, default 0): layers of a higher order are drawn after those of a lower one (e.g. the
    /// water of the coast last, which has its own shader); the caller draws the overlays by order, then by id. group
    /// (optional, per id, default 0): a triangle whose terrain has a group > 0 only gets the layers of its own group
    /// and of group 0, so terrains of different groups do not blend into each other's triangles and their border stays
    /// on the triangle edges (e.g. ice and land, both soft towards the water of group 0). family (optional, per id,
    /// default the id itself): terrains of the same family look alike and share linearly (see above); a family must not
    /// span orders or groups
    void build(unsigned width, unsigned height, const std::vector<uint16_t>& terrain, const std::vector<bool>& soft,
               const std::vector<bool>& softTriangles = std::vector<bool>(),
               const std::vector<uint8_t>& order = std::vector<uint8_t>(),
               const std::vector<uint8_t>& group = std::vector<uint8_t>(),
               const std::vector<uint16_t>& family = std::vector<uint16_t>());
    /// Overlays of triangle t (empty range if none)
    std::pair<const Overlay*, const Overlay*> getOverlays(unsigned triangle) const;
    /// True if both terrains are soft (by their id)
    bool isSoftPair(uint16_t a, uint16_t b) const;
    /// True if the edge textures between these two neighbouring triangles are replaced by the soft transition
    bool isSoftEdge(unsigned triangleA, unsigned triangleB) const;
    bool isSoftTriangle(unsigned triangle) const;
    /// Weight of terrain id at a node (share of the soft triangles around it), for tests
    float getWeight(unsigned x, unsigned y, uint16_t id) const;
    size_t getNumOverlays() const { return overlays_.size(); }
    unsigned getWidth() const { return width_; }
    unsigned getHeight() const { return height_; }

    /// Triangle on the other side of the edge opposite corner i of triangle t
    unsigned getAcross(unsigned triangle, unsigned corner) const;

private:
    std::array<unsigned, 6> around(unsigned node) const;
    float weightOf(unsigned node, uint16_t id) const;
    /// Weight of all terrains of a family (familyOf) at a node, in the middle of the edge opposite corner i of t
    float familyWeightOf(unsigned node, uint16_t fam) const;
    float edgeWeightOf(unsigned triangle, unsigned corner, uint16_t id, bool isFamily) const;
    uint16_t familyOf(uint16_t id) const { return id < family_.size() ? family_[id] : id; }
    std::vector<uint16_t> family_;
    unsigned width_ = 0, height_ = 0;
    std::vector<uint16_t> terrain_;
    std::vector<bool> soft_;
    std::vector<bool> softTriangle_;
    std::vector<unsigned> first_; ///< per triangle the index of its first overlay, one more at the end
    std::vector<Overlay> overlays_;
};

/// Corner indices of triangle t (node indices), as described above; exposed for tests
std::array<unsigned, 3> getCorners(unsigned width, unsigned height, unsigned triangle);

/// Coverage of the layer of an overlay at a point of its triangle (bary: barycentric coordinates per corner) for a
/// noise value n in [-1, 1]: what the shader computes (amplitude of the noise, half width of the soft border), exposed
/// for tests
float getLayerAlpha(const Transitions::Overlay& overlay, const std::array<float, 3>& bary, float n, float amplitude,
                    float softness);
/// Weight in the middle of an edge from the share of the triangles on both sides (edge) and the mean of its end nodes:
/// moved from the mean towards the share only up to 0.9 (down to 0.1). An edge between two triangles of a terrain keeps
/// it in its middle where its end nodes have little of it (a seam there otherwise), but at a straight border the
/// weight rises less steeply, so the noise still moves the border off the node row (with the full share of 1 on the
/// edges beside the border it rose three times as fast there as linear: straight cut lines)
float limitEdgeWeight(float edge, float meanOfEnds);
/// Quadratic (P2) interpolation of corner values and values in the middle of the edges (opposite corner i)
float interpolateP2(const std::array<float, 3>& corner, const std::array<float, 3>& edge,
                    const std::array<float, 3>& bary);
/// Noise amplitude and half width of the soft border of the transitions (sharp: without noise)
float getMaskAmplitude(bool sharp);
float getMaskSoftness(bool sharp);

/// Vertex of an overlay triangle (interleaved client array): position in world pixels, texture coordinates of the
/// terrain on top, vertex color with keep as alpha (-1..1 as 0..1), and the attributes of the transition: on texture
/// unit 1 the corner values (value, below, family, total), on units 2 to 5 the quadratic parts of value, below, family
/// and total (per edge opposite corner i: its value minus the mean of its end corners, the same at all corners), with
/// the barycentric coordinates in the 4th component of units 2 and 3, the beach (appendOverlay) in that of unit 4 and
/// the border of the rock in that of unit 5
struct OverlayVertex
{
    float x, y;
    float u, v;
    float r, g, b, keep;
    float value, below, family, total;
    std::array<float, 3> bumpValue;
    float bary0;
    std::array<float, 3> bumpBelow;
    float bary1;
    std::array<float, 3> bumpFamily;
    float beach;
    std::array<float, 3> bumpTotal;
    float rock; ///< border of the rock (appendOverlay, 4th component of unit 5)
    float calm; ///< calm attribute of the fine detail (terrainDetail::CalmScope; own pointer, unit CALM_UNIT)
    /// Field of the mountain look (terrainMountain::NodeField; own pointer, unit ATTRIBUTE_UNIT)
    std::array<float, 4> mount;
};
/// Append the 3 vertices of an overlay triangle: positions, texture coordinates and colors per corner. beach per corner
/// (0..1, on unit 4 as 4th component): the transition is a beach (sand next to the land close to water), its
/// border gets wider with single tufts of the land on the
/// sand and flecks of sand in the land, its middle stays where it is. rock per corner (0..1, on unit 5 as 4th
/// component): the border of the rock to the land around it (mountainLook seam), a little wider with patches of the
/// land on the rock and flecks of rock on the land
void appendOverlay(std::vector<OverlayVertex>& out, const Transitions::Overlay& overlay,
                   const std::array<std::array<float, 2>, 3>& pos, const std::array<std::array<float, 2>, 3>& tex,
                   const std::array<std::array<float, 3>, 3>& color,
                   const std::array<float, 3>& beach = std::array<float, 3>{{0.f, 0.f, 0.f}},
                   const std::array<float, 3>& calm = std::array<float, 3>{{0.f, 0.f, 0.f}},
                   const std::array<std::array<float, 4>, 3>& mount = {},
                   const std::array<float, 3>& rock = std::array<float, 3>{{0.f, 0.f, 0.f}});

/// GLSL sources (GLSL 1.20), exposed for tests and benchmarks
const char* getVertexShader();
const char* getFragmentShader();

/// State for status displays
struct Info
{
    bool available = false;
    bool enabled = false;
    unsigned variation = DEFAULT_VARIATION;
    unsigned blend = DEFAULT_BLEND;
    /// The shader could not be set up with this driver (terrain is drawn as before), see error
    bool failed = false;
    std::string error;
};
Info getInfo();

/// While it exists, terrain drawn uses the shader (inactive when not shown, see above).
/// Needs the vertex arrays of the terrain bound (position, texture coordinates, color) and the texture on unit 0.
/// Binds its own program and restores the fixed function pipeline when it ends.
class DrawScope
{
public:
    /// periodPx: size of the map in world pixels (it wraps around), shadeScale: factor of the vertex colors as in the
    /// fixed function path (GL_RGB_SCALE). edges: what is drawn are the edge textures of the terrain (ice keeps them as
    /// before, without the lighter color and the glints of the ice surface). detail: the kind of fine detail of the
    /// ground drawn on it (terrainDetail, only while its level is above 0), textureExtent: largest texture coordinates
    /// of the terrain in its texture (terrainDetail::apply: smooth magnification; not for edges). mountain: the mean
    /// color of the snow (terrainSnow; the caller binds the field per vertex, terrainMountain::AttributeScope).
    /// lavaGround: the terrain is the cobble ground at the lava (terrainLavaGround). meadow: the palette of the
    /// mountain meadow if the terrain is it (terrainMountainMeadow; nullptr: not this terrain). hd: the HD ground
    /// texture of the terrain (hdGround; nullptr: its original texture): it replaces the texture and the looks above
    /// that change it (fine detail, snow, cobble ground, mountain meadow); on edges the colors, the alpha of the edge
    /// texture keeps their shape
    DrawScope(const graphicsMod::frame::FrameContext& context, Material material, const std::array<float, 2>& periodPx,
              float shadeScale, bool edges = false, terrainDetail::Kind detail = terrainDetail::Kind::None,
              const std::array<float, 2>& textureExtent = std::array<float, 2>{{0.f, 0.f}},
              const terrainMountain::Look& mountain = terrainMountain::Look(), bool lavaGround = false,
              const terrainMountainMeadow::Palette* meadow = nullptr, const hdGround::Paint* hd = nullptr);
    ~DrawScope();
    DrawScope(const DrawScope&) = delete;
    DrawScope& operator=(const DrawScope&) = delete;

    bool isActive() const { return active_; }
    /// Draw overlay triangles (the texture of their terrain bound on unit 0) with the mask of the soft transition.
    /// sharp: the border follows the line of equal weights without noise (the same for all overlays of a terrain).
    /// narrowing: factor of the noise amplitude and the half width of the border, not on beaches
    /// (getDesertEdgeNarrowing). Sets its own client arrays: the caller sets its vertex arrays again afterwards.
    void drawOverlays(const std::vector<OverlayVertex>& vertices, bool sharp = false, float narrowing = 1.f) const;
    /// The same from a buffer object of overlay vertices (one after the other from its start): the runs of vertices
    /// firsts/counts, drawn as one glDrawArrays each in this order
    void drawOverlays(unsigned buffer, const std::vector<int>& firsts, const std::vector<int>& counts,
                      bool sharp = false, float narrowing = 1.f) const;

private:
    /// Sets the vertex arrays of the overlays (base: the address of the first vertex, or 0 in the bound buffer object),
    /// calls draw and resets the arrays
    template<class T_Draw>
    void drawOverlayArrays(const char* base, bool sharp, float narrowing, const T_Draw& draw) const;

    bool active_;
};

} // namespace graphicsMod::terrainSurface
