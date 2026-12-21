// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/terrain/ClumpScales.h"
#include "RTTR_Assert.h"
#include "graphicsMod/core/DevConfig.h"
#include "graphicsMod/core/MathHelpers.h"
#include <array>
#include <cstdio>

namespace graphicsMod::clumpScales {

ClumpScales::ClumpScales(const unsigned numClumps, const tallGrass::Profile profile)
    : profile_(profile), slots_(numClumps, 0u)
{}

ClumpScales::~ClumpScales()
{
    if(devConfig::get().clumpCache == devConfig::Mode::Check)
        std::fprintf(stderr, "clumpScales: check of %zu kept clumps: %u differences\n", entries_.size(), differences_);
}

float ClumpScales::get(const unsigned clumpIdx, const tallGrass::Clump& clump,
                       const tallGrass::CornerObstacles& corners)
{
    RTTR_Assert(clumpIdx < slots_.size());
    // (most clumps stand away from every object: nothing to fit, nothing to keep)
    constexpr std::array<tallGrass::Obstacle, 3> noObstacles = {
      {tallGrass::Obstacle::None, tallGrass::Obstacle::None, tallGrass::Obstacle::None}};
    if(corners.obstacles == noObstacles)
        return clump.scale;
    const devConfig::Mode mode = devConfig::get().clumpCache;
    if(mode == devConfig::Mode::Off)
        return tallGrass::getScaleAtCorners(clump, corners, profile_);
    unsigned& slot = slots_[clumpIdx];
    if(slot == 0)
    {
        entries_.push_back(Entry{.corners = corners, .scale = tallGrass::getScaleAtCorners(clump, corners, profile_)});
        slot = static_cast<unsigned>(entries_.size());
        return entries_.back().scale;
    }
    Entry& entry = entries_[slot - 1];
    if(!entry.corners.isSame(corners))
    {
        entry.corners = corners;
        entry.scale = tallGrass::getScaleAtCorners(clump, corners, profile_);
    } else if(mode == devConfig::Mode::Check)
    {
        const float fitted = tallGrass::getScaleAtCorners(clump, corners, profile_);
        if(!math::isSameBits(&fitted, &entry.scale, 1))
        {
            differences_++;
            std::fprintf(stderr, "clumpScales: clump %u kept %g fitted %g\n", clumpIdx,
                         static_cast<double>(entry.scale), static_cast<double>(fitted));
        }
    }
    return entry.scale;
}

} // namespace graphicsMod::clumpScales
