// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/frame/SpriteDraw.h"
#include <glad/glad.h>
#include <cstdint>
#include <vector>

/// Sprites of the objects of an image drawn from one buffer object (the image of the world with the graphics mod on,
/// not the mask pass): between begin() and end() the sprite classes hand their vertex arrays to the sprite hook
/// instead of setting up client arrays, the batch copies them and draws them when something else is drawn (flush()):
/// one upload, the arrays set once, then the draws in their order.
///
/// - Every sprite keeps its own draw (consecutive sprites of the same texture and alpha test in one
///   glMultiDrawArrays, which draws them one by one) and its place: nothing is reordered, so the image stays exactly as
///   with the sprites drawn at once.
/// - What else draws in the objects (the batch of fire and smoke, text) draws this batch first.
/// - A sprite with a constant color (glColor) gets it per vertex; the current color is set to the last one at the end,
///   as drawing the sprites at once would leave it.
///
/// Without buffer objects or glMultiDrawArrays nothing is collected (the sprites draw as before). Display only,
/// nothing of the game changes.
namespace graphicsMod::spriteBatch {

/// A vertex of the buffer: position, texture coordinate, color
struct Vertex
{
    GLfloat x, y, u, v;
    GLubyte color[4];
};

/// Byte of a color of a vertex with a soft edge (Draw::softEdge) that is white: the range above holds the light added
constexpr GLubyte SOFT_EDGE_WHITE = 127;

/// Appends the vertices of a sprite (numVertices vertices from arrays: 2 floats each, colors 4 bytes each or
/// arrays.color)
void appendVertices(std::vector<Vertex>& vertices, GLsizei numVertices, const frame::SpriteArrays& arrays);

/// How a draw of the batch blends with what is drawn under it
enum class Blend
{
    /// Over it with the alpha of the texture, as the sprites draw
    Normal,
    /// Multiplied by twice the color of the texture, its alpha kept (128 keeps it; alpha 0 left out by the alpha test)
    Shade,
    /// Added to it: the texture times the color, with the alpha of both as the weight (lighter leaves in a gust)
    add,
    /// Takes its opacity out of a layer (Target::Layer), draws nothing onto the image
    Erase
};
/// What a batch is drawn onto
enum class Target
{
    /// The image of the world
    Image,
    /// A transparent layer laid over the image afterwards: color premultiplied, alpha the opacity
    Layer
};
/// A sprite of the batch: its vertices in the buffer and its state
struct Draw
{
    unsigned texture = 0;
    /// Alpha test GL_GREATER minAlpha (0: as outside of the batch)
    GLfloat minAlpha = 0.f;
    GLint first = 0;
    GLsizei count = 0;
    Blend blend = Blend::Normal;
    /// Drawn with the program of the soft edge (bindSoftEdge)
    bool softEdge = false;
};

/// The data of a batch, without GL
class Batch
{
public:
    void clear();
    bool empty() const { return draws_.empty(); }
    /// Copies a sprite (appendVertices). A draw that shades leaves the current color after the batch as it is.
    void add(unsigned texture, GLsizei numVertices, const frame::SpriteArrays& arrays, GLfloat minAlpha,
             Blend blend = Blend::Normal);
    /// The same with a soft edge (spriteBatch::addSoftEdge)
    void addSoftEdge(unsigned texture, GLsizei numVertices, const frame::SpriteArrays& arrays,
                     const GLubyte* lightColors, GLfloat minAlpha);
    /// Copies draw of batch to take its opacity out of a layer (Blend::Erase), with the alpha test minAlpha
    void addErasing(const Batch& batch, const Draw& draw, GLfloat minAlpha);
    const std::vector<Vertex>& getVertices() const { return vertices_; }
    const std::vector<Draw>& getDraws() const { return draws_; }
    /// Index of the draw a run of consecutive draws of the same texture, alpha test, blending and edge ends before,
    /// from begin
    size_t runEnd(size_t begin) const;
    /// The current color after drawing the batch: the constant color of its last sprite with one (hasColor)
    bool hasColor() const { return hasColor_; }
    const GLubyte* getColor() const { return color_; }

private:
    std::vector<Vertex> vertices_;
    std::vector<Draw> draws_;
    bool hasColor_ = false;
    GLubyte color_[4] = {255, 255, 255, 255};
};

/// Begin of the objects of an image (objectHook::beginObjects, image with the mod on, not the mask pass)
void begin();
/// End of the objects: draws what is collected
void end();
/// True between begin and end if the batch works in this context
bool isCollecting();
/// The sprites collected since the batch was drawn last
const Batch& getCollected();
/// Collects a sprite instead of drawing it (spriteHook::collect); only while collecting
void add(unsigned texture, GLsizei numVertices, const frame::SpriteArrays& arrays, GLfloat minAlpha,
         Blend blend = Blend::Normal);
/// True if sprites with a soft edge can be drawn: there is the program of it in this context
bool hasSoftEdge();
/// Collects a sprite with a soft edge (only if hasSoftEdge): its alpha rises from 0 above the alpha test, so the edge
/// of a moving sprite fades in. lightColors (4 bytes per vertex, the alpha ignored; may be null) add to the colors of
/// the sprite: a sum above 255 brightens the texture.
void addSoftEdge(unsigned texture, GLsizei numVertices, const frame::SpriteArrays& arrays, const GLubyte* lightColors,
                 GLfloat minAlpha);
/// Binds the program of the soft edge with the alpha test minAlpha, which it does itself: the alpha test of the fixed
/// function is to be off (GL_GREATER 0). False if there is no such program in this context (hasSoftEdge): then nothing
/// is bound and the sprite draws with the alpha test.
bool bindSoftEdge(GLfloat minAlpha);
/// Unbinds it (glUseProgram(0): the sprites draw with the fixed function)
void unbindSoftEdge();
/// True if the batch can draw with Blend::Shade in this context (separate blending of the alpha)
bool canShade();
/// True if a batch can be drawn onto a layer in this context (separate blending of the alpha)
bool canDrawLayer();
/// Draws what is collected (before anything else draws in the objects)
void flush();
/// Draws batch onto target, bound now, with the vertex and texture coordinate arrays on (as in the world); leaves the
/// blending of the sprites and the current color as drawing them at once would
void draw(const Batch& batch, Target target);

struct Stats
{
    unsigned sprites = 0;
    unsigned draws = 0;
    unsigned batches = 0;
};
/// Counts since the last call
Stats getStats();

} // namespace graphicsMod::spriteBatch
