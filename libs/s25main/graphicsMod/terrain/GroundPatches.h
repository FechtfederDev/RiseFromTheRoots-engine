// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/frame/SpriteDraw.h"
#include <glad/glad.h>
#include <array>
#include <vector>

namespace graphicsMod::frame {
struct FrameContext;
}
namespace graphicsMod::spriteBatch {
class Batch;
}

/// Ground patches of the objects in the world (hdAssets::GroundPatch, the sand of a charcoal pile): the patches of the
/// objects of an image are collected before the objects are drawn and drawn onto the ground at once, so the patches of
/// objects close to each other become one area with one rim. The objects draw their bodies after that. Display only,
/// nothing of the game changes.
///
/// - In the sand of the landscape (switch ground_patch_terrain, the HD ground of the sand terrain, FrameContext
///   world.sandPaint): each patch filled with that ground in world coordinates, shaded as the ground at its node, its
///   edge a noisy soft fade into the ground under it. Patches over each other show the same sand, there is no rim.
/// - Else in the pixels of the patches: each whole first, then the cores of all of them, so the frayed rim of a patch
///   shows only where no other patch lies.
namespace graphicsMod::groundPatches {

/// The patches of the objects of an image, and the program that draws them in the sand. Kept from image to image by its
/// owner (the object hook), which releases its GL objects with the context.
class Patches
{
public:
    /// Removes the patches (the program stays)
    void clear() { quads_.clear(); }
    bool empty() const { return quads_.empty(); }
    size_t size() const { return quads_.size(); }
    /// Shade of the ground of the patches added from now on (1: flat ground, as the terrain shades its nodes)
    void setShade(float shade) { shade_ = shade; }
    /// The patch of a sprite (texture.patch, not 0) drawn from arrays: its first quad, the one of the body (the player
    /// color has none)
    void add(const frame::SpriteTexture& texture, const frame::SpriteArrays& arrays);
    /// Adds the draws of the patches in their pixels to batch in the order they are drawn: each whole in the order of
    /// adding, then their cores in the same order
    void appendTo(spriteBatch::Batch& batch) const;
    /// Draws the patches onto what is drawn so far, the objects drawn offset world pixels left and up of the world.
    /// False if they cannot be drawn in this context (no sprite batch): then nothing is drawn.
    bool draw(const frame::FrameContext& context, const PointF& offset);
    /// Releases the GL objects (the context is gone or about to go)
    void releaseGl() noexcept;

private:
    /// Vertices of the quad of a patch
    static constexpr size_t QUAD_VERTICES = 4;
    struct Quad
    {
        unsigned texture = 0;
        unsigned core = 0;
        unsigned cover = 0;
        float shade = 1.f;
        std::array<GLfloat, 2 * QUAD_VERTICES> vertices{};
        std::array<GLfloat, 2 * QUAD_VERTICES> texCoords{};
        std::array<GLubyte, 4 * QUAD_VERTICES> colors{};
    };
    template<typename AddDraw>
    void addDraws(const AddDraw& addDraw) const;
    /// The program of the patches in the sand, built when first drawn
    struct Sand
    {
        bool tried = false;
        gl::Program program;
        GLint offset = -1, groundY = -1;
    };
    bool ensureProgram();
    /// In the sand of the landscape: false if its program is not there
    bool drawInSand(const frame::FrameContext& context, const PointF& offset);
    std::vector<Quad> quads_;
    float shade_ = 1.f;
    Sand sand_;
};

} // namespace graphicsMod::groundPatches
