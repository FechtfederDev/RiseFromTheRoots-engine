// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/TallGrass.h"
#include <vector>

namespace graphicsMod::clumpScales {

/// The scales of the clumps of the tall grass at the objects on the corners of their triangles
/// (tallGrass::getScaleAtCorners), kept over the frames: a scale is fitted again only for a clump whose objects or
/// distances to them changed, so a still view does not fit the same clumps in front of the same objects in every
/// frame. The result is always that of tallGrass::getScaleAtCorners. Game independent.
class ClumpScales
{
public:
    /// numClumps: clumps of the map (their numbers in get), profile: the grass they belong to
    ClumpScales(unsigned numClumps, tallGrass::Profile profile);
    ~ClumpScales();
    /// The scale of the clump with this number at the objects on its corners
    float get(unsigned clumpIdx, const tallGrass::Clump& clump, const tallGrass::CornerObstacles& corners);

private:
    struct Entry
    {
        tallGrass::CornerObstacles corners;
        float scale;
    };
    tallGrass::Profile profile_;
    /// Per clump: 0 none kept, else 1 + its index in entries_ (only clumps that ever had an object on a corner)
    std::vector<unsigned> slots_;
    std::vector<Entry> entries_;
    /// Kept scales that differed from the one fitted again (devConfig CLUMP_CACHE=check)
    unsigned differences_ = 0;
};

} // namespace graphicsMod::clumpScales
