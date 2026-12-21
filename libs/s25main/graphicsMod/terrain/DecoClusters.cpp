// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/terrain/DecoClusters.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/MathHelpers.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace graphicsMod::decoClusters {

namespace {
    /// Rows of the map are this many nodes apart (odd rows shifted half a node), so the groups are round on the map
    constexpr float ROW_NODES = 0.8660254f;
    /// Share of the cells of the lattice that hold a group (the others leave a larger gap)
    constexpr float ACTIVE_SHARE = 0.65f;
    /// The radius of each group varies by this share around the radius set
    constexpr float RADIUS_SPREAD = 0.35f;
    /// The core of a group (weight 1) reaches this share of its radius, the rim fades out to the radius
    constexpr float CORE_SHARE = 0.45f;
    /// A smaller second blob at the rim of each group (its radius and distance from the centre as shares of the
    /// radius of the group), so the groups are not round discs
    constexpr float SATELLITE_RADIUS = 0.6f;
    constexpr float SATELLITE_DISTANCE = 0.85f;
    /// The centre of a group keeps this share of its cell free on each side, so neighbouring groups rarely merge
    constexpr float CENTRE_MARGIN = 0.2f;
    /// Bounds of the search for the factor in the cores of the groups: steps of the bisection (far below a percent of
    /// the amount) and the largest factor tried (the far rims of the groups weigh some thousandths)
    constexpr unsigned SEARCH_STEPS = 24;
    constexpr float MAX_INSIDE = 1e4f;
    /// Salts of the hash of the cells
    constexpr uint32_t SALT_ACTIVE = 0, SALT_X = 1, SALT_Y = 2, SALT_RADIUS = 3, SALT_ANGLE = 4;
    constexpr math::GridHash hash(math::HASH_KEYS_C);

    float shortest(float d, float period) { return d - period * std::round(d / period); }

    float blob(float dx, float dy, float radius)
    {
        const float d = std::sqrt(dx * dx + dy * dy);
        return 1.f - math::smoothstep(CORE_SHARE * radius, radius, d);
    }
} // namespace

bool Params::operator==(const Params& other) const
{
    return math::isSameBits(this, &other, 1);
}

bool isEnabled()
{
    return reg::value(reg::Key::deco_clusters) != 0;
}

Params getParams()
{
    constexpr float percent = 100.f;
    return Params{static_cast<float>(reg::value(reg::Key::deco_clusters_amount_percent)) / percent,
                  static_cast<float>(reg::value(reg::Key::deco_clusters_single_percent)) / percent,
                  static_cast<float>(reg::value(reg::Key::deco_clusters_radius_nodes)),
                  static_cast<float>(reg::value(reg::Key::deco_clusters_spacing_nodes))};
}

float getGroupWeight(unsigned x, unsigned y, unsigned width, unsigned height, float radiusNodes, float spacingNodes)
{
    const float periodX = static_cast<float>(width), periodY = static_cast<float>(height) * ROW_NODES;
    // (a whole number of cells across the map, so the lattice wraps with it)
    const auto cellsX = static_cast<unsigned>(std::max(1.f, std::round(periodX / spacingNodes)));
    const auto cellsY = static_cast<unsigned>(std::max(1.f, std::round(periodY / spacingNodes)));
    const float cellW = periodX / static_cast<float>(cellsX), cellH = periodY / static_cast<float>(cellsY);
    const float px = static_cast<float>(x) + ((y & 1u) ? 0.5f : 0.f), py = static_cast<float>(y) * ROW_NODES;
    const auto cx = static_cast<int>(std::floor(px / cellW)), cy = static_cast<int>(std::floor(py / cellH));
    float weight = 0.f;
    for(int dy = -1; dy <= 1; dy++)
    {
        for(int dx = -1; dx <= 1; dx++)
        {
            const unsigned i = math::wrapIndex(cx + dx, cellsX), j = math::wrapIndex(cy + dy, cellsY);
            if(hash.unit(i, j, SALT_ACTIVE) >= ACTIVE_SHARE)
                continue;
            const auto centre = [i, j](unsigned cell, uint32_t salt) {
                return static_cast<float>(cell) + CENTRE_MARGIN + (1.f - 2.f * CENTRE_MARGIN) * hash.unit(i, j, salt);
            };
            const float centreX = centre(i, SALT_X) * cellW, centreY = centre(j, SALT_Y) * cellH;
            const float radius = radiusNodes * (1.f + RADIUS_SPREAD * (2.f * hash.unit(i, j, SALT_RADIUS) - 1.f));
            const float ox = shortest(px - centreX, periodX), oy = shortest(py - centreY, periodY);
            const float angle = 2.f * math::PI * hash.unit(i, j, SALT_ANGLE);
            const float sx = SATELLITE_DISTANCE * radius * std::cos(angle),
                        sy = SATELLITE_DISTANCE * radius * std::sin(angle);
            weight = std::max({weight, blob(ox, oy, radius), blob(ox - sx, oy - sy, SATELLITE_RADIUS * radius)});
        }
    }
    return weight;
}

std::vector<float> makeField(unsigned width, unsigned height, const Params& params)
{
    const size_t numNodes = static_cast<size_t>(width) * height;
    std::vector<float> field(numNodes);
    double sum = 0.;
    for(unsigned y = 0; y < height; y++)
    {
        for(unsigned x = 0; x < width; x++)
        {
            const float w = getGroupWeight(x, y, width, height, params.radiusNodes, params.spacingNodes);
            field[static_cast<size_t>(y) * width + x] = w;
            sum += w;
        }
    }
    const float mean = numNodes > 0 ? static_cast<float>(sum / static_cast<double>(numNodes)) : 0.f;
    // (no group on the map at all, or the groups cover all of it: the amount spread evenly)
    if(mean <= 0.f || mean >= 1.f)
    {
        std::fill(field.begin(), field.end(), std::min(params.amount, MAX_GAIN));
        return field;
    }
    const float outside = std::min(MAX_GAIN, params.amount * params.single / (1.f - mean));
    const auto meanFor = [&field, outside](float inside) {
        double result = 0.;
        for(const float w : field)
            result += std::min(MAX_GAIN, outside + (inside - outside) * w);
        return result / static_cast<double>(field.size());
    };
    // The factor in the cores of the groups that gives the amount: where the cores are full (MAX_GAIN), the soft rims
    // of the groups take the rest
    float low = params.amount * (1.f - params.single) / mean, high = low;
    while(meanFor(high) < params.amount && high < MAX_INSIDE)
    {
        low = high;
        high *= 2.f;
    }
    for(unsigned step = 0; step < SEARCH_STEPS; step++)
    {
        const float middle = 0.5f * (low + high);
        if(meanFor(middle) < params.amount)
            low = middle;
        else
            high = middle;
    }
    for(float& f : field)
        f = std::min(MAX_GAIN, outside + (high - outside) * f);
    return field;
}

} // namespace graphicsMod::decoClusters
