// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Register.h"
#include "TallGrass.h"
#include "graphicsMod/core/MathHelpers.h"
#include <algorithm>
#include <deque>

namespace graphicsMod::wastelandGrass {
namespace reg = graphicsMod::reg;

namespace {
    // BEGIN WASTELAND GRASS PARAMS (parsed by external tools)
    // Grass of the ground decoration on the pastures of the wasteland (groundDecoration PROFILES_WASTELAND): density 1
    constexpr float GRASS_FULL = 0.7f;
    // Density in the cores of the patches relative to their rim (the patch field above tallGrass::PATCH_HIGH)
    constexpr float CORE_LOW = 0.8f;
    constexpr float CORE_GAIN = 0.5f;
    // Offset of the fine field filling the large gaps of the patches (tallGrass::FILL_OFFSET of deco_grass_fill 1)
    constexpr float FILL_OFFSET = tallGrass::FILL_OFFSET;
    // END WASTELAND GRASS PARAMS
} // namespace

static_assert(static_cast<int>(MAX_STAGE) == reg::entry(reg::Key::deco_wasteland_grass).maxValue);
void setStage(unsigned stage)
{
    reg::set(reg::Key::deco_wasteland_grass, static_cast<int>(std::min(stage, MAX_STAGE)));
}

unsigned getStage()
{
    return static_cast<unsigned>(reg::value(reg::Key::deco_wasteland_grass));
}

float getTerrainShare(unsigned s2Id)
{
    switch(s2Id)
    {
        case 0x08: // pastures
        case 0x09:
        case 0x0A:
        case 0x0F: return 1.f;
        case 0x00: return 0.7f; // dark steppe
        case 0x0E: return 0.6f; // light steppe
        case 0x04:              // wasteland 1 and 2 (sandy)
        case 0x07: return 0.25f;
        default: return 0.f; // the cobbles at the lava (0x12), mountains, water, lava
    }
}

std::vector<uint8_t> makeSteps(unsigned width, unsigned height, const std::vector<bool>& bare, unsigned reach)
{
    const size_t n = static_cast<size_t>(width) * height;
    reach = std::min(reach, 255u);
    std::vector<uint8_t> steps(n, static_cast<uint8_t>(reach));
    if(width == 0 || height == 0 || bare.size() != n)
        return steps;
    std::deque<size_t> queue;
    for(size_t i = 0; i < n; i++)
    {
        if(bare[i])
        {
            steps[i] = 0;
            queue.push_back(i);
        }
    }
    const int w = static_cast<int>(width), h = static_cast<int>(height);
    while(!queue.empty())
    {
        const size_t i = queue.front();
        queue.pop_front();
        const unsigned next = steps[i] + 1u;
        if(next >= reach)
            continue;
        const int x = static_cast<int>(i % width), y = static_cast<int>(i / width);
        // Neighbours: west, east, and in the rows above and below the two nodes next to it (odd rows are shifted half a
        // node to the right: above an even row x - 1 and x, above an odd row x and x + 1)
        const int shift = (y & 1) ? 0 : -1;
        const std::array<std::array<int, 2>, 6> around = {{{{x - 1, y}},
                                                           {{x + 1, y}},
                                                           {{x + shift, y - 1}},
                                                           {{x + shift + 1, y - 1}},
                                                           {{x + shift, y + 1}},
                                                           {{x + shift + 1, y + 1}}}};
        for(const auto& p : around)
        {
            const size_t j = static_cast<size_t>((p[1] % h + h) % h) * width + static_cast<size_t>((p[0] % w + w) % w);
            if(steps[j] > next)
            {
                steps[j] = static_cast<uint8_t>(next);
                queue.push_back(j);
            }
        }
    }
    return steps;
}

float getStepsFactor(unsigned steps)
{
    return math::smoothstep(BARE_STEPS, FULL_STEPS, static_cast<float>(steps));
}

float getHollowFactor(float hollow)
{
    const float t = math::smoothstep(-HOLLOW_RANGE, HOLLOW_RANGE, hollow);
    return t < 0.5f ? HOLLOW_LOW + (1.f - HOLLOW_LOW) * 2.f * t : 1.f + (HOLLOW_HIGH - 1.f) * (2.f * t - 1.f);
}

float getPatch(float field0, float fine)
{
    return std::max(field0, fine - FILL_OFFSET);
}

float getPresence(float patch, float random)
{
    const float t = math::smoothstep(tallGrass::PATCH_LOW, PRESENCE_CORE, patch);
    return (1.f - PRESENCE_RANDOM) * (1.f - t) + PRESENCE_RANDOM * random;
}

float getStageShare(float patch, float stageFactor)
{
    const float t = math::smoothstep(tallGrass::PATCH_LOW, PRESENCE_CORE, patch);
    return std::clamp((stageFactor - (1.f - PRESENCE_RANDOM) * (1.f - t)) / PRESENCE_RANDOM, 0.f, 1.f);
}

tallGrass::NodeGrass getNodeGrass(float grass, const std::array<float, 4>& field, float patch, unsigned steps,
                                  float hollow)
{
    tallGrass::NodeGrass out;
    out.patch = patch;
    if(grass <= 0.f)
        return out;
    // Patches where the grass of the decoration is long (denser in their cores), gaps on its bare patches
    const float core = math::smoothstep(tallGrass::PATCH_HIGH, 0.8f, patch);
    const float bare = math::smoothstep(0.4f, 0.7f, field[2]);
    out.density = std::clamp(grass / GRASS_FULL * (CORE_LOW + CORE_GAIN * core) * getStepsFactor(steps)
                               * getHollowFactor(hollow) * (1.f - bare),
                             0.f, 1.6f);
    return out;
}

} // namespace graphicsMod::wastelandGrass
