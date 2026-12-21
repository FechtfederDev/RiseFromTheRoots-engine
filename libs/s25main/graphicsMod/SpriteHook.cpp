// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/SpriteHook.h"
#include "CaptureMask.h"
#include "RTTR_Assert.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/CastShadow.h"
#include "graphicsMod/EffectBatch.h"
#include "graphicsMod/GBuffer.h"
#include "graphicsMod/ObjectList.h"
#include "graphicsMod/SignLayer.h"
#include "graphicsMod/SpriteBatch.h"
#include "graphicsMod/WallLight.h"
#include "graphicsMod/flagpace/FlagPace.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/lavafoot/LavaFoot.h"
#include "graphicsMod/maplook/MapLook.h"
#include "graphicsMod/terrain/GroundPatches.h"
#include "graphicsMod/ui/UiTheme.h"
#include "graphicsMod/wind/ForestWind.h"
#include "graphicsMod/wind/TreePace.h"
#include "hd/HdAssets.h"
#include "ogl/glArchivItem_BitmapBase.h"
#include "ogl/glBitmapItem.h"
#include "ogl/glSmartBitmap.h"
#include <algorithm>
#include <cstdint>
#include <optional>

namespace graphicsMod::spriteHook {

namespace {
    /// Vertices of the quad of the body of a sprite (the quad of its player color follows)
    constexpr GLsizei QUAD_VERTICES = 4;
    /// Percent drawn of a sprite of the sprite caches (glSmartBitmap::drawPercent): the whole of it
    constexpr unsigned WHOLE_PERCENT = 100;
    Replacement* currentReplacement = nullptr;
    Observer* currentObserver = nullptr;
    castShadow::Renderer* currentShadows = nullptr;
    signLayer::Renderer* currentSigns = nullptr;
    std::optional<Position> currentFoot;
    const glSmartBitmap* currentAttachmentBody = nullptr;
    groundPatches::Patches* currentPatches = nullptr;
    bool drawsBodies = false;

    /// In the ground pass (PatchScope): adds the patch of the sprite, true if the sprite is not to be drawn
    bool collectPatch(const Texture& texture, const bool shadow, const Arrays* arrays)
    {
        if(!currentPatches)
            return false;
        if(texture.patch && !shadow && arrays)
            currentPatches->add(texture, *arrays);
        return true;
    }

    /// The texture a sprite is drawn with: without its ground patch inside a BodyScope (texture 0: nothing to draw)
    Texture getDrawnTexture(const Texture& texture)
    {
        if(!drawsBodies || !texture.patch)
            return texture;
        Texture result = texture;
        result.texture = texture.patchBody;
        // (the ground color belongs to the whole texture)
        result.groundBody = result.groundShade = 0;
        return result;
    }

    /// Alpha test of a sprite in the colours of the map look: without the shadow of the original drawn into it
    float getColourMinAlpha(const Texture& texture, const castShadow::SpriteUse use)
    {
        return (use == castShadow::SpriteUse::DrawBody || texture.bakedShadow) ? castShadow::BODY_MIN_ALPHA : 0.f;
    }

    /// True while the frame above of a blended sway is drawn, the objects collected into the batch without cast shadows
    /// (not in the mask pass, which keeps the shadows of the original)
    bool isFrameAboveWithoutCastShadows(const bool shadow)
    {
        const std::optional<float> share = treePace::getDrawnShare();
        return !shadow && share && !treePace::showsOriginalShadow(*share) && currentShadows
               && !currentShadows->isActive() && spriteBatch::isCollecting() && !captureMask::isActive();
    }

    /// A sprite drawn now handed to the cast shadows of the RendererScope (castShadow::Renderer::onSprite): how it is
    /// drawn, as always without them. A frame of a blended sway casts and covers in its share while the instance
    /// exists.
    class SpriteShadows
    {
    public:
        SpriteShadows(const Texture& texture, const GLsizei numVertices, const bool shadow, const Arrays* arrays)
        {
            if(!currentShadows)
                return;
            if(const std::optional<float> share = treePace::getDrawnShare())
                blend_.emplace(*currentShadows, *share);
            use_ = currentShadows->onSprite(texture, numVertices, shadow, arrays);
            // Without cast shadows the frame above of a blend is drawn as its body under a soft edge (addBody): only
            // the frame below shows the shadow of the original in its texture (treePace::showsOriginalShadow)
            if(isFrameAboveWithoutCastShadows(shadow) && spriteBatch::hasSoftEdge())
                use_ = castShadow::SpriteUse::DrawBody;
        }
        castShadow::SpriteUse getUse() const { return use_; }

    private:
        std::optional<castShadow::BlendScope> blend_;
        castShadow::SpriteUse use_ = castShadow::SpriteUse::Draw;
    };

    /// The body of a collected sprite into the batch (a rock in lava draws after what is collected before it and hides
    /// the signs behind it here, it is not in the batch) and into the colours of the map look, under their alpha test
    /// colourMinAlpha, with the quads as they are drawn
    void addBody(const unsigned texture, const GLsizei numVertices, const Arrays& arrays, const GLfloat minAlpha,
                 const GLfloat colourMinAlpha, const bool shadow)
    {
        const auto addToMapLook = [&](const GLsizei numDrawn, const Arrays& drawn) {
            if(!shadow)
                mapLook::addSprite(texture, numDrawn, colourMinAlpha, &drawn, treePace::getDrawnFadeShare());
        };
        if(!shadow && lavaFoot::isInLava())
        {
            spriteBatch::flush();
            if(lavaFoot::draw(texture, numVertices, arrays, minAlpha))
            {
                addToMapLook(numVertices, arrays);
                if(currentSigns)
                    currentSigns->cover(texture, numVertices, arrays, minAlpha);
                return;
            }
        }
        // A tree in a gust: its body in strips that lean, with lighter leaves
        if(!shadow && numVertices == QUAD_VERTICES && forestWind::currentSway())
        {
            // (kept: no allocations for each tree)
            static forestWind::Strips strips;
            if(forestWind::shear(arrays, numVertices, strips))
            {
                Arrays leaning = arrays;
                leaning.vertices = strips.vertices.data();
                leaning.texCoords = strips.texCoords.data();
                // (a constant color stays one, the batch leaves it as the current color)
                if(arrays.colors)
                    leaning.colors = strips.colors.data();
                const auto numStripVertices = static_cast<GLsizei>(strips.numVertices);
                addToMapLook(numStripVertices, leaning);
                const bool hasLight = !strips.lightColors.empty();
                // Under the alpha test (cast shadows) with a soft edge, its cover into the shadows: an edge that
                // moves by a part of a pixel does not switch a pixel between leaf and the bright or shaded ground
                if(currentShadows && (minAlpha > 0.f || currentShadows->isBlending()))
                    currentShadows->addCover(texture, numStripVertices, leaning, minAlpha);
                if(spriteBatch::hasSoftEdge())
                {
                    spriteBatch::addSoftEdge(texture, numStripVertices, leaning,
                                             hasLight ? strips.lightColors.data() : nullptr, minAlpha);
                    return;
                }
                // Without the program the lighter leaves are added on top
                spriteBatch::add(texture, numStripVertices, leaning, minAlpha);
                if(hasLight && spriteBatch::canShade())
                {
                    leaning.colors = strips.lightColors.data();
                    spriteBatch::add(texture, numStripVertices, leaning, minAlpha, spriteBatch::Blend::add);
                }
                return;
            }
        }
        addToMapLook(numVertices, arrays);
        // A frame of a blended sway: its cover into the shadows, the ground behind it takes the shadow in its share.
        // Under the alpha test (cast shadows) with a soft edge, that tests the alpha of the texture alone: the frame
        // coming in with its share as the alpha would appear at once where the share passes the alpha test.
        const bool isBlending = !shadow && currentShadows && currentShadows->isBlending();
        if(isBlending || isFrameAboveWithoutCastShadows(shadow))
        {
            if(isBlending)
                currentShadows->addCover(texture, numVertices, arrays, minAlpha);
            if(minAlpha > 0.f && spriteBatch::hasSoftEdge())
            {
                spriteBatch::addSoftEdge(texture, numVertices, arrays, nullptr, minAlpha);
                return;
            }
        }
        spriteBatch::add(texture, numVertices, arrays, minAlpha);
    }
} // namespace

Texture getTexture(glArchivItem_BitmapBase& bmp, const Position& origin)
{
    Texture result = getTexture(bmp);
    result.foot = currentFoot.value_or(origin);
    return result;
}

FootScope::FootScope(const Position& foot) : prev_(currentFoot)
{
    currentFoot = foot;
}

FootScope::~FootScope()
{
    currentFoot = prev_;
}

AttachmentScope::AttachmentScope(const glSmartBitmap& body) : prev_(currentAttachmentBody)
{
    currentAttachmentBody = &body;
}

AttachmentScope::~AttachmentScope()
{
    currentAttachmentBody = prev_;
}

PointF getAttachmentShift(const libsiedler2::ArchivItem_BitmapBase& bmp)
{
    if(!currentAttachmentBody)
        return PointF(0.f, 0.f);
    return hdAssets::getAttachmentOffset(bmp, *currentAttachmentBody);
}

PatchScope::PatchScope(groundPatches::Patches& patches) : prev_(currentPatches)
{
    currentPatches = &patches;
}

PatchScope::~PatchScope()
{
    currentPatches = prev_;
}

BodyScope::BodyScope() : prev_(drawsBodies)
{
    drawsBodies = true;
}

BodyScope::~BodyScope()
{
    drawsBodies = prev_;
}

ReplaceScope::ReplaceScope(Replacement& replacement) : prev_(currentReplacement)
{
    currentReplacement = &replacement;
}

ReplaceScope::~ReplaceScope()
{
    currentReplacement = prev_;
}

bool replace(const glArchivItem_Bitmap& bmp, const Position& origin, const unsigned color)
{
    if(currentReplacement)
        return currentReplacement->replace(bmp, origin, color);
    // Outside the effects of the world: pictures of the menus that the theme draws itself
    return uiTheme::drawSpriteInstead(bmp, origin);
}

ObserveScope::ObserveScope(Observer& observer) : prev_(currentObserver)
{
    currentObserver = &observer;
}

ObserveScope::~ObserveScope()
{
    currentObserver = prev_;
}

RendererScope::RendererScope(castShadow::Renderer& shadows, signLayer::Renderer* signs)
    : prevShadows_(currentShadows), prevSigns_(currentSigns)
{
    currentShadows = &shadows;
    currentSigns = signs;
}

RendererScope::~RendererScope()
{
    currentShadows = prevShadows_;
    currentSigns = prevSigns_;
}

Texture getTexture(glArchivItem_BitmapBase& bmp)
{
    Texture result;
    result.texture = bmp.getTexture();
    result.texSize = PointF(bmp.getTexSize());
    if(hdAssets::isActive())
    {
        if(const hdAssets::DirectTexture* hdTex = hdAssets::getDirectTexture(bmp))
        {
            result.texture = hdTex->texture;
            result.texSize = hdTex->texSize;
            result.margin = hdTex->margin;
            result.hd = true;
            result.flatShadow = hdTex->flatShadow;
            result.light = hdTex->lightTexture;
            result.lightScale = hdTex->lightScale;
            result.height = hdTex->heightTexture;
            result.ground = hdTex->groundTexture;
            result.geometryScale = hdTex->geometryScale;
            result.patch = hdTex->patch.texture;
            result.patchCore = hdTex->patch.core;
            result.patchCover = hdTex->patch.cover;
            result.patchBody = hdTex->patch.body;
        }
    }
    return result;
}

void extendToMargin(const Texture& texture, const Extent& size, Rect& dstArea, Rect& srcArea)
{
    if(!texture.margin)
        return;
    hdAssets::extendToMargin(texture.margin, size, dstArea, srcArea);
    // The texture starts margin pixels before the bitmap
    srcArea.move(Position::all(texture.margin));
}

void drawFrame(glSmartBitmap& bmp, const Position& drawPt, const unsigned color, const unsigned playerColor)
{
    if(treePace::draw(bmp, drawPt, color, playerColor))
        return;
    flagPace::getFrame(bmp, color).drawPercent(drawPt, WHOLE_PERCENT, color, playerColor);
}

Texture getTexture(const glSmartBitmap& bmp, unsigned texture, const std::array<PointF, 8>& texCoords,
                   const Extent& size, Rect& dstArea, Rect& srcArea)
{
    Texture result;
    result.texture = texture;
    result.texCoords = &texCoords;
    result.smartBitmap = &bmp;
    // Cast shadows: the sprite stands where its origin is drawn
    result.foot = dstArea.getOrigin() - srcArea.getOrigin();
    result.bakedShadow = std::any_of(bmp.getItems().begin(), bmp.getItems().end(), [](const glBitmapItem& item) {
        return item.type == glBitmapItemType::ShadowBitmap;
    });
    if(hdAssets::isActive())
    {
        if(const hdAssets::Texture* hdTex = hdAssets::getTexture(bmp))
        {
            result.texture = hdTex->texture;
            result.texCoords = &hdTex->texCoords;
            result.hd = true;
            result.light = hdTex->lightTexture;
            result.lightScale = hdTex->lightScale;
            result.height = hdTex->heightTexture;
            result.ground = hdTex->groundTexture;
            result.geometryScale = hdTex->geometryScale;
            result.groundBody = hdTex->groundBodyTexture;
            result.groundShade = hdTex->groundShadeTexture;
            result.patch = hdTex->patch.texture;
            result.patchCore = hdTex->patch.core;
            result.patchCover = hdTex->patch.cover;
            result.patchBody = hdTex->patch.body;
            hdAssets::extendToMargin(*hdTex, size, dstArea, srcArea);
        }
    }
    return result;
}

void draw(const Texture& wholeTexture, GLsizei numVertices, unsigned playerColor, bool shadow, const Arrays* arrays)
{
    RTTR_Assert(numVertices > 0 && numVertices % 4 == 0); // quads
    if(collectPatch(wholeTexture, shadow, arrays))
        return;
    if(currentObserver)
        currentObserver->onSprite(playerColor, arrays, numVertices);
    // Rendered fire and smoke collected under this sprite are drawn before it
    effectBatch::beforeSprite(arrays, numVertices, wholeTexture.texture);
    // Object list of the mask pass: the sprite as the mask pass draws it, before the cast shadows leave out the shadows
    // of the original (the mask keeps them)
    if(objectList::isRecording())
        objectList::addSprite(wholeTexture, numVertices, playerColor, shadow, arrays);
    const Texture texture = getDrawnTexture(wholeTexture);
    if(!texture.texture)
        return;
    if(texture.texture != wholeTexture.texture)
        VIDEODRIVER.bindTexture(texture.texture);
    // Cast shadows: the shadows of the original are left out, the objects cast their own (a frame of a blended sway
    // in its share)
    const SpriteShadows castShadows(texture, numVertices, shadow, arrays);
    const castShadow::SpriteUse use = castShadows.getUse();
    if(use == castShadow::SpriteUse::Skip)
        return;
    if(use == castShadow::SpriteUse::DrawBody)
        glAlphaFunc(GL_GREATER, castShadow::BODY_MIN_ALPHA);
    if(shadow)
        captureMask::drawShadow(GL_QUADS, 0, numVertices, texture.hd);
    else
    {
        mapLook::addSprite(texture.texture, numVertices, getColourMinAlpha(texture, use), arrays,
                           treePace::getDrawnFadeShare());
        // Wall light: the mask pass writes the light of this sprite
        const wallLight::SpriteScope light(texture.light, texture.lightScale);
        const gbuffer::SpriteScope geometry(texture.height, texture.ground, texture.geometryScale, texture.texture,
                                            arrays ? arrays->vertices : nullptr, arrays ? arrays->texCoords : nullptr);
        captureMask::drawSprite(numVertices, playerColor, texture.hd);
    }
    if(use == castShadow::SpriteUse::DrawBody)
    {
        glAlphaFunc(GL_GREATER, 0.f);
        captureMask::forgetState();
    }
}

bool collect(const Texture& wholeTexture, GLsizei numVertices, unsigned playerColor, bool shadow, const Arrays& arrays)
{
    RTTR_Assert(numVertices > 0 && numVertices % 4 == 0); // quads
    RTTR_Assert(arrays.vertices && arrays.texCoords);
    if(collectPatch(wholeTexture, shadow, &arrays))
        return true;
    if(!spriteBatch::isCollecting())
        return false;
    if(currentObserver)
        currentObserver->onSprite(playerColor, &arrays, numVertices);
    // As draw(): fire and smoke under it before it (they draw the batch before them; the color array of the sprite
    // is not set up, nothing to switch), the object list, the cast shadows
    Arrays noColorArray = arrays;
    noColorArray.colors = nullptr;
    effectBatch::beforeSprite(&noColorArray, numVertices, wholeTexture.texture);
    if(objectList::isRecording())
        objectList::addSprite(wholeTexture, numVertices, playerColor, shadow, &arrays);
    const Texture texture = getDrawnTexture(wholeTexture);
    if(!texture.texture)
        return true;
    const bool groundShaded =
      !shadow && texture.groundShade && frame::current().world.hdGround && spriteBatch::canShade();
    // (a frame of a blended sway casts and covers in its share)
    const SpriteShadows castShadows(texture, numVertices, shadow, &arrays);
    const castShadow::SpriteUse use = castShadows.getUse();
    if(use == castShadow::SpriteUse::Skip)
        return true;
    // (outside of the mask pass the sprite draws its quads as they are, shadows as bodies)
    const GLfloat minAlpha = use == castShadow::SpriteUse::DrawBody ? castShadow::BODY_MIN_ALPHA : 0.f;
    const size_t firstDraw = spriteBatch::getCollected().getDraws().size();
    if(groundShaded)
    {
        // Ground parts in the color of the HD ground drawn under them: shade that ground with the body quad, then
        // draw the body without them (the mask pass and the G-buffer keep the texture with them)
        Arrays shadeArrays = arrays;
        shadeArrays.colors = nullptr;
        shadeArrays.color = {255, 255, 255, 255};
        spriteBatch::add(texture.groundShade, QUAD_VERTICES, shadeArrays, 0.f, spriteBatch::Blend::Shade);
        addBody(texture.groundBody, numVertices, arrays, minAlpha, getColourMinAlpha(texture, use), shadow);
    } else
        addBody(texture.texture, numVertices, arrays, minAlpha, getColourMinAlpha(texture, use), shadow);
    // Its body hides the signs behind it, its shadow does not
    if(!shadow && currentSigns)
        currentSigns->cover(firstDraw, getColourMinAlpha(texture, use));
    if(use == castShadow::SpriteUse::DrawBody)
        captureMask::forgetState();
    return true;
}

void drawListed(const objectList::Entry& sprite)
{
    RTTR_Assert(sprite.kind == objectList::Kind::Sprite);
    // As the sprite classes set up their draw, with the recorded arrays (the mask pass reads no vertex colors)
    const auto texCoords = static_cast<size_t>(sprite.numVertices) * 2u;
    // (the batch of the mask pass and the G-buffer take the CPU copy of the arrays)
    const GLfloat* data = objectList::data(sprite);
    const captureMask::ListedSprite listed(sprite.texture, data, data + texCoords);
    if(!listed.isBatched())
    {
        const GLfloat* arrays = objectList::glData(sprite);
        glVertexPointer(2, GL_FLOAT, 0, arrays);
        // (an offset into the buffer object of the list: computed as an address, not as a pointer)
        glTexCoordPointer(
          2, GL_FLOAT, 0,
          reinterpret_cast<const GLfloat*>(reinterpret_cast<uintptr_t>(arrays) + texCoords * sizeof(GLfloat)));
        VIDEODRIVER.bindTexture(sprite.texture);
    }
    const captureMask::ScopedLayer layer(sprite.layer);
    if(sprite.shadow)
        captureMask::drawShadow(GL_QUADS, 0, sprite.numVertices, sprite.hd);
    else
    {
        const wallLight::SpriteScope light(sprite.light, sprite.lightScale);
        const gbuffer::SpriteScope geometry(sprite.height, sprite.ground, sprite.geometryScale, sprite.texture, data,
                                            data + texCoords);
        captureMask::drawSprite(sprite.numVertices, sprite.playerColor, sprite.hd);
    }
}

} // namespace graphicsMod::spriteHook
