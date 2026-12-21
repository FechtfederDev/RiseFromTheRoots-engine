// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/terrain/ClumpOrder.h"
#include "graphicsMod/terrain/NodeCache.h"
#include <algorithm>
#include <cstdio>

// The back to front order of the clumps of the tall grass and of the plants at the water kept over the frames
// (graphicsMod::clumpOrder): sorting all of them again whenever other nodes become visible cost the frames of a pan.

namespace graphicsMod::clumpOrder {

namespace {
    /// Added to the column and the row of a node at an offset (they are negative left of and above the map)
    constexpr int KEY_BIAS = 1 << 20;
} // namespace

ClumpOrder::ClumpOrder(unsigned width, unsigned numTriangles)
    : width_(width), seen_(numTriangles, 0u), seenOffset_(numTriangles, MapPos(0, 0)), dirty_(numTriangles, false)
{}

uint64_t ClumpOrder::keyOf(unsigned triangle, const MapPos& offset) const
{
    // (the renderer visits the nodes row by row, each from left to right, both triangles of a node one after the other;
    // the offset is the shift of the map in whole nodes, TerrainRenderer::convertCoords)
    const unsigned node = triangle / 2;
    const int column = static_cast<int>(node % width_) + offset.x / MapView::TR_W;
    const int row = static_cast<int>(node / width_) + offset.y / MapView::TR_H;
    return (static_cast<uint64_t>(static_cast<uint32_t>(row + KEY_BIAS)) << 32)
           | (static_cast<uint64_t>(static_cast<uint32_t>(column + KEY_BIAS)) << 1) | (triangle & 1u);
}

void ClumpOrder::trianglesChanged(unsigned node)
{
    if(2 * node + 1 >= dirty_.size() || dirty_[2 * node])
        return;
    dirty_[2 * node] = dirty_[2 * node + 1] = true;
    dirtyNodes_.push_back(node);
}

void ClumpOrder::add(unsigned triangle, const MapPos& offset, uint64_t key, const Emit& emit, std::vector<Item>& out)
{
    clumps_.clear();
    emit(triangle, offset, clumps_);
    for(const auto& it : clumps_)
        out.push_back(Item{it.first, key, it.second, triangle, offset});
}

void ClumpOrder::update(const Visible& visible, const Emit& emit)
{
    const unsigned last = stamp_;
    if(++stamp_ == 0)
    {
        std::fill(seen_.begin(), seen_.end(), 0u);
        stamp_ = 1;
        valid_ = false;
    }
    // Kept (incremental) only when the renderer visited each triangle once, in its order
    bool ordered = true;
    keys_.resize(visible.size());
    came_.assign(visible.size(), false);
    for(unsigned i = 0; i < visible.size(); i++)
    {
        const unsigned tri = visible[i].first;
        const MapPos& offset = visible[i].second;
        keys_[i] = keyOf(tri, offset);
        if((i > 0 && keys_[i] <= keys_[i - 1]) || seen_[tri] == stamp_)
            ordered = false;
        came_[i] = seen_[tri] != last || seenOffset_[tri] != offset || dirty_[tri];
        seen_[tri] = stamp_;
        seenOffset_[tri] = offset;
    }
    if(!valid_ || !ordered)
    {
        items_.clear();
        for(unsigned i = 0; i < visible.size(); i++)
            add(visible[i].first, visible[i].second, keys_[i], emit, items_);
        std::sort(items_.begin(), items_.end(), less);
    } else
    {
        // The clumps of the triangles still visible at the same offset and unchanged stay in their order, those of the
        // triangles that came are sorted and merged in
        items_.erase(std::remove_if(items_.begin(), items_.end(),
                                    [this](const Item& it) {
                                        return seen_[it.triangle] != stamp_ || seenOffset_[it.triangle] != it.offset
                                               || dirty_[it.triangle];
                                    }),
                     items_.end());
        added_.clear();
        for(unsigned i = 0; i < visible.size(); i++)
        {
            if(came_[i])
                add(visible[i].first, visible[i].second, keys_[i], emit, added_);
        }
        std::sort(added_.begin(), added_.end(), less);
        merged_.resize(items_.size() + added_.size());
        std::merge(items_.begin(), items_.end(), added_.begin(), added_.end(), merged_.begin(), less);
        items_.swap(merged_);
    }
    valid_ = ordered;
    for(const unsigned node : dirtyNodes_)
        dirty_[2 * node] = dirty_[2 * node + 1] = false;
    dirtyNodes_.clear();
    order_.resize(items_.size());
    for(unsigned k = 0; k < items_.size(); k++)
        order_[k] = {items_[k].clump, items_[k].offset};
    if(nodeCache::isCheck())
        check(visible, emit);
}

void ClumpOrder::check(const Visible& visible, const Emit& emit)
{
    // (as the layers sorted before: all clumps of the visible triangles, stable by the height of the root)
    static unsigned updates = 0, differences = 0;
    updates++;
    std::vector<std::pair<float, std::pair<unsigned, MapPos>>> sorted;
    for(const auto& it : visible)
    {
        clumps_.clear();
        emit(it.first, it.second, clumps_);
        for(const auto& c : clumps_)
            sorted.push_back({c.first, {c.second, it.second}});
    }
    std::stable_sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    bool same = sorted.size() == order_.size();
    for(unsigned k = 0; same && k < sorted.size(); k++)
        same = sorted[k].second.first == order_[k].first && sorted[k].second.second == order_[k].second;
    if(!same)
    {
        differences++;
        if(differences <= 8)
            std::fprintf(stderr, "clumpOrder: update %u: %zu clumps kept differ from a sort of %zu\n", updates,
                         order_.size(), sorted.size());
    }
    if(updates % 600 == 1 || !same)
        std::fprintf(stderr, "clumpOrder: check after %u updates: %u differences\n", updates, differences);
}

} // namespace graphicsMod::clumpOrder
