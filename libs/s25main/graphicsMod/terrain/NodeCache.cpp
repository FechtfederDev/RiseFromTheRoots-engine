// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/terrain/NodeCache.h"
#include "graphicsMod/core/DevConfig.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/StreamArrays.h"
#include <glad/glad.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <limits>

// Vertices of the visible nodes of the map kept over the frames in one buffer object (graphicsMod::nodeCache): the
// soft transitions and the water layer of the coast build them per node from data that changes only where the game
// changes the terrain (heights, shading, the fog of war) or the calm zone of the fine detail.

namespace graphicsMod::nodeCache {

namespace {
    /// Most offsets of the map kept at once (the views at the edges of a wrapping map: a few)
    constexpr unsigned MAX_SLOTS = 16;
    constexpr std::size_t NO_GROUP = std::numeric_limits<std::size_t>::max();

    std::vector<NodeCache*>& registry()
    {
        static std::vector<NodeCache*> caches;
        static const bool registered = (glContext::addReleaser(&NodeCache::releaseAll), true);
        (void)registered;
        return caches;
    }

    /// Binds the buffer object and binds the one bound before again at the end
    class BindScope
    {
    public:
        explicit BindScope(GLuint buffer)
        {
            glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prev_);
            glBindBuffer(GL_ARRAY_BUFFER, buffer);
        }
        ~BindScope() { glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(prev_)); }

    private:
        GLint prev_ = 0;
    };
} // namespace

namespace {
    bool checkBuild = false;
} // namespace

bool isOn()
{
    return devConfig::get().nodeCache != devConfig::Mode::Off && glGenBuffers && glBufferData && glBufferSubData;
}

bool isCheck()
{
    return devConfig::get().nodeCache == devConfig::Mode::Check;
}

bool isCheckBuild()
{
    return checkBuild;
}

/// The groups of the entry being built: the vertices of each group in groupData_
class NodeCache::EntrySink final : public Sink
{
public:
    EntrySink(NodeCache& cache, Entry& entry) : cache_(cache), entry_(entry) {}
    void add(unsigned group, const void* vertices, unsigned count) override
    {
        std::size_t& idx = cache_.touchedIdx_[group];
        if(idx == NO_GROUP)
        {
            idx = entry_.groups.size();
            entry_.groups.emplace_back();
            entry_.groups.back().id = group;
            cache_.groupData_[group].clear();
        }
        const char* data = static_cast<const char*>(vertices);
        std::vector<char>& out = cache_.groupData_[group];
        out.insert(out.end(), data, data + static_cast<std::size_t>(count) * cache_.stride_);
    }

private:
    NodeCache& cache_;
    Entry& entry_;
};

NodeCache::NodeCache(unsigned width, unsigned height, unsigned stride, unsigned numGroups)
    : width_(width), height_(height), chunksX_((width + CHUNK - 1) / CHUNK), stride_(stride), numGroups_(numGroups),
      firsts_(numGroups), counts_(numGroups), groupData_(numGroups), touchedIdx_(numGroups, NO_GROUP)
{
    registry().push_back(this);
}

NodeCache::~NodeCache()
{
    release();
    auto& caches = registry();
    caches.erase(std::remove(caches.begin(), caches.end(), this), caches.end());
}

void NodeCache::releaseAll(bool /*contextCurrent*/)
{
    for(NodeCache* cache : registry())
        cache->release();
}

void NodeCache::release()
{
    buffer_.reset();
    capacity_ = 0;
    clear();
}

void NodeCache::clear()
{
    for(Entry& entry : entries_)
        entry.valid = false;
    used_ = 0;
}

void NodeCache::beginFrame()
{
    runs_.clear();
    // (too many offsets kept: those of the next frames from the start)
    if(slots_.size() > MAX_SLOTS)
    {
        slots_.clear();
        entries_.clear();
        used_ = 0;
    }
}

unsigned NodeCache::findSlot(int offsetX, int offsetY)
{
    const std::pair<int, int> offset(offsetX, offsetY);
    if(lastSlot_ < slots_.size() && slots_[lastSlot_] == offset)
        return lastSlot_;
    const auto it = std::find(slots_.begin(), slots_.end(), offset);
    if(it != slots_.end())
        return lastSlot_ = static_cast<unsigned>(it - slots_.begin());
    slots_.push_back(offset);
    entries_.resize(slots_.size() * height_ * chunksX_);
    return lastSlot_ = static_cast<unsigned>(slots_.size() - 1);
}

void NodeCache::addNode(unsigned x, unsigned y, int offsetX, int offsetY)
{
    if(x >= width_ || y >= height_)
        return;
    const unsigned slot = findSlot(offsetX, offsetY);
    const auto entry = static_cast<unsigned>(entryIndex(slot, y, x / CHUNK));
    const unsigned k = x % CHUNK;
    if(!runs_.empty() && runs_.back().entry == entry && runs_.back().last + 1 == k)
        runs_.back().last = k;
    else
        runs_.push_back(Run{entry, k, k});
}

void NodeCache::invalidate(unsigned x, unsigned y)
{
    if(x >= width_ || y >= height_)
        return;
    for(unsigned slot = 0; slot < slots_.size(); slot++)
        entries_[entryIndex(slot, y, x / CHUNK)].valid = false;
}

void NodeCache::build(Entry& entry, unsigned entryIdx, const Builder& builder)
{
    const unsigned chunk = entryIdx % chunksX_;
    const unsigned y = entryIdx / chunksX_ % height_;
    const std::pair<int, int> offset = slots_[entryIdx / chunksX_ / height_];
    const unsigned x0 = chunk * CHUNK, n = std::min(CHUNK, width_ - x0);
    entry.groups.clear();
    EntrySink sink(*this, entry);
    for(unsigned k = 0; k < n; k++)
    {
        builder(x0 + k, y, offset.first, offset.second, sink);
        for(Group& g : entry.groups)
            g.prefix[k + 1] = static_cast<uint32_t>(groupData_[g.id].size() / stride_);
    }
    for(Group& g : entry.groups)
    {
        std::fill(g.prefix.begin() + n + 1, g.prefix.end(), g.prefix[n]);
        touchedIdx_[g.id] = NO_GROUP;
    }
    // (the groups one after the other; first is relative to the new vertices of this prepare until they are placed)
    entry.first = static_cast<uint32_t>(staging_.size() / stride_);
    for(Group& g : entry.groups)
    {
        g.start = static_cast<uint32_t>(staging_.size() / stride_ - entry.first);
        const std::vector<char>& data = groupData_[g.id];
        staging_.insert(staging_.end(), data.begin(), data.end());
    }
    entry.valid = true;
}

bool NodeCache::ensureBuffer(std::size_t bytes)
{
    if(buffer_.isValid() && capacity_ >= bytes)
        return true;
    if(!buffer_.isValid())
    {
        buffer_.create();
        if(!buffer_.isValid())
            return false;
    }
    capacity_ = std::max({capacityHint_, bytes + bytes / 2, capacity_ + capacity_ / 2});
    const BindScope bind(buffer_.get());
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(capacity_), nullptr, GL_DYNAMIC_DRAW);
    return true;
}

void NodeCache::check(const Builder& builder)
{
    static unsigned prepares = 0, differences = 0;
    prepares++;
    unsigned printed = 0;
    for(const Run& run : runs_)
    {
        if(std::find(built_.begin(), built_.end(), run.entry) != built_.end())
            continue;
        const Entry& kept = entries_[run.entry];
        Entry now;
        staging_.clear();
        checkBuild = true;
        build(now, run.entry, builder);
        checkBuild = false;
        const unsigned y = run.entry / chunksX_ % height_, x0 = run.entry % chunksX_ * CHUNK;
        const std::pair<int, int> offset = slots_[run.entry / chunksX_ / height_];
        for(const Group& g : kept.groups)
        {
            const auto it =
              std::find_if(now.groups.begin(), now.groups.end(), [&](const Group& n) { return n.id == g.id; });
            for(unsigned k = run.first; k <= run.last; k++)
            {
                const uint32_t n = g.prefix[k + 1] - g.prefix[k];
                const bool sameCount = it != now.groups.end() && it->prefix[k + 1] - it->prefix[k] == n;
                const bool same =
                  sameCount
                  && std::memcmp(mirror_.data() + (std::size_t(kept.first) + g.start + g.prefix[k]) * stride_,
                                 staging_.data() + (std::size_t(it->start) + it->prefix[k]) * stride_,
                                 std::size_t(n) * stride_)
                       == 0;
                if(same)
                    continue;
                differences++;
                if(printed++ < 8)
                    std::fprintf(stderr, "nodeCache: prepare %u: node %u,%u at %d,%d group %u kept %u vertices %s\n",
                                 prepares, x0 + k, y, offset.first, offset.second, g.id, n,
                                 sameCount ? "with other values" : "built now with another number");
            }
        }
    }
    staging_.clear();
    if(prepares % 600 == 1 || printed)
        std::fprintf(stderr, "nodeCache: check after %u prepares: %u differences\n", prepares, differences);
}

bool NodeCache::prepare(const Builder& builder)
{
    for(unsigned g = 0; g < numGroups_; g++)
    {
        firsts_[g].clear();
        counts_[g].clear();
    }
    const auto buildMissing = [&] {
        staging_.clear();
        built_.clear();
        for(const Run& run : runs_)
        {
            Entry& entry = entries_[run.entry];
            if(!entry.valid)
            {
                build(entry, run.entry, builder);
                built_.push_back(run.entry);
            }
        }
    };
    buildMissing();
    if(!staging_.empty())
    {
        if(!buffer_.isValid() || used_ + staging_.size() > capacity_)
        {
            // Full (or no buffer yet): all entries again, the visible ones from the start of a buffer that fits them
            clear();
            buildMissing();
            if(!ensureBuffer(staging_.size()))
            {
                clear();
                return false;
            }
        }
        const auto base = static_cast<uint32_t>(used_ / stride_);
        for(const unsigned idx : built_)
            entries_[idx].first += base;
        const BindScope bind(buffer_.get());
        streamArrays::bufferSubData(GL_ARRAY_BUFFER, used_, staging_.size(), staging_.data());
        if(isCheck())
        {
            mirror_.resize(std::max(mirror_.size(), used_ + staging_.size()));
            std::copy(staging_.begin(), staging_.end(), mirror_.begin() + static_cast<std::ptrdiff_t>(used_));
        }
        used_ += staging_.size();
    }
    if(!buffer_.isValid())
        return false;
    if(isCheck())
        check(builder);
    // Runs per group in the order of the nodes; runs that follow each other in the buffer object are one
    for(const Run& run : runs_)
    {
        const Entry& entry = entries_[run.entry];
        for(const Group& g : entry.groups)
        {
            const auto count = static_cast<int>(g.prefix[run.last + 1] - g.prefix[run.first]);
            if(count <= 0)
                continue;
            const auto first = static_cast<int>(entry.first + g.start + g.prefix[run.first]);
            std::vector<int>& firsts = firsts_[g.id];
            std::vector<int>& counts = counts_[g.id];
            if(!firsts.empty() && firsts.back() + counts.back() == first)
                counts.back() += count;
            else
            {
                firsts.push_back(first);
                counts.push_back(count);
            }
        }
    }
    return true;
}

} // namespace graphicsMod::nodeCache
