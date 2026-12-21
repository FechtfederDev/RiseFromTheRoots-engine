// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/EffectBatch.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/SpriteBatch.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace graphicsMod::effectBatch {

namespace {
    /// Grid for the quick test of a sprite against the collected effects: cells of CELL units, GRID x GRID cells
    /// repeating over the world (a repeat only costs an exact test)
    constexpr float CELL = 64.f;
    constexpr int GRID = 64;
    /// A sprite spanning more cells is tested against every effect
    constexpr int MAX_CELLS = 16;

    struct Item
    {
        const Kind* kind;
        unsigned index;
        Box box;
    };

    struct State
    {
        bool collecting = false;
        const Cover* cover = nullptr;
        std::vector<Item> items;
        std::vector<GLfloat> vertices, coords;
        std::array<uint16_t, GRID * GRID> grid{};
        Stats stats;
        // (reused by flush)
        std::vector<unsigned> kinds;
        std::vector<Box> boxes;
        std::vector<const Kind*> kindOf;
    };

    State& state()
    {
        static State s;
        return s;
    }

    int cellOf(float v) { return static_cast<int>(std::floor(v / CELL)); }

    unsigned slot(int cx, int cy)
    {
        return static_cast<unsigned>(cy & (GRID - 1)) * GRID + static_cast<unsigned>(cx & (GRID - 1));
    }

    /// Adds (+1) or removes (-1) a box in the grid
    void mark(State& s, const Box& b, int delta)
    {
        const int cx0 = cellOf(b.x0 - 1.f), cx1 = cellOf(b.x1 + 1.f);
        const int cy0 = cellOf(b.y0 - 1.f), cy1 = cellOf(b.y1 + 1.f);
        for(int cy = cy0; cy <= std::min(cy1, cy0 + GRID - 1); cy++)
            for(int cx = cx0; cx <= std::min(cx1, cx0 + GRID - 1); cx++)
                s.grid[slot(cx, cy)] = static_cast<uint16_t>(s.grid[slot(cx, cy)] + delta);
    }

    /// True if the box overlaps a collected effect
    bool hits(const State& s, const Box& b)
    {
        const int cx0 = cellOf(b.x0 - 1.f), cx1 = cellOf(b.x1 + 1.f);
        const int cy0 = cellOf(b.y0 - 1.f), cy1 = cellOf(b.y1 + 1.f);
        if((cx1 - cx0 + 1) * (cy1 - cy0 + 1) <= MAX_CELLS)
        {
            bool any = false;
            for(int cy = cy0; cy <= cy1 && !any; cy++)
                for(int cx = cx0; cx <= cx1 && !any; cx++)
                    any = s.grid[slot(cx, cy)] != 0;
            if(!any)
                return false;
        }
        return std::any_of(s.items.begin(), s.items.end(), [&b](const Item& it) { return overlaps(it.box, b); });
    }
} // namespace

Quad makeQuad(int originX, int originY, float left, float right, float bottom, float top)
{
    const std::array<std::array<float, 2>, 4> local = {{{left, top}, {left, bottom}, {right, bottom}, {right, top}}};
    Quad q;
    for(unsigned i = 0; i < 4; i++)
    {
        q.vertices[i * 2] = static_cast<float>(originX) + local[i][0];
        q.vertices[i * 2 + 1] = static_cast<float>(originY) - local[i][1];
        q.coords[i * 2] = local[i][0];
        q.coords[i * 2 + 1] = local[i][1];
    }
    return q;
}

Box boxOf(const GLfloat* vertices, unsigned numVertices)
{
    Box b{vertices[0], vertices[1], vertices[0], vertices[1]};
    for(unsigned i = 1; i < numVertices; i++)
    {
        b.x0 = std::min(b.x0, vertices[i * 2]);
        b.x1 = std::max(b.x1, vertices[i * 2]);
        b.y0 = std::min(b.y0, vertices[i * 2 + 1]);
        b.y1 = std::max(b.y1, vertices[i * 2 + 1]);
    }
    return b;
}

bool overlaps(const Box& a, const Box& b)
{
    return a.x0 < b.x1 + 1.f && b.x0 < a.x1 + 1.f && a.y0 < b.y1 + 1.f && b.y0 < a.y1 + 1.f;
}

std::vector<unsigned> makeRuns(const std::vector<unsigned>& kinds, const std::vector<Box>& boxes)
{
    std::vector<unsigned> runOf(kinds.size());
    // per run its kind and its effects
    std::vector<unsigned> runKind;
    std::vector<std::vector<unsigned>> members;
    for(unsigned i = 0; i < kinds.size(); i++)
    {
        // last run of the kind
        int last = -1;
        for(int r = static_cast<int>(runKind.size()) - 1; r >= 0; r--)
        {
            if(runKind[r] == kinds[i])
            {
                last = r;
                break;
            }
        }
        bool free = last >= 0;
        for(unsigned r = static_cast<unsigned>(last + 1); free && r < runKind.size(); r++)
            free = std::none_of(members[r].begin(), members[r].end(),
                                [&](unsigned j) { return overlaps(boxes[i], boxes[j]); });
        if(free)
        {
            runOf[i] = static_cast<unsigned>(last);
            members[last].push_back(i);
        } else
        {
            runOf[i] = static_cast<unsigned>(runKind.size());
            runKind.push_back(kinds[i]);
            members.push_back({i});
        }
    }
    return runOf;
}

void setCover(const Cover* cover)
{
    state().cover = cover;
}

void begin()
{
    State& s = state();
    // (a batch left over from an image that was not finished is dropped)
    for(const Item& it : s.items)
        it.kind->clear();
    s.items.clear();
    s.vertices.clear();
    s.coords.clear();
    s.grid.fill(0);
    s.collecting = true;
}

void end()
{
    State& s = state();
    if(!s.collecting)
        return;
    flush();
    s.collecting = false;
}

bool isCollecting()
{
    return state().collecting;
}

void add(const Kind& kind, unsigned item, const Quad& quad)
{
    State& s = state();
    const Box box = boxOf(quad.vertices.data(), 4);
    s.items.push_back(Item{&kind, item, box});
    s.vertices.insert(s.vertices.end(), quad.vertices.begin(), quad.vertices.end());
    s.coords.insert(s.coords.end(), quad.coords.begin(), quad.coords.end());
    if(s.collecting)
        mark(s, box, 1);
    else
        flush();
}

void flush()
{
    // (the sprites collected before the effects come first)
    spriteBatch::flush();
    State& s = state();
    if(s.items.empty())
        return;
    // Runs of one kind (any id per kind: its address)
    s.kinds.clear();
    s.boxes.clear();
    s.kindOf.clear();
    for(const Item& it : s.items)
    {
        auto k = std::find(s.kindOf.begin(), s.kindOf.end(), it.kind);
        if(k == s.kindOf.end())
            k = s.kindOf.insert(s.kindOf.end(), it.kind);
        s.kinds.push_back(static_cast<unsigned>(k - s.kindOf.begin()));
        s.boxes.push_back(it.box);
    }
    const std::vector<unsigned> runOf = makeRuns(s.kinds, s.boxes);
    const unsigned numRuns = runOf.empty() ? 0u : *std::max_element(runOf.begin(), runOf.end()) + 1u;

    // As each effect drawn alone: the quads from client arrays, no alpha test (soft edges)
    GLint prevBuffer = 0;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    const GLboolean alphaTest = glIsEnabled(GL_ALPHA_TEST);
    if(alphaTest)
        glDisable(GL_ALPHA_TEST);
    glVertexPointer(2, GL_FLOAT, 0, s.vertices.data());
    glTexCoordPointer(2, GL_FLOAT, 0, s.coords.data());
    const auto drawRuns = [&](void (*blend)()) {
        for(unsigned r = 0; r < numRuns; r++)
        {
            const Kind* kind = nullptr;
            for(unsigned i = 0; i < s.items.size(); i++)
            {
                if(runOf[i] != r)
                    continue;
                if(!kind)
                {
                    kind = s.items[i].kind;
                    kind->begin();
                    if(blend)
                        blend();
                }
                kind->draw(s.items[i].index, static_cast<GLint>(i * 4u));
            }
            if(kind)
                kind->end();
        }
    };
    drawRuns(nullptr);
    if(s.cover)
    {
        s.cover->bind();
        drawRuns(s.cover->blend);
        s.cover->unbind();
    }
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if(alphaTest)
        glEnable(GL_ALPHA_TEST);
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(prevBuffer));
    glUseProgram(0);

    s.stats.effects += static_cast<unsigned>(s.items.size());
    s.stats.runs += numRuns;
    s.stats.batches++;
    for(const Kind* kind : s.kindOf)
        kind->clear();
    if(s.collecting)
    {
        for(const Item& it : s.items)
            mark(s, it.box, -1);
    }
    s.items.clear();
    s.vertices.clear();
    s.coords.clear();
}

void beforeSprite(const frame::SpriteArrays* arrays, GLsizei numVertices, unsigned texture)
{
    State& s = state();
    if(s.items.empty())
        return;
    if(arrays && !hits(s, boxOf(arrays->vertices, static_cast<unsigned>(numVertices))))
        return;
    const GLvoid* vertices = arrays ? arrays->vertices : nullptr;
    const GLvoid* texCoords = arrays ? arrays->texCoords : nullptr;
    bool colors = arrays && arrays->colors;
    if(!arrays)
    {
        GLvoid* p = nullptr;
        glGetPointerv(GL_VERTEX_ARRAY_POINTER, &p);
        vertices = p;
        glGetPointerv(GL_TEXTURE_COORD_ARRAY_POINTER, &p);
        texCoords = p;
        colors = glIsEnabled(GL_COLOR_ARRAY) == GL_TRUE;
    }
    // (the quads of the batch have no colors)
    if(colors)
        glDisableClientState(GL_COLOR_ARRAY);
    flush();
    if(colors)
        glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(2, GL_FLOAT, 0, vertices);
    glTexCoordPointer(2, GL_FLOAT, 0, texCoords);
    // (the fire unbinds its textures)
    VIDEODRIVER.bindTexture(texture);
}

void beforeOther()
{
    flush();
}

Stats getStats()
{
    State& s = state();
    const Stats result = s.stats;
    s.stats = Stats{};
    return result;
}

} // namespace graphicsMod::effectBatch
