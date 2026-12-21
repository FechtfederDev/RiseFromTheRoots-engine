// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/MaskBatch.h"
#include "RTTR_Assert.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace graphicsMod::maskBatch {
namespace {
    static_assert((GRID_SIZE & (GRID_SIZE - 1)) == 0, "the grid wraps around with a mask");
    static_assert(DRAW_OFFSET + std::tuple_size_v<maskProgram::DrawAttribute> + 1 == LIGHT_OFFSET
                    && LIGHT_OFFSET + std::tuple_size_v<maskProgram::LightAttribute> == FLOATS_PER_VERTEX,
                  "draw attribute, write bits and light attribute fill the vertex");

    /// static_cast<int64_t>(std::floor(v)) without the call into the library where v fits (truncated towards zero
    /// exactly, one less if that was rounding up)
    int64_t floorToInt(const float v)
    {
        // Well below 2^63: the conversion to int64_t is defined
        constexpr float FITS_INT64 = 4e18f;
        if(!(std::abs(v) < FITS_INT64))
            return static_cast<int64_t>(std::floor(v));
        const auto t = static_cast<int64_t>(v);
        return static_cast<float>(t) > v ? t - 1 : t;
    }

    /// Cells [from, to] of an extent of the drawing space along one axis, all of them if it is longer than the grid
    /// (or not finite). One unit more on each side: a pixel on the edge of a box counts as covered.
    void cellRange(float lo, float hi, int64_t& from, int64_t& to)
    {
        lo -= 1.f;
        hi += 1.f;
        if(!std::isfinite(lo) || !std::isfinite(hi) || !(hi - lo < CELL_SIZE * static_cast<float>(GRID_SIZE - 1)))
        {
            from = 0;
            to = GRID_SIZE - 1;
            return;
        }
        from = floorToInt(lo / CELL_SIZE);
        to = floorToInt(hi / CELL_SIZE);
    }

    unsigned wrap(int64_t c) { return static_cast<unsigned>(static_cast<uint64_t>(c) & (GRID_SIZE - 1u)); }
} // namespace

size_t KeyHash::operator()(const Key& k) const
{
    // 2^64 divided by the golden ratio (Fibonacci hashing): spreads the bits of each part over the hash
    constexpr uint64_t MUL = 0x9e3779b97f4a7c15ull;
    uint64_t h = k.texture;
    h = h * MUL ^ k.light;
    unsigned bits = static_cast<unsigned>(k.kind) | (k.lit ? 4u : 0u);
    for(unsigned i = 0; i < k.mask.size(); i++)
        bits |= (k.mask[i] ? 8u : 0u) << i;
    h = (h * MUL ^ bits) * MUL;
    return static_cast<size_t>(h ^ (h >> 32));
}

Key makeKey(const Kind kind, const unsigned texture, const unsigned light, const std::array<GLboolean, 4>& mask,
            const maskProgram::Values& values)
{
    Key key;
    key.kind = kind;
    key.texture = texture;
    key.light = light;
    key.mask = mask;
    key.lit = values.mode == maskProgram::Mode::Light || values.mode == maskProgram::Mode::Sun;
    if(key.lit)
    {
        const bool sun = values.mode == maskProgram::Mode::Sun;
        key.uniforms = {values.lightScale[0], values.lightScale[1], sun ? values.steps : 0.f,
                        sun ? values.full[0] : 0.f, sun ? values.full[1] : 0.f};
    }
    return key;
}

GLfloat writeBits(const std::array<GLboolean, 4>& mask)
{
    unsigned bits = 0;
    for(unsigned i = 0; i < mask.size(); i++)
        bits |= (mask[i] ? 1u : 0u) << i;
    return static_cast<GLfloat>(bits);
}

maskProgram::Values uniformsOf(const Key& key)
{
    maskProgram::Values values;
    values.mode = maskProgram::Mode::Sun;
    values.lightScale = {key.uniforms[0], key.uniforms[1]};
    values.steps = key.uniforms[2];
    values.full = {key.uniforms[3], key.uniforms[4]};
    return values;
}

Batch::Batch() : slots_(1024), grid_(GRID_SIZE * GRID_SIZE) {}

size_t Batch::findSlot(const Key& key) const
{
    const size_t mask = slots_.size() - 1;
    for(size_t i = KeyHash()(key) & mask;; i = (i + 1) & mask)
    {
        const Slot& s = slots_[i];
        if(s.epoch != epoch_ || s.key == key)
            return i;
    }
}

void Batch::growSlots()
{
    std::vector<Slot> old(slots_.size() * 2);
    old.swap(slots_);
    for(const Slot& s : old)
    {
        if(s.epoch == epoch_)
            slots_[findSlot(s.key)] = s;
    }
}

void Batch::setBox(const int64_t x0, const int64_t x1, const int64_t y0, const int64_t y1)
{
    if(box_.isValid && box_.x0 == x0 && box_.x1 == x1 && box_.y0 == y0 && box_.y1 == y1)
        return;
    if(box_.isValid && box_.waiting != std::array<uint32_t, NUM_KINDS>{})
    {
        for(int64_t y = box_.y0; y <= box_.y1; y++)
        {
            Cell* row = &grid_[wrap(y) * GRID_SIZE];
            for(int64_t x = box_.x0; x <= box_.x1; x++)
            {
                Cell& c = row[wrap(x)];
                if(c.epoch != epoch_)
                {
                    c.epoch = epoch_;
                    c.last = {};
                }
                for(unsigned k = 0; k < NUM_KINDS; k++)
                    c.last[k] = std::max(c.last[k], box_.waiting[k]);
            }
        }
    }
    box_ = Box{true, x0, x1, y0, y1};
}

const std::array<uint32_t, NUM_KINDS>& Batch::latestInBox()
{
    RTTR_Assert(box_.isValid);
    if(box_.hasLatest)
        return box_.latest;
    std::array<uint32_t, NUM_KINDS> latest = box_.waiting;
    for(int64_t y = box_.y0; y <= box_.y1; y++)
    {
        const Cell* row = &grid_[wrap(y) * GRID_SIZE];
        for(int64_t x = box_.x0; x <= box_.x1; x++)
        {
            const Cell& c = row[wrap(x)];
            if(c.epoch != epoch_)
                continue;
            for(unsigned k = 0; k < NUM_KINDS; k++)
                latest[k] = std::max(latest[k], c.last[k]);
        }
    }
    box_.latest = latest;
    box_.hasLatest = true;
    return box_.latest;
}

void Batch::add(const Key& key, const maskProgram::Values& values, const GLfloat* vertices, const GLfloat* texCoords,
                const GLint first, const GLsizei count)
{
    if(count <= 0)
        return;
    float minX = std::numeric_limits<float>::max(), minY = minX;
    float maxX = std::numeric_limits<float>::lowest(), maxY = maxX;
    for(GLint v = first; v < first + count; v++)
    {
        minX = std::min(minX, vertices[2 * v]);
        maxX = std::max(maxX, vertices[2 * v]);
        minY = std::min(minY, vertices[2 * v + 1]);
        maxY = std::max(maxY, vertices[2 * v + 1]);
    }
    int64_t x0, x1, y0, y1;
    cellRange(minX, maxX, x0, x1);
    cellRange(minY, maxY, y0, y1);
    const auto kind = static_cast<unsigned>(key.kind);
    setBox(x0, x1, y0, y1);

    // The run to join: the last one of the key, if no later run has a draw in the cells where the order matters
    size_t slot = findSlot(key);
    const bool known = slots_[slot].epoch == epoch_;
    unsigned run = known ? slots_[slot].run : 0u;
    if(run && run != runs_.size())
    {
        const auto& last = latestInBox();
        uint32_t later = 0;
        switch(key.kind)
        {
            case Kind::Body: later = std::max({last[0], last[1], last[2]}); break;
            case Kind::Shadow: later = last[static_cast<unsigned>(Kind::Body)]; break;
            case Kind::Player:
                later = std::max(last[static_cast<unsigned>(Kind::Body)], last[static_cast<unsigned>(Kind::Player)]);
                break;
        }
        if(later > run)
            run = 0;
    }
    if(!run)
    {
        runs_.push_back(Run{key, 0, 0});
        run = static_cast<unsigned>(runs_.size());
        if(!known)
        {
            if(2 * (numKeys_ + 1) > slots_.size())
            {
                growSlots();
                slot = findSlot(key);
            }
            slots_[slot] = Slot{epoch_, run, key};
            numKeys_++;
        } else
            slots_[slot].run = run;
    }
    runs_[run - 1].size++;
    box_.waiting[kind] = std::max(box_.waiting[kind], run);
    if(box_.hasLatest)
        box_.latest[kind] = std::max(box_.latest[kind], run);

    draws_.push_back(Draw{run, static_cast<GLint>(vertices_.size() / FLOATS_PER_VERTEX), count});
    const maskProgram::DrawAttribute draw = maskProgram::drawAttribute(values);
    const maskProgram::LightAttribute light = maskProgram::lightAttribute(values);
    const GLfloat bits = writeBits(key.mask);
    // In pieces through a buffer (resizing the vertices would clear them first)
    constexpr GLint PIECE = 8;
    std::array<GLfloat, PIECE * FLOATS_PER_VERTEX> piece;
    for(GLint v = first; v < first + count;)
    {
        const GLint end = std::min(v + PIECE, first + count);
        GLfloat* out = piece.data();
        for(; v < end; v++, out += FLOATS_PER_VERTEX)
        {
            out[0] = vertices[2 * v];
            out[1] = vertices[2 * v + 1];
            out[2] = texCoords[2 * v];
            out[3] = texCoords[2 * v + 1];
            std::copy(draw.begin(), draw.end(), out + DRAW_OFFSET);
            out[DRAW_OFFSET + draw.size()] = bits;
            std::copy(light.begin(), light.end(), out + LIGHT_OFFSET);
        }
        vertices_.insert(vertices_.end(), piece.data(), out);
    }
}

const std::vector<Run>& Batch::getRuns()
{
    size_t begin = 0;
    for(Run& r : runs_)
    {
        r.begin = begin;
        begin += r.size;
    }
    firsts_.resize(draws_.size());
    counts_.resize(draws_.size());
    // Each draw at the next place of its run (the draws of a run keep their order)
    cursor_.resize(runs_.size());
    for(size_t i = 0; i < runs_.size(); i++)
        cursor_[i] = runs_[i].begin;
    for(const Draw& d : draws_)
    {
        const size_t at = cursor_[d.run - 1]++;
        firsts_[at] = d.first;
        counts_[at] = d.count;
    }
    return runs_;
}

void Batch::clear()
{
    vertices_.clear();
    draws_.clear();
    runs_.clear();
    numKeys_ = 0;
    firsts_.clear();
    counts_.clear();
    box_ = Box();
    if(++epoch_ == 0)
    {
        std::fill(grid_.begin(), grid_.end(), Cell());
        std::fill(slots_.begin(), slots_.end(), Slot());
        epoch_ = 1;
    }
}

} // namespace graphicsMod::maskBatch
