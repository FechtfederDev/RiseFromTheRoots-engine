// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/core/GlHandle.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

namespace graphicsMod::nodeCache {

/// Nodes of a row of the map in one entry of the cache
constexpr unsigned CHUNK = 32;

/// false: NODE_CACHE=0 of core/DevConfig or no buffer objects (the layers build their vertices in every frame)
bool isOn();
/// Development check (NODE_CACHE=check): every prepare builds the kept vertices of the visible nodes again and
/// writes each difference to stderr (a missing invalidate)
bool isCheck();
/// The builder runs for the check: it leaves its own records unchanged
bool isCheckBuild();

/// Takes the vertices a builder makes for one node: group (e.g. the terrain they are drawn with), count vertices of
/// the stride of the cache one after the other
class Sink
{
public:
    virtual void add(unsigned group, const void* vertices, unsigned count) = 0;

protected:
    ~Sink() = default;
};

/// Builds the vertices of the node x, y of the map drawn at the offset offsetX, offsetY into the sink
using Builder = std::function<void(unsigned x, unsigned y, int offsetX, int offsetY, Sink& sink)>;

/// Vertices of the visible nodes of a map kept in one buffer object over the frames: built per piece of a row
/// (CHUNK nodes, at one offset) when first visible and again only after invalidate. The layer gives the nodes the
/// renderer visits in this frame (addNode, in the order it visits them), prepare builds what is missing and makes per
/// group the runs of vertices to draw: the vertices of the visible nodes in the order of addNode, as a layer that
/// builds them in every frame. Game independent (no GL object outside the buffer, released with the GL context).
class NodeCache
{
public:
    /// width, height: nodes of the map; stride: bytes per vertex; numGroups: groups of the vertices
    NodeCache(unsigned width, unsigned height, unsigned stride, unsigned numGroups);
    ~NodeCache();
    NodeCache(const NodeCache&) = delete;
    NodeCache& operator=(const NodeCache&) = delete;

    /// Size of the buffer object when it is first made (e.g. the vertices of the whole map), it grows when needed
    void setCapacity(std::size_t bytes) { capacityHint_ = bytes; }
    /// Everything is built again (the inputs of the builder changed for all nodes)
    void clear();
    /// Start of the frame: no nodes visible
    void beginFrame();
    /// The renderer visits the node x, y at this offset
    void addNode(unsigned x, unsigned y, int offsetX, int offsetY);
    /// The vertices of this node (at all offsets) are built again when next visible (from a builder: not the entry it
    /// builds now)
    void invalidate(unsigned x, unsigned y);
    /// Builds the missing entries of the visible nodes with builder, uploads them and makes the runs per group.
    /// false: no buffer object (nothing to draw)
    bool prepare(const Builder& builder);

    /// After prepare: the buffer object and per group the runs (first vertex, number of vertices) in drawing order
    unsigned getBuffer() const { return buffer_.get(); }
    const std::vector<int>& getFirsts(unsigned group) const { return firsts_[group]; }
    const std::vector<int>& getCounts(unsigned group) const { return counts_[group]; }
    bool hasRuns(unsigned group) const { return !firsts_[group].empty(); }

    /// The buffer objects of all caches are gone with the GL context (deleted while it is current)
    static void releaseAll(bool contextCurrent);

private:
    struct Group
    {
        unsigned id = 0;
        /// First vertex of the group in the entry
        uint32_t start = 0;
        /// Vertices of the group up to node k of the entry
        std::array<uint32_t, CHUNK + 1> prefix{};
    };
    struct Entry
    {
        bool valid = false;
        /// First vertex of the entry in the buffer object
        uint32_t first = 0;
        std::vector<Group> groups;
    };
    struct Run
    {
        unsigned entry;
        unsigned first;
        unsigned last;
    };
    class EntrySink;

    unsigned findSlot(int offsetX, int offsetY);
    std::size_t entryIndex(unsigned slot, unsigned y, unsigned chunk) const
    {
        return (static_cast<std::size_t>(slot) * height_ + y) * chunksX_ + chunk;
    }
    /// Builds the entry of chunk, y, slot into staging_ (first relative to staging_)
    void build(Entry& entry, unsigned entryIdx, const Builder& builder);
    bool ensureBuffer(std::size_t bytes);
    /// isCheck: the kept vertices of the visible nodes against those built again now
    void check(const Builder& builder);
    void release();

    const unsigned width_, height_, chunksX_, stride_, numGroups_;
    /// Offsets seen (one set of entries each)
    std::vector<std::pair<int, int>> slots_;
    unsigned lastSlot_ = 0;
    std::vector<Entry> entries_;
    std::vector<Run> runs_;
    std::vector<std::vector<int>> firsts_, counts_;
    /// Build: the new vertices of this prepare, per group the vertices of the entry being built
    std::vector<char> staging_;
    /// isCheck: the content of the buffer object
    std::vector<char> mirror_;
    std::vector<std::vector<char>> groupData_;
    std::vector<unsigned> touched_;
    std::vector<std::size_t> touchedIdx_;
    std::vector<unsigned> built_;
    gl::Buffer buffer_;
    std::size_t capacity_ = 0, capacityHint_ = 0, used_ = 0;
};

} // namespace graphicsMod::nodeCache
