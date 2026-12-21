// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include <glad/glad.h>
#include <array>

class glSmartBitmap;

/// How a sprite is drawn: what the sprite hook of the adapter (graphicsMod::spriteHook) hands to the parts of the mod
/// that take part in drawing the sprites (the cast shadows collect their silhouettes). Kept apart from the sprite hook,
/// so these parts need not include the adapter.
namespace graphicsMod::frame {

/// Texture a sprite is drawn with: its own or the HD replacement (same vertices, other texture)
struct SpriteTexture
{
    unsigned texture = 0;
    /// glArchivItem_Bitmap(_Player): size of the texture, texture coordinate = (position + margin) / texSize
    PointF texSize;
    /// glArchivItem_Bitmap: soft edges of an HD shadow reach this many pixels beyond the bitmap (see extendToMargin)
    int margin = 0;
    /// glSmartBitmap: texture coordinates in the layout of glSmartBitmap::texCoords
    const std::array<PointF, 8>* texCoords = nullptr;
    /// The HD replacement (soft alpha)
    bool hd = false;
    /// glSmartBitmap: the texture has the shadow of the original baked in (castShadow)
    bool bakedShadow = false;
    /// Where the origin of the sprite is drawn, the point it stands on (castShadow)
    Position foot;
    /// glSmartBitmap: the sprite (castShadow reads the lower edge of its body)
    const glSmartBitmap* smartBitmap = nullptr;
    /// HD replacement: light map of the wall light in the same layout (0: none), texture coordinate * lightScale
    unsigned light = 0;
    PointF lightScale = PointF(1.f, 1.f);
    /// HD replacement: height map and ground mask of the G-buffer in the same layout (0: none), texture coordinate *
    /// geometryScale
    unsigned height = 0;
    unsigned ground = 0;
    PointF geometryScale = PointF(1.f, 1.f);
    /// HD replacement drawn on its own whose entry lies on the ground (hdAssets::DirectTexture::flatShadow)
    bool flatShadow = false;
    /// HD replacement with a ground color (hdAssets::getGroundColorTexel, 0: none): the texture without the ground
    /// parts and the shade of the ground under them, in the same layout
    unsigned groundBody = 0;
    unsigned groundShade = 0;
    /// HD replacement with a ground patch (hdAssets::GroundPatch, 0: none): the patch, its core and the texture without
    /// the patch (0: nothing but the patch), in the layout of the texture
    unsigned patch = 0;
    unsigned patchCore = 0;
    unsigned patchCover = 0;
    unsigned patchBody = 0;
};

/// The vertex arrays the sprite class set up for the draw (glVertexPointer, glTexCoordPointer, glColorPointer or
/// glColor). The cast shadows read the sprite from here instead of asking GL: a GL query (glGetPointerv) waits for
/// the GL thread of the driver, once per sprite.
struct SpriteArrays
{
    const GLfloat* vertices = nullptr;  ///< 2 floats per vertex
    const GLfloat* texCoords = nullptr; ///< 2 floats per vertex
    const GLubyte* colors = nullptr;    ///< 4 bytes per vertex; nullptr: every vertex has `color`
    std::array<GLubyte, 4> color = {255, 255, 255, 255};
};

} // namespace graphicsMod::frame
