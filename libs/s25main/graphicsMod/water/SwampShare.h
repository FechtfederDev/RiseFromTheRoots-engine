// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <cstdint>
#include <vector>

/// The swamp drawn as water fades into the open water over several nodes, but the mask of the look knows only layers:
/// the swamp is terrain, the water beside it is not. What a pass does to the ground alone would end in a hard line
/// there. So the green channel of the mask carries, on the water and the swamp where they fade, how much the pixel
/// counts as ground. Display only.
namespace graphicsMod::swampShare {

/// Green of the mask (0..255) for a pixel that does not count as ground, 255 counts in full. Below it the layer alone
/// decides (0, or the player of a sprite)
constexpr uint8_t MASK_NONE = 16;

/// Green of the mask for a share of swamp, 0..1
float getMaskValue(float share);
/// The three corners of a triangle of swamp or of water fade between swamp and water: the layer alone is not enough
bool isFading(bool isSwamp, const std::array<float, 3>& shares);

/// The fading triangles of a frame
class Triangles
{
public:
    void clear() { vertices_.clear(); }
    void add(const std::array<std::array<float, 2>, 3>& corners, const std::array<float, 3>& shares);
    /// Draws the shares into the green channel of the mask bound now, all GL state stays as it was
    void draw() const;

private:
    struct Vertex
    {
        float x, y;
        std::array<float, 3> color;
    };
    std::vector<Vertex> vertices_;
};

} // namespace graphicsMod::swampShare
