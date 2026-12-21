// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/frame/SpriteDraw.h"
#include <glad/glad.h>
#include <array>
#include <vector>

/// Batch of the rendered fire and smoke (graphicsMod::fire, graphicsMod::smoke) in the object pass. Drawn one by one,
/// every plume and every fire switched the program, set the blending, the alpha test and the array buffer and asked GL
/// twice for its state (a query waits for the GL thread of the driver). Between begin() and end() (the objects of the
/// image, graphicsMod::objectHook) the effects only collect their quads and values; they are drawn in runs of one
/// program each: the state once per batch, the program once per run, per effect its uniforms and its draw.
///
/// The image stays the same as drawn one by one, bit for bit. Each effect keeps its own draw with the same vertices
/// (one client array, first vertex 4 * i) and the same uniforms. The order only changes where nothing overlaps:
/// - Before a sprite is drawn over a collected effect (its quad overlaps one, beforeSprite) or text is drawn
///   (beforeOther), the batch is drawn first.
/// - An effect joins the last run of its kind only if no quad of a later run overlaps its quad (makeRuns), else it
///   starts a new run. Within a run the effects keep their order.
/// Outside of begin()/end() an effect draws at once (a batch of its own).
namespace graphicsMod::effectBatch {

/// Quad of an effect: position in the world as the sprites (2 floats per vertex) and the local coordinates (x right,
/// h up from the origin) in texture coordinate 0
struct Quad
{
    std::array<GLfloat, 8> vertices{};
    std::array<GLfloat, 8> coords{};
};
/// Quad at origin with the local corners left..right, bottom..top in the order of the sprites of the game (left top,
/// left bottom, right bottom, right top)
Quad makeQuad(int originX, int originY, float left, float right, float bottom, float top);

/// How a kind of effect is drawn (one program). The effect that adds items of a kind owns it and its items; it
/// outlives the batch it adds to.
class Kind
{
public:
    /// Sets the program and the state of a run
    virtual void begin() = 0;
    /// Sets the uniforms of the item (index of the kind) and draws its quad from first
    virtual void draw(unsigned item, GLint first) = 0;
    /// Leaves the state as after a single effect
    virtual void end() = 0;
    /// Forgets the items after the batch was drawn
    virtual void clear() = 0;

protected:
    Kind() = default;
    ~Kind() = default;
    Kind(const Kind&) = default;
    Kind& operator=(const Kind&) = default;
};

/// A second target the effects are drawn into after the frame
class Cover
{
public:
    /// Makes it the target
    virtual void bind() const = 0;
    /// Sets the blending after each kind set its own (Kind::begin)
    virtual void blend() const = 0;
    /// Makes the frame the target again
    virtual void unbind() const = 0;

protected:
    Cover() = default;
    ~Cover() = default;
    Cover(const Cover&) = default;
    Cover& operator=(const Cover&) = default;
};
/// Draws the effects into cover as well until set again (nullptr: none). cover is not owned and outlives its use.
void setCover(const Cover* cover);

/// The objects of the image start: collect the effects from now on
void begin();
/// The objects are drawn: draw the collected effects, then draw at once again
void end();
/// True between begin() and end()
bool isCollecting();
/// Adds an effect (item of kind) with its quad. Outside of begin()/end() it is drawn at once.
void add(Kind& kind, unsigned item, const Quad& quad);
/// Draws the collected effects now (blending, alpha test and array buffer as after a single effect, program 0)
void flush();
/// A sprite is about to be drawn from these vertex arrays (graphicsMod::spriteHook::draw) with this texture: if its
/// quads overlap a collected effect, the batch is drawn first and the arrays, the color array and the texture of the
/// sprite are set again. arrays nullptr: always (the arrays are asked from GL).
void beforeSprite(const frame::SpriteArrays* arrays, GLsizei numVertices, unsigned texture);
/// Something else is about to be drawn whose area is not known (text): draws the collected effects. The caller sets
/// its vertex arrays after this call.
void beforeOther();

/// Bounding box of quads
struct Box
{
    float x0, y0, x1, y1;
};
/// Box of numVertices vertices (2 floats each)
Box boxOf(const GLfloat* vertices, unsigned numVertices);
/// True if the boxes overlap or lie closer than a pixel (conservative: a shared edge counts)
bool overlaps(const Box& a, const Box& b);
/// Run of each effect for the kinds (any ids) and boxes in drawing order: an effect joins the last run of its kind if
/// no effect of a later run overlaps it, else a new run starts. The runs are drawn in their order (0, 1, ...), the
/// effects of a run in their order.
std::vector<unsigned> makeRuns(const std::vector<unsigned>& kinds, const std::vector<Box>& boxes);

/// Effects, runs and batches drawn since the last call (for the status and the tests)
struct Stats
{
    unsigned effects = 0;
    unsigned runs = 0;
    unsigned batches = 0;
};
Stats getStats();

} // namespace graphicsMod::effectBatch
