// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/SpriteBatch.h"
#include "graphicsMod/core/GlFramebuffer.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/frame/SpriteDraw.h"
#include <glad/glad.h>
#include <bitset>
#include <cstddef>

/// Signs of the interface that stand among the objects of the world (the floating symbols of the construction aid).
/// The look of the world (cloud shadows, light, colour balance) must not fall on them, so they are drawn after it; but
/// the objects in front of them hide them as if they had been drawn in their place in the order of the objects.
///
/// While the objects of an image are drawn, the signs are kept (add) and after them every sprite that may lie over one
/// of them (cover). After the look both are drawn in this order into a transparent layer: a sign covers it, a sprite
/// takes its own opacity out of it, soft edges and the frames of a blended sway included. The layer is then laid over
/// the image. Without a sprite over a sign, or if the driver lacks something, the signs are drawn onto the image.
///
/// Display only: nothing here goes into game state, savegames, replays or network. Without signs nothing is kept,
/// allocated or drawn. The shadows of the objects do not hide a sign, nor do smoke and fire.
namespace graphicsMod::signLayer {

/// The signs of an image and the sprites over them in the order drawn, without GL
class Signs
{
public:
    void clear();
    bool empty() const { return batch_.empty(); }
    /// A quad of a sign (4 vertices, arrays.color)
    void add(unsigned texture, const frame::SpriteArrays& arrays);
    /// The sprites of batch from draw number first on are drawn now: those that may lie over a sign added before hide
    /// it where their texture is more opaque than minAlpha and their own alpha test
    void cover(const spriteBatch::Batch& sprites, size_t first, GLfloat minAlpha);
    /// Some sprite may lie over a sign
    bool isCovered() const { return isCovered_; }
    /// The quads of the signs (Blend::Normal) and the sprites over them (Blend::Erase)
    const spriteBatch::Batch& getBatch() const { return batch_; }

private:
    /// Quick test of a sprite against the signs: cells of CELL x CELL pixels, GRID x GRID of them repeating over the
    /// world (a repeat only costs a sprite drawn in vain)
    static constexpr int CELL = 64;
    static constexpr int GRID = 128;

    template<class T_Func>
    static bool anyCell(const spriteBatch::Vertex* vertices, size_t numVertices, T_Func&& func);

    spriteBatch::Batch batch_;
    std::bitset<static_cast<size_t>(GRID) * GRID> cells_;
    bool isCovered_ = false;
};

/// Draws the signs of an image over its look. Owned by the object hook, released with the GL context.
class Renderer
{
public:
    /// The objects of an image start (not in a mask pass, the signs wait for the image it belongs to)
    void begin() { signs_.clear(); }
    /// Signs::add for the image being drawn
    void add(unsigned texture, const frame::SpriteArrays& arrays) { signs_.add(texture, arrays); }

    /// The sprites collected into the batch of the objects (spriteBatch::getCollected) from draw number first on hide
    /// the signs added before (Signs::cover)
    void cover(size_t first, GLfloat minAlpha);
    /// The same for a sprite drawn past that batch (numVertices vertices from arrays)
    void cover(unsigned texture, GLsizei numVertices, const frame::SpriteArrays& arrays, GLfloat minAlpha);

    /// Draws the signs of the image in the matrices of its objects and forgets them
    void draw();
    void releaseGl() noexcept { gl_ = Gl(); }

private:
    struct Gl
    {
        glFramebuffer::Functions fb;
        gl::Program program;
        GLint invSize = -1;
        gl::Texture layer;
        gl::Framebuffer fbo;
        int width = 0, height = 0;
    };

    void ensureProgram();
    void ensureLayer(int width, int height);
    void drawLayer() const;
    bool drawCovered();

    Signs signs_;
    Gl gl_;
};

} // namespace graphicsMod::signLayer
