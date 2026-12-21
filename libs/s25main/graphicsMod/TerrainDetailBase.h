// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <cstdint>
#include <vector>

/// What the fine detail of the ground (terrainDetail) shares with its styles (terrainPaint, terrainMatte): the kinds of
/// ground, the highest level, a layer of a texture and its mipmaps. Kept apart so the styles need not include the
/// detail that uses them.
namespace graphicsMod::terrainDetail {

/// Kind of ground: which structure the detail shows
enum class Kind : uint8_t
{
    None,   ///< no detail (water, lava, swamp, ice, snow and the mountains)
    Meadow, ///< meadows: patches of earth
    Steppe, ///< steppe, savannah and the pastures of the wasteland: patches
    Dry,    ///< wasteland: stronger patches of dried soil
    Rock,   ///< rock: patches and lichen (not assigned for now: mountains get None)
    Sand    ///< desert and beach: weak patches
};
constexpr unsigned NUM_KINDS = 6;

/// Setting "terrain_detail": highest level
constexpr unsigned MAX_LEVEL = 3;

/// A layer of a texture of the detail: size of a texel and rotation of its lattice
struct Layer
{
    std::array<float, 2> texelPx; ///< size of a texel in ground pixels (x, y)
    std::array<int, 4> lattice;   ///< rotation as an integer matrix B = ((a, b), (c, d)), row major
};

/// Mipmap levels (RGBA8, level 0 first) of 4 channels of size x size values in 0..1; each level the mean of 2 x 2 of
/// the one before (in float, so the mean stays the same on every level)
std::vector<std::vector<uint8_t>> makeMipmaps(const std::array<std::vector<float>, 4>& channels, unsigned size);

} // namespace graphicsMod::terrainDetail
