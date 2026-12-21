// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "TerrainDetailBase.h"
#include "graphicsMod/frame/FrameContext.h"
#include <array>
#include <cstdint>
#include <vector>

/// Matte ground for the fine detail of the terrain (terrainDetail, style Matte): against the plastic sheen of the
/// ground. Zoomed in, the ground looks too smooth without it: what
/// makes a rough, matte surface are the small shadows between blades and leaves. This style adds them, fixed to the
/// world (grass first, then steppe and dry land; the beach and the desert stay clean: the grain
/// belongs on the grass): dark gaps stronger than light tips (a skewed distribution),
/// clumps of grass of 4 to 16 screen pixels at zoom 2 with a lit side towards the sun and a short shadow away from it
/// (front left, like the cast shadows), and a slight change of the tone per clump (fresh or dry), mean 0. Zoomed in the
/// dithering of the original texture is no longer softened (its grain is detail as well), the bilinear magnification
/// keeps the steps of its texels away.
///
/// How: one tileable texture (MATTE_TEXTURE_SIZE texels, RGBA: micro gaps, dense clumps, sparse clumps, tone) with all
/// mipmap levels, created on the CPU from an integer hash (the same on every platform), sampled by the GLSL of
/// terrainDetail in two layers fixed to the world. The light of the clumps (lit side, cast shadow) is baked into the
/// texture: their layer is square on the screen and not rotated, so the direction of the sun stays. Display only.
namespace graphicsMod::terrainMatte {

constexpr unsigned MATTE_TEXTURE_SIZE = 512;

/// Direction of the sun (graphicsMod::frame::SUN_X, SUN_Y): a point h texels above the ground casts its shadow to
/// (SUN_X * h, -SUN_Y * h) on the screen, right and backwards; the light comes from the front left
constexpr float SUN_X = graphicsMod::frame::SUN_X;
constexpr float SUN_Y = graphicsMod::frame::SUN_Y;

/// Weights of the terms per kind of ground (relative brightness change at +-1 of a term, before the level gain)
struct Weights
{
    float gaps;     ///< micro gaps in the layer of the clumps (one screen pixel at zoom 2; dark gaps between blades
                    ///< and grains, light tips weaker)
    float gapsFine; ///< the same in the fine layer (one screen pixel at zoom 3)
    float clumps;   ///< dense clumps of grass with their light and shadow
    float sparse;   ///< sparse clumps (steppe, dry tufts in the meadow)
    float tone;     ///< tone of the clumps (fresh or dry, at the same luminance)
    float grain;    ///< factor of the grain terms of the detail (terrainDetail) with this style
    float zoomSoft; ///< share of the softening of the dithering zoomed in (setting terrain_zoom_soft) kept
};
const Weights& getWeights(terrainDetail::Kind kind);

/// Layers: clumps (micro gaps, clumps and tone; not rotated, so the clumps stand upright and their light stays) and
/// fine (micro gaps, rotated); both square on the screen
constexpr unsigned NUM_LAYERS = 2;
const std::array<terrainDetail::Layer, NUM_LAYERS>& getLayers();

/// Change of the color (at the same luminance) towards dry for +1 of the tone term
const std::array<float, 3>& getDryTint();

/// Texture with all mipmap levels, level 0 first (RGBA, size >> level per side)
std::vector<std::vector<uint8_t>> makeTexture(unsigned size = MATTE_TEXTURE_SIZE);

} // namespace graphicsMod::terrainMatte
