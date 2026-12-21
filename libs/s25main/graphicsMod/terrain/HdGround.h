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
/// Display only: nothing in game state, savegames, replays or network changes. Game independent: the caller gives the
/// folder of the active package and a decoder for its images, the shader gets the texture of a terrain by its name.
/// Own switch "terrain_hd", level 0 is the ground as before (bit identical).
namespace graphicsMod::hdGround {

/// Key of the setting: 0 original textures, 1 the HD ground textures of the active package
constexpr const char* SWITCH_KEY = "terrain_hd";
/// True if the setting is there and on
bool isOn();

/// Texture pixels per node distance without a value in the package
constexpr float DEFAULT_PX_PER_NODE = 64.f;
/// Allowed edge lengths of a texture (powers of two)
constexpr unsigned MIN_TEXTURE_SIZE = 64;
constexpr unsigned MAX_TEXTURE_SIZE = 4096;

/// One element of the block "boden"
struct Spec
{
    std::string terrain;
    /// Path of the PNG (relative to the package as in the description)
    std::string file;
    float pxPerNode = DEFAULT_PX_PER_NODE;
    /// 0..1, see getTint
    float colorMatch = 0.f;
};
/// Elements of the block "boden" of a package description (empty without it). Throws std::runtime_error for an element
/// without terrain or file, a second element of the same terrain or a value out of range.
std::vector<Spec> parseSpecs(const boost::property_tree::ptree& description);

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

/// Texture of a terrain, uploaded with mipmaps
struct Tile
{
    unsigned texture = 0;
    unsigned size = 0;
    float pxPerNode = DEFAULT_PX_PER_NODE;
    float colorMatch = 0.f;
    std::array<float, 3> meanColor = {};
};

/// Makes the textures of the package in folder dir the current ones (dir empty: none). Reads the description and the
/// images only when dir differs from the folder of the current ones; an image that cannot be used leaves its terrain
/// original. Needs the GL context. Returns lines for the log (empty when nothing was read).
std::vector<std::string> sync(const std::string& dir, const Decoder& decode);
/// Texture of the terrain with this name in the current package, nullptr if it has none
const Tile* find(const std::string& terrain);

/// Factor per channel on the texture: its mean color moved by tile.colorMatch towards the mean color of the original
/// texture (1 without one)
std::array<float, 3> getTint(const Tile& tile, const std::optional<std::array<float, 3>>& originalMean);

/// What the terrain surface draws with: the texture and its tint
struct Paint
{
    const Tile* tile = nullptr;
    std::array<float, 3> tint = {{1.f, 1.f, 1.f}};
};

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

/// Texture unit of the HD ground texture
constexpr unsigned TEXTURE_UNIT = 8;

/// For terrainSurface::DrawScope: sets the uniforms in the current program and binds the texture. Returns false
/// (uniform uHdOn = 0) if paint is nullptr or has no tile. periodPx: period of the map in ground pixels
bool apply(unsigned program, const Paint* paint, const std::array<float, 2>& periodPx);

} // namespace graphicsMod::hdGround
