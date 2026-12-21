// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "TerrainDetailBase.h"
#include <array>
#include <cstdint>
#include <vector>

/// Painted ground for the fine detail of the terrain (terrainDetail, style Painted): instead of grain in screen
/// resolution soft, connected shapes in the size of the details of the HD buildings (a few world pixels, like roof
/// tiles and windows at the same zoom): dabs of paint in slightly different tones with a soft lit edge, clumps of
/// grass as groups of brush strokes, fields of pebbles, large soft patches of earth (a
/// painted ground goes better with the drawn buildings than a realistic one). Brightness only, the colors of
/// the original stay (the shader also softens the dithering of the original texture).
///
/// How: one tileable texture (PAINT_TEXTURE_SIZE texels, RGBA: tone dabs, grass clumps, pebble heights, patches) with
/// all mipmap levels, created on the CPU from an integer hash (the same on every platform), sampled by the GLSL of
/// terrainDetail in two layers fixed to the world. Display only.
namespace graphicsMod::terrainPaint {

constexpr unsigned PAINT_TEXTURE_SIZE = 256;

/// Weights of the terms per kind of ground (relative brightness change at +-1 of a term, before the level gain)
struct Weights
{
    float tone;        ///< tone of the dabs of paint
    float bevel;       ///< lit and shaded edge of the dabs (their height one texel away from the light minus here)
    float grass;       ///< clumps of grass strokes, dark at the root, light at the tip
    float pebbles;     ///< fields of pebbles
    float pebbleBevel; ///< lit and shaded edge of the pebbles
    float patches;     ///< large soft patches (coarse layer)
    float toneCoarse;  ///< tone of the dabs in the coarse layer (larger dabs)
};
const Weights& getWeights(terrainDetail::Kind kind);

/// Layers: fine (dabs, grass, pebbles; square on the screen, not rotated so the grass stands upright) and coarse
/// (rotated, isotropic on the ground)
constexpr unsigned NUM_LAYERS = 2;
const std::array<terrainDetail::Layer, NUM_LAYERS>& getLayers();

/// Share of the softened original texture (its dithering smoothed) per level of the detail
float getSoftening(unsigned level);

/// Texture with all mipmap levels, level 0 first (RGBA, size >> level per side)
std::vector<std::vector<uint8_t>> makeTexture(unsigned size = PAINT_TEXTURE_SIZE);

} // namespace graphicsMod::terrainPaint
