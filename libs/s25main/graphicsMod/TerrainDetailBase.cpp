// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "TerrainDetailBase.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace graphicsMod::terrainDetail {

std::vector<std::vector<uint8_t>> makeMipmaps(const std::array<std::vector<float>, 4>& channels, unsigned size)
{
    std::vector<std::vector<float>> level(4);
    for(unsigned k = 0; k < 4; k++)
        level[k] = channels[k];
    std::vector<std::vector<uint8_t>> result;
    for(unsigned n = size; n >= 1; n /= 2)
    {
        std::vector<uint8_t> data(static_cast<size_t>(n) * n * 4);
        for(unsigned i = 0; i < n * n; i++)
            for(unsigned k = 0; k < 4; k++)
                data[i * 4 + k] = static_cast<uint8_t>(std::lround(std::clamp(level[k][i], 0.f, 1.f) * 255.f));
        result.push_back(std::move(data));
        if(n == 1)
            break;
        // Next level: mean of 2 x 2 (in float, so the mean stays the same on every level)
        const unsigned h = n / 2;
        for(unsigned k = 0; k < 4; k++)
        {
            std::vector<float> next(static_cast<size_t>(h) * h);
            for(unsigned y = 0; y < h; y++)
                for(unsigned x = 0; x < h; x++)
                    next[y * h + x] = 0.25f
                                      * (level[k][(2 * y) * n + 2 * x] + level[k][(2 * y) * n + 2 * x + 1]
                                         + level[k][(2 * y + 1) * n + 2 * x] + level[k][(2 * y + 1) * n + 2 * x + 1]);
            level[k] = std::move(next);
        }
    }
    return result;
}

} // namespace graphicsMod::terrainDetail
