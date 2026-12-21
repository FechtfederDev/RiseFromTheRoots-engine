// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <vector>

/// Groups of the procedural plants (reeds, rushes and sedges at the coast and in the swamp): spread evenly at random
/// over the land, plants look planted. In nature most of them stand in a few small dense groups, some stand alone, and
/// much of the ground between them is free; maps decorated by hand keep their own bushes and reeds readable that way.
/// A field over the map gives each node a factor on the density of the plants: high inside the groups, low between
/// them, its mean over the map is the amount set. The groups sit on a coarse lattice of cells fixed to the map (one
/// candidate centre per cell, some cells empty, all from an integer hash of the cell), so the field wraps with the map,
/// is the same on every platform and stays the same while scrolling and zooming.
///
/// Display only: nothing in game state, savegames, replays or network changes. Setting "deco_clusters" (on by
/// default) with its values deco_clusters_*; off the plants are spread as before.
namespace graphicsMod::decoClusters {

/// Shape of the groups
struct Params
{
    /// Mean factor on the density over the map (1: as many plants as without groups)
    float amount;
    /// Share of the amount that stands outside the groups as single plants
    float single;
    /// Radius of a group in nodes
    float radiusNodes;
    /// Distance between the candidate centres of the groups in nodes
    float spacingNodes;

    bool operator==(const Params& other) const;
    bool operator!=(const Params& other) const { return !(*this == other); }
};

/// True if the plants grow in groups (setting deco_clusters)
bool isEnabled();
/// The shape set in the settings (deco_clusters_amount_percent, _single_percent, _radius_nodes, _spacing_nodes)
Params getParams();

/// Largest factor of the field: inside a group the plants grow at most this much denser than without groups (where
/// they are dense already, the places of a triangle are full before, a higher factor would only shrink the groups)
constexpr float MAX_GAIN = 2.f;

/// Weight of the groups at node (x, y) of a map of width x height nodes: 1 in the core of a group, 0 between the groups
/// (all sizes above 0, as the settings allow)
float getGroupWeight(unsigned x, unsigned y, unsigned width, unsigned height, float radiusNodes, float spacingNodes);

/// Factor on the density per node (index y * width + x), at most MAX_GAIN: amount * single / (1 - mean weight) between
/// the groups, rising with the weight to the cores of the groups so that the mean over the map is the amount (unless
/// the groups are full everywhere)
std::vector<float> makeField(unsigned width, unsigned height, const Params& params);

} // namespace graphicsMod::decoClusters
