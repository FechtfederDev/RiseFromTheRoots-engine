// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/MaskProgram.h"
#include <glad/glad.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

/// Batch of the mask pass (captureMask::beginBatch): the sprite draws of the objects drawn from the object list are
/// collected into runs of draws that share their state (kind, texture, map, write mask), a run is drawn with one call.
/// A draw joins the last run of its state only if no draw between them may cover the same pixels where their order
/// matters, so every pixel ends as the draws one by one left it:
///
/// - a body (red = layer, green and blue cleared, alpha = light or not written) keeps its place against every draw,
/// - a shadow mark (blue only, blend MAX: the strongest shadow) only against bodies (the maximum of the marks does not
///   depend on their order, player colors write green only),
/// - a player color (green only) against bodies and player colors.
///
/// Where draws may cover the same pixels follows from their bounding boxes on a coarse grid of the drawing space (the
/// cells wrap around, so a far away draw may count as near: never wrong, only joined less). No depth buffer for the
/// order: with one attached llvmpipe rasterizes the edges of the quads differently (0.01-0.07 % of the mask pixels at
/// zoom 0.5-1.5).
///
/// Only the data: no GL here (captureMask draws it). Display only, nothing of the game changes.
namespace graphicsMod::maskBatch {

enum class Kind : uint8_t
{
    Body,
    Shadow,
    Player
};
constexpr unsigned NUM_KINDS = 3;

/// What the draws of a run share
struct Key
{
    Kind kind = Kind::Body;
    /// Texture on unit 0 and map on unit 1 (wall light, 0: none)
    unsigned texture = 0;
    unsigned light = 0;
    /// Write mask of the draws (red, green, blue, alpha)
    std::array<GLboolean, 4> mask{};
    /// Draws of the light or the sun (wall light) with their uniforms (maskProgram::setUniforms: map scale, steps,
    /// full shadow), else none
    bool lit = false;
    std::array<GLfloat, 5> uniforms{};

    bool operator==(const Key& o) const
    {
        return kind == o.kind && texture == o.texture && light == o.light && mask == o.mask && lit == o.lit
               && uniforms == o.uniforms; //-V550
    }
};

/// Hash of a key, equal for equal keys (the uniforms do not count: +0 and -0 are equal)
struct KeyHash
{
    size_t operator()(const Key& k) const;
};

/// Key of a draw with the values of the mask program
Key makeKey(Kind kind, unsigned texture, unsigned light, const std::array<GLboolean, 4>& mask,
            const maskProgram::Values& values);
/// The uniforms of a lit key as values of the mask program (all of them set, mode Sun)
maskProgram::Values uniformsOf(const Key& key);

/// Vertex: position (2), texture coordinate (2), maskProgram::DrawAttribute (3), writeBits of the write mask (1),
/// maskProgram::LightAttribute (3). Draw attribute and write bits are the 4 values of maskProgram::DRAW_ATTRIBUTE.
constexpr unsigned FLOATS_PER_VERTEX = 11;
/// Offsets of the draw attribute and the light attribute in a vertex (floats)
constexpr unsigned DRAW_OFFSET = 4;
constexpr unsigned LIGHT_OFFSET = 8;
/// The channels of a write mask as in MaskProgram.batch.frag.glsl: red 1, green 2, blue 4, alpha 8
GLfloat writeBits(const std::array<GLboolean, 4>& mask);
/// Edge of a cell of the grid in units of the drawing space, and cells per side (wrapping around)
constexpr float CELL_SIZE = 32.f;
constexpr unsigned GRID_SIZE = 128;

/// Draws of one key drawn with one call: first vertex and count of each in the vertices of the batch are
/// Batch::getFirsts() and getCounts() from begin on, size of them
struct Run
{
    Key key;
    size_t begin = 0;
    size_t size = 0;
};

class Batch
{
public:
    Batch();
    /// Adds a draw of count vertices from vertex first of the arrays (2 floats per vertex each) with the values of the
    /// mask program
    void add(const Key& key, const maskProgram::Values& values, const GLfloat* vertices, const GLfloat* texCoords,
             GLint first, GLsizei count);
    bool empty() const { return draws_.empty(); }
    size_t getNumDraws() const { return draws_.size(); }
    /// The vertices of all draws in the order they were added
    const std::vector<GLfloat>& getVertices() const { return vertices_; }
    /// The runs in the order to draw them, with the first vertices and counts of their draws (computed by getRuns)
    const std::vector<Run>& getRuns();
    const std::vector<GLint>& getFirsts() const { return firsts_; }
    const std::vector<GLsizei>& getCounts() const { return counts_; }
    /// Empties the batch (keeping its memory)
    void clear();

private:
    struct Draw
    {
        unsigned run;
        GLint first;
        GLsizei count;
    };
    /// Per cell: the last run of each kind with a draw there (1-based, 0: none), valid in the batch `epoch` only
    struct Cell
    {
        uint32_t epoch = 0;
        std::array<uint32_t, NUM_KINDS> last{};
    };
    std::vector<GLfloat> vertices_;
    std::vector<Draw> draws_;
    std::vector<Run> runs_;
    /// Per key the last run of it (1-based), open addressing over a power of two slots, valid in the batch `epoch`
    /// only. A key that is not equal to itself (NaN in the uniforms) is never found, it starts a run each time.
    struct Slot
    {
        uint32_t epoch = 0;
        unsigned run = 0;
        Key key;
    };
    std::vector<Slot> slots_;
    size_t numKeys_ = 0;
    /// The slot of key, or the free slot to put it in
    size_t findSlot(const Key& key) const;
    void growSlots();
    std::vector<Cell> grid_;
    uint32_t epoch_ = 1;
    /// The cells of the last draw. The draws of a sprite (shadow, body, player color) cover the same cells: their marks
    /// wait here until a draw covers other cells, and the latest runs there are known without visiting the cells.
    struct Box
    {
        bool isValid = false;
        int64_t x0 = 0, x1 = 0, y0 = 0, y1 = 0;
        /// Per kind the latest run in the cells, the waiting marks included (valid only if hasLatest)
        bool hasLatest = false;
        std::array<uint32_t, NUM_KINDS> latest{};
        /// Per kind the latest run of the draws whose marks wait (0: none)
        std::array<uint32_t, NUM_KINDS> waiting{};
    };
    Box box_;
    /// Makes the cells [x0, x1] x [y0, y1] the box, writing the waiting marks of another box into its cells first
    void setBox(int64_t x0, int64_t x1, int64_t y0, int64_t y1);
    /// The latest run of each kind in the cells of the box, the waiting marks included
    const std::array<uint32_t, NUM_KINDS>& latestInBox();
    std::vector<GLint> firsts_;
    std::vector<GLsizei> counts_;
    std::vector<size_t> cursor_;
};

} // namespace graphicsMod::maskBatch
