// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Rect.h"
#include "graphicsMod/frame/SpriteDraw.h"
#include <glad/glad.h>
#include <array>
#include <optional>

class glArchivItem_Bitmap;
class glArchivItem_BitmapBase;
class glSmartBitmap;
namespace graphicsMod::castShadow {
class Renderer;
}
namespace libsiedler2 {
class ArchivItem_BitmapBase;
}
namespace graphicsMod::objectList {
struct Entry;
}
namespace graphicsMod::groundPatches {
class Patches;
}

/// The graphics mod where sprites are drawn (glArchivItem_Bitmap, glArchivItem_Bitmap_Player, glSmartBitmap): the HD
/// replacement of the texture (hdAssets) and the mask pass (captureMask). The sprite classes ask for the texture, set
/// up their vertices as always and draw through draw(). Without HD graphics and outside the mask pass everything is
/// drawn exactly as in the original.
namespace graphicsMod::spriteHook {

/// Texture a sprite is drawn with (graphicsMod::frame::SpriteTexture)
using Texture = frame::SpriteTexture;

/// Texture of a single bitmap drawn directly (glArchivItem_Bitmap, glArchivItem_Bitmap_Player)
Texture getTexture(glArchivItem_BitmapBase& bmp);
/// The same for a draw of the bitmap whose origin is at origin: Texture::foot is origin, or the foot of a FootScope
Texture getTexture(glArchivItem_BitmapBase& bmp, const Position& origin);
/// glArchivItem_Bob: while an instance exists, the single bitmaps drawn stand on foot (Texture::foot), not on their own
/// origin: the overlay of a figure (ware, tool) is drawn higher up but stands where its body stands
class FootScope
{
public:
    explicit FootScope(const Position& foot);
    ~FootScope();
    FootScope(const FootScope&) = delete;
    FootScope& operator=(const FootScope&) = delete;

private:
    std::optional<Position> prev_;
};

/// While an instance exists, the single player bitmaps drawn are an attachment on top of body (the catapult on the roof
/// of the catapult house): they move by hdAssets::getAttachmentOffset, so they sit on the platform of the HD graphics.
/// Without HD graphics or without the fields they stay where the original draws them.
class AttachmentScope
{
public:
    explicit AttachmentScope(const glSmartBitmap& body);
    ~AttachmentScope();
    AttachmentScope(const AttachmentScope&) = delete;
    AttachmentScope& operator=(const AttachmentScope&) = delete;

private:
    const glSmartBitmap* prev_;
};
/// glArchivItem_Bitmap_Player::Draw: how far bmp is moved in pixels of the original, (0, 0) outside of an
/// AttachmentScope
PointF getAttachmentShift(const libsiedler2::ArchivItem_BitmapBase& bmp);

/// An effect of the mod drawn instead of single bitmaps of the original (the smoke and the fire of the objects in the
/// world, set by the object hook of the adapter around an object that has them)
class Replacement
{
public:
    /// True if the effect was drawn instead of bmp, whose origin is drawn at origin in color: the bitmap is left out
    virtual bool replace(const glArchivItem_Bitmap& bmp, const Position& origin, unsigned color) = 0;

protected:
    ~Replacement() = default;
};
/// While an instance exists, replace() asks replacement
class ReplaceScope
{
public:
    explicit ReplaceScope(Replacement& replacement);
    ~ReplaceScope();
    ReplaceScope(const ReplaceScope&) = delete;
    ReplaceScope& operator=(const ReplaceScope&) = delete;

private:
    Replacement* prev_;
};
/// While an instance exists, the sprites with a ground patch (Texture::patch) add it to patches instead of being drawn,
/// the other sprites are left out: the ground pass of the objects (groundPatches)
class PatchScope
{
public:
    explicit PatchScope(groundPatches::Patches& patches);
    ~PatchScope();
    PatchScope(const PatchScope&) = delete;
    PatchScope& operator=(const PatchScope&) = delete;

private:
    groundPatches::Patches* prev_;
};
/// While an instance exists, the sprites with a ground patch draw their texture without it (Texture::patchBody, nothing
/// if that is 0): their patch is on the ground already. The object list of the mask pass keeps the whole texture.
class BodyScope
{
public:
    BodyScope();
    ~BodyScope();
    BodyScope(const BodyScope&) = delete;
    BodyScope& operator=(const BodyScope&) = delete;

private:
    bool prev_;
};

/// glArchivItem_Bitmap::Draw, before anything else: true if an effect was drawn instead of bmp (see Replacement)
bool replace(const glArchivItem_Bitmap& bmp, const Position& origin, unsigned color);
/// Extends the areas of a single bitmap (size) drawn with this texture by its margin at the edges of the bitmap and
/// moves the source area into the texture. Without margin nothing changes.
void extendToMargin(const Texture& texture, const Extent& size, Rect& dstArea, Rect& srcArea);
/// glSmartBitmap::draw: draws the whole sprite bmp of the sprite caches at drawPt with color and playerColor, or
/// another frame of its animation where the mod gives it its own pace (graphicsMod::flagPace), or its animation
/// smoothly (graphicsMod::treePace)
void drawFrame(glSmartBitmap& bmp, const Position& drawPt, unsigned color, unsigned playerColor);
/// Texture of a sprite of the sprite caches (its own texture and coordinates). An HD texture with soft edges beyond the
/// sprite extends the areas of the draw call.
Texture getTexture(const glSmartBitmap& bmp, unsigned texture, const std::array<PointF, 8>& texCoords,
                   const Extent& size, Rect& dstArea, Rect& srcArea);

/// The vertex arrays the sprite class set up for the draw (graphicsMod::frame::SpriteArrays)
using Arrays = frame::SpriteArrays;

/// Told of each sprite before it is drawn (draw, collect), set by the object hook of the adapter round an object that
/// draws the sprites of several players and lights them one by one (a fight)
class Observer
{
public:
    /// A sprite in playerColor (0: none, a shadow or a bitmap without the layer of the player color) is drawn from
    /// numVertices vertices of arrays (nullptr: not known)
    virtual void onSprite(unsigned playerColor, const Arrays* arrays, GLsizei numVertices) = 0;

protected:
    ~Observer() = default;
};
/// While an instance exists, draw() and collect() tell observer of each sprite
class ObserveScope
{
public:
    explicit ObserveScope(Observer& observer);
    ~ObserveScope();
    ObserveScope(const ObserveScope&) = delete;
    ObserveScope& operator=(const ObserveScope&) = delete;

private:
    Observer* prev_;
};

/// While an instance exists, draw() and collect() hand each sprite to shadows (castShadow::Renderer::onSprite: set by
/// the object hook of the adapter from the begin to the end of the objects of an image). Without one every sprite is
/// drawn as in the original.
class ShadowScope
{
public:
    explicit ShadowScope(castShadow::Renderer& shadows);
    ~ShadowScope();
    ShadowScope(const ShadowScope&) = delete;
    ShadowScope& operator=(const ShadowScope&) = delete;

private:
    castShadow::Renderer* prev_;
};

/// Draws the sprite from the current vertex arrays (replaces glDrawArrays(GL_QUADS, 0, numVertices)): 4 vertices for
/// the body, 8 with the player color layer. shadow: the bitmap is a shadow (BobType::BitmapShadow), an HD shadow has
/// its strength in the alpha of the texture. arrays: the vertex arrays set up for this draw (nullptr: asked from GL).
void draw(const Texture& texture, GLsizei numVertices, unsigned playerColor = 0, bool shadow = false,
          const Arrays* arrays = nullptr);

/// Collects the sprite into the batch of the objects of the image (graphicsMod::spriteBatch) instead of drawing it:
/// does what draw() does, the draw itself comes with the batch. The sprite classes call it before they set up their
/// GL arrays. false: no batch, the sprite class draws as before (set up the arrays, then draw()).
bool collect(const Texture& texture, GLsizei numVertices, unsigned playerColor, bool shadow, const Arrays& arrays);

/// A quad of a single bitmap whose arrays are set up (4 vertices, no player color): collected into the batch of the
/// objects, else drawn now from these arrays with their color, as glArchivItem_Bitmap::draw draws a bitmap
void drawQuad(const Texture& texture, const Arrays& arrays);

/// Mask pass: draws a sprite of the object list (graphicsMod::objectList) as draw() would draw it in the mask pass,
/// from its recorded vertex arrays (objectList::glData, bound with objectList::bindData)
void drawListed(const objectList::Entry& sprite);

} // namespace graphicsMod::spriteHook
