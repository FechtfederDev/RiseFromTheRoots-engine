// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <boost/property_tree/ptree_fwd.hpp>
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

/// HD ground textures of the graphics mod: a terrain can get a large tileable texture from the active HD package
/// instead of its small original texture. The terrain surface shader samples it in world coordinates (not per
/// triangle, so no triangle pattern shows) on a lattice of cells with a random offset per cell corner, blended with
/// weights that keep the contrast of the texture (no repetition and no blur where the cells meet). Mipmaps keep it calm
/// zoomed out. Shading, variation and the soft transitions stay as with the original texture; the fine detail of the
/// ground is not drawn on such a terrain.
///
/// The package lists the textures in the optional block "boden" of its description hd.json, one element per terrain:
/// "terrain" (name of the terrain in the game data, e.g. gl_meadow1), "datei" (PNG relative to the package, square,
/// edge a power of two), "px_pro_knoten" (texture pixels per node distance, DEFAULT_PX_PER_NODE without it) and
/// "farbangleich" (0..1: how far the mean color is moved to that of the original texture, 0 without it). A terrain
/// without an element keeps its original texture.
///
/// Materials: the optional block "boden_materialien" names tileable textures by name ("datei", "px_pro_knoten"), color
/// with the light baked in RGB and the height in A. An element of "boden" with "mischung" (lead per material name)
/// blends up to MAX_MATERIALS of them in the shader instead of showing its texture: per pixel each material gets its
/// lead, plus "vielfalt" times a noise of its own over the map (getWeightMap) and "hoehenblende" times its height
/// against its mean height; the materials within "kante" of the highest value are blended by their distance to it
/// (the grass grows over the soil along its own relief). The texture "datei" stays the fallback (Source::Texture).
///
/// Lava with stones: the optional block "boden_lava" lists textures of the stones per lava terrain like "boden"
/// ("terrain", "datei", "px_pro_knoten"): the color of the stones in RGB, their cover in A (1 stone, 0 lava). The lava
/// surface samples it in world coordinates instead of the stones of the original texture.
///
/// Display only: nothing in game state, savegames, replays or network changes. Game independent: the caller gives the
/// folder of the package chosen for the ground (hdAssets::selectGroundPackage) and a decoder for its images, the shader
/// gets the texture of a terrain by its name. Without a package the ground is as before (bit identical).
namespace graphicsMod::hdGround {

/// Texture pixels per node distance without a value in the package
constexpr float DEFAULT_PX_PER_NODE = 64.f;
/// Allowed edge lengths of a texture (powers of two)
constexpr unsigned MIN_TEXTURE_SIZE = 64;
constexpr unsigned MAX_TEXTURE_SIZE = 4096;

/// Most materials one terrain blends (the shader samples each of them)
constexpr unsigned MAX_MATERIALS = 4;
/// Largest value of "vielfalt", "kante" and "hoehenblende" (in standard deviations of the noise)
constexpr float MAX_BLEND_VALUE = 4.f;

/// Lead of a material in the blend of a terrain (in standard deviations of the noise of the weight map)
struct MaterialLead
{
    std::string material;
    float lead = 0.f;
};

/// One element of the block "boden"
struct Spec
{
    std::string terrain;
    /// Path of the PNG (relative to the package as in the description)
    std::string file;
    float pxPerNode = DEFAULT_PX_PER_NODE;
    /// 0..1, see getTint
    float colorMatch = 0.f;
    /// Materials to blend, at most MAX_MATERIALS with the highest leads ("mischung"; empty: the texture)
    std::vector<MaterialLead> mix;
    /// Amplitude of the noise per material ("vielfalt"), width of the blend ("kante"), weight of the height of the
    /// materials ("hoehenblende")
    float variety = 0.f;
    float edge = 0.1f;
    float heightBlend = 0.f;
};
/// Elements of the block "boden" of a package description (empty without it). Throws std::runtime_error for an element
/// without terrain or file, a second element of the same terrain or a value out of range.
std::vector<Spec> parseSpecs(const boost::property_tree::ptree& description);

/// Elements of the block "boden_lava" (empty without it); of an element only terrain, file and pxPerNode. Throws
/// std::runtime_error as parseSpecs.
std::vector<Spec> parseLavaSpecs(const boost::property_tree::ptree& description);

/// One element of the block "boden_materialien"
struct MaterialSpec
{
    std::string name;
    std::string file;
    float pxPerNode = DEFAULT_PX_PER_NODE;
};
/// Elements of the block "boden_materialien" (empty without it). Throws std::runtime_error for an element without
/// file or a value out of range.
std::vector<MaterialSpec> parseMaterialSpecs(const boost::property_tree::ptree& description);

/// Decoded image: BGRA, 8 bit per channel, rows from the top
struct Image
{
    unsigned width = 0, height = 0;
    std::vector<uint8_t> bgra;
};
/// Decodes the image file at a path, throws std::runtime_error on errors
using Decoder = std::function<Image(const std::string& path)>;
/// True for a size the shader can tile: square, edge a power of two in [MIN_TEXTURE_SIZE, MAX_TEXTURE_SIZE]
bool isValidSize(unsigned width, unsigned height);
/// Mean color (RGB 0..1) of an image
std::array<float, 3> getMeanColor(const Image& image);

/// Texture of a material, uploaded with mipmaps and anisotropic filtering where the driver has it
struct Material
{
    unsigned texture = 0;
    unsigned size = 0;
    float pxPerNode = DEFAULT_PX_PER_NODE;
    /// Mean color (RGB 0..1) and mean height (A 0..1)
    std::array<float, 4> mean = {};
};

/// Ground of a terrain: its texture (uploaded as a Material) or a blend of materials
struct Tile
{
    /// The texture (texture 0 when the materials are blended)
    unsigned texture = 0;
    unsigned size = 0;
    float pxPerNode = DEFAULT_PX_PER_NODE;
    float colorMatch = 0.f;
    /// Mean color of the ground (of the blend: the materials by their expected shares, getBlendShares)
    std::array<float, 3> meanColor = {};
    /// The blended materials and their leads, the first numMaterials used
    std::array<const Material*, MAX_MATERIALS> materials = {};
    std::array<float, MAX_MATERIALS> leads = {};
    unsigned numMaterials = 0;
    float variety = 0.f, edge = 0.f, heightBlend = 0.f;
};

/// What the ground of a terrain with materials is drawn from
enum class Source
{
    /// The texture of the terrain (one texture per terrain, the cheaper one)
    Texture,
    /// The blend of its materials
    Materials
};

/// Makes the textures of the package in folder dir the current ones for the terrains of the map with these names (dir
/// empty: none). Reads the description and the images only when dir, terrains or source differ from the current ones,
/// and only for these terrains (with the stones of their lava), each image once however many terrains and materials
/// use it; a terrain is blended if source is Materials, it has a mix and all of its materials could be read, else it
/// shows its texture; an image that cannot be used leaves its terrain original. Needs the GL context. Returns lines
/// for the log (empty when nothing was read).
std::vector<std::string> sync(const std::string& dir, const Decoder& decode, const std::vector<std::string>& terrains,
                              Source source = Source::Materials);
/// Texture of the terrain with this name in the current package, nullptr if it has none
const Tile* find(const std::string& terrain);
/// Texture of the stones of the lava terrain with this name in the current package (block "boden_lava"), nullptr if
/// it has none
const Tile* findLava(const std::string& terrain);

/// Factor per channel on the texture: its mean color moved by colorMatch (0..1, the package says tile.colorMatch)
/// towards the mean color of the original texture (1 without one)
std::array<float, 3> getTint(const Tile& tile, const std::optional<std::array<float, 3>>& originalMean,
                             float colorMatch);

/// What a ground shows with grass that is the grass of another terrain (worldLook::getGrassMix). Such a ground takes
/// the tint of that terrain and the tint moves only its grass (where green is above red and blue)
enum class GrassMix : uint8_t
{
    /// A ground of its own: the tint moves the whole texture
    None,
    /// Grass on sand, the sand makes most of the ground and keeps the color of the sand next to it
    OnSand,
    /// Grass with flowers, the flowers keep their colors
    WithFlowers
};

/// What the terrain surface draws with: the texture and its tint
struct Paint
{
    const Tile* tile = nullptr;
    std::array<float, 3> tint = {{1.f, 1.f, 1.f}};
    GrassMix grassMix = GrassMix::None;
};

/// Range of the brightness and the saturation of getTone
constexpr float MIN_TONE = 0.5f;
constexpr float MAX_TONE = 2.f;
/// Color matrix (colorMatrix::makeToneMatrix) for what grows on the ground in the colors of the original: the luma and
/// the chroma of the mean color of the original texture changed as in the mean color the ground is drawn in (the tile
/// with its tint, without it for grass on sand, as the sand makes most of such a ground); the identity without a
/// tile or an original mean color. Luma and chroma only, as a factor per channel would blow up the channels the
/// original hardly has (the blue of the meadows)
std::array<float, 9> getTone(const Paint& paint, const std::optional<std::array<float, 3>>& originalMean);

/// Expected share of each material in the blend of a terrain over the map (height left out), for its mean color
std::array<float, MAX_MATERIALS> getBlendShares(const std::array<float, MAX_MATERIALS>& leads, unsigned numMaterials,
                                                float variety, float edge);

/// The noise of the weight map over one period of the map (ground pixels): RGBA, one channel per material slot, each
/// with mean 0 and standard deviation 1 over the map, mapped from -WEIGHT_RANGE..WEIGHT_RANGE to 0..255, width x
/// height texels (getWeightMapSize). Read with linear filtering and repeat at ground / period.
std::vector<uint8_t> getWeightMap(const std::array<float, 2>& periodPx, unsigned width, unsigned height);
/// Largest absolute value of the noise the weight map keeps
constexpr float WEIGHT_RANGE = 3.f;
/// Texels of the weight map over one period of the map (about WEIGHT_TEXELS_PER_NODE per node distance)
std::array<unsigned, 2> getWeightMapSize(const std::array<float, 2>& periodPx);

/// Mapping of the ground position (world pixels, y on the ground plane as the noise of the terrain surface) to the
/// texture and to the lattice of the cells, both repeating a whole number of times over one period of the map, so the
/// ground stays continuous where the map wraps
struct Lattice
{
    /// Ground position -> uv of the texture (row major 2 x 2)
    std::array<float, 4> uv;
    /// Ground position -> cell coordinates (row major 2 x 2): corners of the cells at whole numbers, each cell split
    /// into two triangles along its diagonal from (1, 0) to (0, 1)
    std::array<float, 4> cell;
    /// Cells over one period of the map: the period is (cellsX, 0) and (-cellsY / 2, cellsY) in cell coordinates
    unsigned cellsX = 1, cellsY = 2;
};
/// Edge of a cell as a share of the edge of a tile of the texture
constexpr float CELL_PER_TILE = 0.5f;
Lattice getLattice(float pxPerNode, unsigned textureSize, const std::array<float, 2>& periodPx);
/// The corner of the cells at (x, y) wrapped into one period of the map (Lattice::cellsX, cellsY), as the shader takes
/// it for its random offset
std::array<int, 2> wrapCorner(int x, int y, const Lattice& lattice);

/// GLSL 1.20: uniforms and vec3 terrainHdGround(vec2 ground), the color of the ground before the shading; placed in
/// the fragment shader of the terrain surface before main
const char* getGlsl();

/// Texture units of the HD ground texture, of the first material (the others follow) and of the weight map
constexpr unsigned TEXTURE_UNIT = 8;
constexpr unsigned MATERIAL_UNIT = TEXTURE_UNIT + 1;
constexpr unsigned WEIGHT_UNIT = MATERIAL_UNIT + MAX_MATERIALS;

/// For terrainSurface::DrawScope: sets the uniforms in the current program and binds the texture. Returns false
/// (uniform uHdOn = 0) if paint is nullptr or has no tile. periodPx: period of the map in ground pixels; mipBias: shift
/// of the mipmap level of the lookups in levels (negative sharper, 0 the level the driver picks)
bool apply(unsigned program, const Paint* paint, const std::array<float, 2>& periodPx, float mipBias);

} // namespace graphicsMod::hdGround
