// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

/// Look of the mountain meadow of the greenland for the terrain surface shader of the graphics mod: the
/// green-grey mountain ground that can be built on, which looks pixelated next to the rest in the original texture.
///
/// The ground is the terrain "mountain meadow" of the greenland (S2 terrain 0x12, kind mountain, buildable). Its
/// texture is a dithering of three materials, one per texel: grass, warm (tan) rock and cool (slate) rock. Smoothing
/// only blurs that to a muddy average, so the new look paints the same materials at a finer scale instead: rock plates
/// (warm or cool) with a lit relief and dark joints, grass in the joints and in patches, moss on the rock next to the
/// grass. The colors are the mean colors of the three materials of the texture (makePalette) and the share of the grass
/// and of the cool rock is that of the texture, so the ground keeps its colors and stays readable as this terrain.
/// Display only. One tileable texture (two lookups at different scales, the larger one moves the grass patches so the
/// pattern does not repeat).
///
/// Game independent: the caller says which terrain is the mountain meadow and gives its palette. Own switch
/// "terrain_mountain_meadow" in the graphics mod settings, level 0 is the look as before (bit identical).
namespace graphicsMod::terrainMountainMeadow {

/// Setting "terrain_mountain_meadow": 0 as before, 1 mild, 2 medium, 3 strong
constexpr unsigned DEFAULT_LEVEL = 0;
constexpr unsigned MAX_LEVEL = 3;
void setLevel(unsigned level);
unsigned getLevel();
/// True if the look is drawn (level > 0; the terrain surface itself decides if it is shown)
bool isOn();

/// Setting "terrain_mountain_meadow_size": size of the plates and the grass patches. 0 as before, 1 to 3 smaller (the
/// edge length times 0.75, 0.55, 0.4). Only changes the texture (made again
/// once when the size changes), not the shader, so the cost is the same.
constexpr unsigned DEFAULT_SIZE = 0;
constexpr unsigned MAX_SIZE = 3;
void setSizeLevel(unsigned level);
unsigned getSizeLevel();
float sizeFactor(unsigned sizeLevel);

/// Parameters of a level, exposed for tests and the benchmark
struct Params
{
    float relief; ///< weight of the lit and shaded flanks and the joints of the plates (relative brightness)
    float moss;   ///< how much of the rock next to the grass and in spots is moss
    float source; ///< share of the (smoothed) original texture in the color
    float soft;   ///< half width of the border of the grass (in units of the priority of the grass)
};
Params getParams(unsigned level);

/// Colors of the materials of the texture and their shares
struct Palette
{
    std::array<float, 3> grass; ///< mean color of the grass texels (0..1)
    std::array<float, 3> warm;  ///< mean color of the warm rock texels
    std::array<float, 3> cool;  ///< mean color of the cool rock texels
    float grassShare;           ///< share of grass among the texels
    float coolShare;            ///< share of cool rock among the rock texels
};
/// Palette from the texels of the texture (RGBA, 8 bit; texels with alpha 0 are skipped): grass where green is clearly
/// above red and blue, cool rock where blue is not below red, warm rock otherwise. nullopt without texels; a material
/// without texels takes the mean color of all.
std::optional<Palette> makePalette(const std::vector<uint8_t>& rgba);
/// The same from a GL texture (read back once when the terrain is built)
std::optional<Palette> readPalette(unsigned texture);

/// True for the terrain this look applies to: the mountain meadow of the greenland (not winter, not wasteland)
bool isMeadowTerrain(bool winter, unsigned landscapeS2Id, uint8_t s2Id);

/// Texture of the look (tileable, TEXTURE_SIZE texels of TEXEL_PX ground pixels in the fine lookup), RGBA: r tone of
/// the plate (uniform in [0, 1) per plate, cool below the cool share), g relief (0.5 flat: lit and shaded flanks, dark
/// joints, a little brightness per plate; mean 0.5), b priority of the grass (high in the joints and in patches,
/// equalized: uniform in [0, 1]), a smooth noise (equalized). All mipmap levels.
constexpr unsigned TEXTURE_SIZE = 512;
constexpr unsigned PLATES_PER_SIDE = 20;
constexpr float TEXEL_PX = 0.5f;
/// Size of a texel of the coarse lookup (moves the grass patches) in ground pixels
constexpr float COARSE_TEXEL_PX = 2.1f;
std::vector<std::vector<uint8_t>> makeTexture(unsigned size = TEXTURE_SIZE, unsigned sizeLevel = 0);
/// Matrix (row major) from the ground position to the uv of the fine (0) or the coarse (1) lookup: whole repeats over
/// one period of the map, so the look stays continuous where the map wraps
std::array<float, 4> getUv(unsigned lookup, const std::array<float, 2>& periodPx);

/// GLSL 1.20: uniforms and vec3 terrainMountainMeadow(vec3 texColor, vec2 ground), the color of the ground before the
/// shading; placed in the fragment shader of the terrain surface before main
const char* getGlsl();

/// Texture unit of the look while the mountain meadow is drawn (the unit of the noise of the mountain and the snow,
/// which are not drawn on this terrain)
constexpr unsigned TEXTURE_UNIT = 5;

/// For terrainSurface::DrawScope: sets the uniforms of the look in the current program (locations by name) and binds
/// the texture. Returns false (uniform uMeadowOn = 0) if off or palette is nullptr (not this terrain, or its edges).
/// periodPx: period of the map in ground pixels (as the noise of the surface)
bool apply(unsigned program, const Palette* palette, const std::array<float, 2>& periodPx);

} // namespace graphicsMod::terrainMountainMeadow
