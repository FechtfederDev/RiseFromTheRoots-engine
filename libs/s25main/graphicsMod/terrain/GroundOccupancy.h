// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/TallGrass.h"
#include <cstdint>
#include <vector>

namespace graphicsMod {

/// What the game shows on the ground of the nodes of a map (terrainGround::isOccupied), shared by the layers of the
/// terrain: each node is asked again every REFRESH_FRAMES frames (a road built shows without grass a few frames later,
/// at 60 fps within 70 ms), new nodes at once, at most once per frame (the game does not change within a frame); in
/// capture mode every node in every frame, so images only depend on the game state. Asking the game is up to the user.
class GroundOccupancy
{
public:
    static constexpr unsigned REFRESH_FRAMES = 4;

    struct Node
    {
        /// The frame it was asked in last
        unsigned askedFrame = 0;
        /// Occupied by the game (a building, construction site, field, flag, boundary stone or road; invisible nodes
        /// count as occupied), occupied by a boundary stone and nothing else, asked at least once
        bool occupied = false;
        bool onlyStone = false;
        bool known = false;
        /// The object on the node as the tall grass grows around it
        tallGrass::Obstacle obstacle = tallGrass::Obstacle::None;
    };

    /// A new frame drawn in colour of a map with numNodes nodes (another size: nothing is known); all: every node is
    /// due in it (capture mode)
    void beginFrame(unsigned numNodes, bool all);
    /// The game is asked for the node in this frame (before get)
    bool isDue(unsigned node) const
    {
        const Node& it = nodes_[node];
        return it.askedFrame != frame_ && (all_ || !it.known || (node + frame_) % REFRESH_FRAMES == 0);
    }
    /// What the game answered for a due node
    void set(unsigned node, bool occupied, bool onlyStone, tallGrass::Obstacle obstacle);
    const Node& get(unsigned node) const { return nodes_[node]; }

private:
    std::vector<Node> nodes_;
    unsigned frame_ = 0;
    bool all_ = false;
};

} // namespace graphicsMod
