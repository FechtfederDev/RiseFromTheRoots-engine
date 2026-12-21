// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/ViewVisibility.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include <cstdint>
#include <vector>

namespace graphicsMod::viewVisibility {

namespace {
    /// Per node the frame it was asked in (upper bits) and the answer (lowest bits)
    constexpr unsigned VALUE_BITS = 2;
    constexpr uint32_t VALUE_MASK = (1u << VALUE_BITS) - 1u;
    constexpr uint32_t MAX_STAMP = (1u << (32 - VALUE_BITS)) - 1u;
    static_assert(static_cast<uint32_t>(Visibility::Visible) <= VALUE_MASK);

    struct Cache
    {
        const GameWorldViewer* viewer = nullptr;
        uint32_t stamp = 0;
        bool allVisible = false;
        std::vector<uint32_t> nodes;
    };
    Cache& cache()
    {
        static Cache c;
        return c;
    }
} // namespace

void beginFrame(const GameWorldViewer& gwv)
{
    Cache& c = cache();
    const MapExtent size = gwv.getWorld().getSize();
    const size_t numNodes = static_cast<size_t>(size.x) * size.y;
    // (stamp 0 is never valid: a new map or the stamps running out start again with all nodes unknown)
    if(c.nodes.size() != numNodes || c.stamp >= MAX_STAMP)
    {
        c.nodes.assign(numNodes, 0u);
        c.stamp = 0;
    }
    c.stamp++;
    c.viewer = &gwv;
    c.allVisible = gwv.isAllVisible();
}

Visibility get(const GameWorldViewer& gwv, const MapPoint pt, const bool checkAllVisible)
{
    Cache& c = cache();
    if(&gwv != c.viewer)
        return gwv.getVisibility(pt, checkAllVisible);
    if(checkAllVisible && c.allVisible)
        return Visibility::Visible;
    const unsigned idx = gwv.getWorld().getIdx(pt);
    if(idx >= c.nodes.size())
        return gwv.getVisibility(pt, false);
    uint32_t& node = c.nodes[idx];
    if((node >> VALUE_BITS) == c.stamp)
        return static_cast<Visibility>(node & VALUE_MASK);
    const Visibility vis = gwv.getVisibility(pt, false);
    node = (c.stamp << VALUE_BITS) | static_cast<uint32_t>(vis);
    return vis;
}

} // namespace graphicsMod::viewVisibility
