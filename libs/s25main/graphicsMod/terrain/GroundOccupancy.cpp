// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// What the game shows on the ground of the nodes, asked again every few frames and shared by the layers of the terrain
// (the ground decoration, the plants and the calm zone of the fine detail asked it each on their own before).

#include "graphicsMod/terrain/GroundOccupancy.h"

namespace graphicsMod {

void GroundOccupancy::beginFrame(const unsigned numNodes, const bool all)
{
    all_ = all;
    if(nodes_.size() != numNodes)
    {
        nodes_.assign(numNodes, Node());
        frame_ = 0;
    }
    if(++frame_ == 0)
    {
        for(Node& it : nodes_)
            it.askedFrame = 0;
        frame_ = 1;
    }
}

void GroundOccupancy::set(const unsigned node, const bool occupied, const bool onlyStone,
                          const tallGrass::Obstacle obstacle)
{
    Node& it = nodes_[node];
    it.askedFrame = frame_;
    it.occupied = occupied;
    it.onlyStone = onlyStone;
    it.known = true;
    it.obstacle = obstacle;
}

} // namespace graphicsMod
