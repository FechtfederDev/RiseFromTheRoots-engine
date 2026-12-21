// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <cstdint>
#include <vector>

/// Look of the snow for the terrain surface shader of the graphics mod: instead of the
/// pixelated, hard original textures the snow fields blend softly into the landscape and look like snow.
///
/// Snow is the terrain of kind "snow" (the snow of the greenland, unreachable; the snow of the winter, buildable). The
/// new look has three parts, all display only:
///  - soft transitions: the snow joins the terrains that blend softly (meadow, mountain, tundra...) like them, as the
///    top layer, with a wider, drifting border instead of the hard edge textures (the snow of the greenland is neither
///    buildable nor mineable, so it kept its edges until now)
///  - material: the color from the mean color of the texture (the dithering of the original only a little), a fine
///    grain, soft drifts lit from the side of the light of the look and a cool tint in the hollows
///  - light: the slope light of the mountain look (terrainMountain::Field, built for the whole map) in a mild share,
///    warm light and blue shade
///
/// Game independent like terrainMountain: the caller says which terrains are snow, their mean color and the field per
/// vertex. Own switch "snow" in the graphics mod settings.
namespace graphicsMod::terrainSnow {

/// Setting "snow": 0 the original snow (textures, hard edges), 1 soft transitions and the color without the dithering
/// of the texture, 2 that and grain, drifts and cool hollows (level of the F4 toggle; the setting defaults to 0), 3
/// stronger
constexpr unsigned DEFAULT_LEVEL = 2;
constexpr unsigned MAX_LEVEL = 3;
void setLevel(unsigned level);
unsigned getLevel();
/// True if the snow is drawn with the new look (level > 0; the terrain surface itself decides if it is shown)
bool isOn();

/// Parameters of a level, exposed for tests and the benchmark
struct Params
{
    float grain;     ///< amplitude of the fine grain (relative brightness)
    float drift;     ///< amplitude of the lit and dark flanks of the drifts
    float hollow;    ///< how far the hollows go towards the cool tint (0..1)
    float light;     ///< share of the slope light of the field in the shading (0: the shading of the original)
    float source;    ///< share of the original texture in the color (the rest: its mean color)
    float softness;  ///< factor on the half width of the soft border of the snow layer
    float edgeNoise; ///< extra shift of the border by a coarse noise (the border drifts)
};
Params getParams(unsigned level);

/// GLSL 1.20: uniforms and vec3 terrainSnow(vec3 texColor, vec2 ground, float light), the color of the snow before the
/// shading (vMount: the field of the vertex shader, declared by terrainMountain::getGlsl); placed in the fragment
/// shader of the terrain surface after the code of the mountain look, before main
const char* getGlsl();

/// Noise of the look as a tileable texture (RGBA, NOISE_TEXTURE_SIZE texels of about one ground pixel): r value noise
/// of about 46 ground pixels per cell, g of about 17, b the grain (a value per texel, mipmaps average it away zoomed
/// out), a the slope of soft drifts (waves stretched along the wind, 1 to 2 settlers wide) towards the light, 0.5 flat.
/// Bound on NOISE_UNIT while snow is drawn
constexpr unsigned NOISE_TEXTURE_SIZE = 512;
constexpr unsigned NOISE_UNIT = 5;
std::vector<std::vector<uint8_t>> makeNoiseTexture(unsigned size = NOISE_TEXTURE_SIZE);
/// Matrix (row major) from the ground position to the uv of the noise texture: whole repeats over one period of the
/// map, so the noise stays continuous where the map wraps
std::array<float, 4> getNoiseUv(const std::array<float, 2>& periodPx);

/// For terrainSurface::DrawScope: sets the uniforms of the look in the current program (locations by name) and binds
/// the noise texture. Returns false (uniform uSnowOn = 0) if off or edges (the edge textures keep their look)
bool apply(unsigned program, const std::array<float, 3>& meanColor, bool edges, const std::array<float, 2>& periodPx);

} // namespace graphicsMod::terrainSnow
