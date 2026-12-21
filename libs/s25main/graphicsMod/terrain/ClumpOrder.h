// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/terrain/MapView.h"
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

namespace graphicsMod::clumpOrder {

/// The visible triangles of a frame with the offset they are drawn at, in the order the renderer visits their nodes
using Visible = std::vector<std::pair<unsigned, MapPos>>;
/// The clumps drawn on one triangle: the height of the root on the screen and the clump, in the order of the clumps
using Clumps = std::vector<std::pair<float, unsigned>>;
/// Adds the clumps drawn on the triangle at the offset to out
using Emit = std::function<void(unsigned triangle, const MapPos& offset, Clumps& out)>;

/// The clumps of the visible triangles back to front (by the height of the root on the screen; equal heights in the
/// order the renderer visits the triangles: a stable sort of the clumps in that order), kept over the frames. When the
/// visible triangles change, only the clumps of the triangles that came are sorted and merged into the kept ones,
/// those of the triangles that went are taken out, so panning does not sort all clumps again. The result is that of
/// sorting all clumps of the visible triangles with the heights at that moment: triangles the renderer changed
/// (trianglesChanged) are added again then. Falls back to sorting all where a triangle is visible at two offsets (a map
/// smaller than the view). Game independent.
class ClumpOrder
{
public:
    /// width: nodes per row of the map, numTriangles: triangles of the map
    ClumpOrder(unsigned width, unsigned numTriangles);

    /// The next update sorts all clumps again (the clumps drawn changed, e.g. the stage)
    void clear() { valid_ = false; }
    /// The renderer changed the triangles of this node (their heights): their clumps are added again at the next update
    void trianglesChanged(unsigned node);
    /// The clumps of these visible triangles back to front (getOrder); call when they differ from the last update
    void update(const Visible& visible, const Emit& emit);
    /// After update: clump and offset back to front
    const std::vector<std::pair<unsigned, MapPos>>& getOrder() const { return order_; }

private:
    struct Item
    {
        float y;
        /// Position of the triangle in the order of the renderer (row, column, triangle of the node)
        uint64_t key;
        unsigned clump;
        unsigned triangle;
        MapPos offset;
    };
    static bool less(const Item& a, const Item& b)
    {
        if(a.y != b.y)
            return a.y < b.y;
        return a.key != b.key ? a.key < b.key : a.clump < b.clump;
    }
    uint64_t keyOf(unsigned triangle, const MapPos& offset) const;
    void add(unsigned triangle, const MapPos& offset, uint64_t key, const Emit& emit, std::vector<Item>& out);
    /// isCheck: the order against a stable sort of all clumps of the visible triangles
    void check(const Visible& visible, const Emit& emit);

    const unsigned width_;
    bool valid_ = false;
    std::vector<Item> items_, added_, merged_;
    std::vector<std::pair<unsigned, MapPos>> order_;
    /// Per triangle: the update it was visible in last, at which offset; changed by the renderer since
    std::vector<unsigned> seen_;
    std::vector<MapPos> seenOffset_;
    std::vector<bool> dirty_;
    std::vector<unsigned> dirtyNodes_;
    std::vector<uint64_t> keys_;
    std::vector<bool> came_;
    Clumps clumps_;
    unsigned stamp_ = 0;
};

} // namespace graphicsMod::clumpOrder
