// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "glArchivItem_Bitmap.h"
#include "Point.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/SpriteHook.h"
#include "libsiedler2/PixelBufferBGRA.h"
#include <glad/glad.h>

glArchivItem_Bitmap::glArchivItem_Bitmap() = default;

glArchivItem_Bitmap::glArchivItem_Bitmap(const glArchivItem_Bitmap& item)
    : ArchivItem_BitmapBase(item), baseArchivItem_Bitmap(item), glArchivItem_BitmapBase(item)
{}

/**
 *  Zeichnet die Textur.
 */
void glArchivItem_Bitmap::draw(Rect dstArea, Rect srcArea, unsigned color /*= COLOR_WHITE*/)
{
    if(getTexture() == 0)
        return;

    RTTR_Assert(dstArea.getSize().x > 0 && dstArea.getSize().y > 0);
    RTTR_Assert(srcArea.getSize().x > 0 && srcArea.getSize().y > 0);
    // Compatibility only!
    Extent srcSize = srcArea.getSize();
    if(srcSize.x == 0)
        srcSize.x = getWidth();
    if(srcSize.y == 0)
        srcSize.y = getHeight();
    srcArea.setSize(srcSize);
    Extent dstSize = dstArea.getSize();
    if(dstSize.x == 0)
        dstSize.x = srcSize.x;
    if(dstSize.y == 0)
        dstSize.y = srcSize.y;
    dstArea.setSize(dstSize);

    RTTR_Assert(getBobType() != libsiedler2::BobType::BitmapPlayer);

    // Graphics mod: an effect drawn instead of the sprite (smoke, fire)
    const Position origin = dstArea.getOrigin() - srcArea.getOrigin();
    if(graphicsMod::spriteHook::replace(*this, origin, color))
        return;

    std::array<Point<GLfloat>, 4> texCoords, vertices;

    // Graphics mod: texture or its HD replacement (same vertices, an HD shadow may reach beyond them)
    const graphicsMod::spriteHook::Texture tex = graphicsMod::spriteHook::getTexture(*this, origin);
    graphicsMod::spriteHook::extendToMargin(tex, getSize(), dstArea, srcArea);

    dstArea.move(-getOrigin());

    vertices[0].x = vertices[1].x = GLfloat(dstArea.left);
    vertices[2].x = vertices[3].x = GLfloat(dstArea.right);
    vertices[0].y = vertices[3].y = GLfloat(dstArea.top);
    vertices[1].y = vertices[2].y = GLfloat(dstArea.bottom);

    Point<GLfloat> srcOrig = Point<GLfloat>(srcArea.getOrigin()) / tex.texSize;
    Point<GLfloat> srcEndPt = Point<GLfloat>(srcArea.getEndPt()) / tex.texSize;
    texCoords[0].x = texCoords[1].x = srcOrig.x;
    texCoords[2].x = texCoords[3].x = srcEndPt.x;
    texCoords[0].y = texCoords[3].y = srcOrig.y;
    texCoords[1].y = texCoords[2].y = srcEndPt.y;

    graphicsMod::spriteHook::Arrays arrays;
    arrays.vertices = &vertices[0].x;
    arrays.texCoords = &texCoords[0].x;
    arrays.color = {static_cast<GLubyte>(getRed(color)), static_cast<GLubyte>(getGreen(color)),
                    static_cast<GLubyte>(getBlue(color)), static_cast<GLubyte>(getAlpha(color))};
    const bool shadow = getBobType() == libsiedler2::BobType::BitmapShadow;
    // Graphics mod: collected into the batch of the objects instead of drawn now
    if(graphicsMod::spriteHook::collect(tex, 4, 0, shadow, arrays))
        return;
    glVertexPointer(2, GL_FLOAT, 0, vertices.data());
    glTexCoordPointer(2, GL_FLOAT, 0, texCoords.data());
    VIDEODRIVER.bindTexture(tex.texture);
    glColor4ub(getRed(color), getGreen(color), getBlue(color), getAlpha(color));
    graphicsMod::spriteHook::draw(tex, 4, 0, shadow, &arrays);
}

void glArchivItem_Bitmap::drawFull(const Rect& destArea, unsigned color)
{
    draw(destArea, Rect(Position(0, 0), getSize()), color);
}

void glArchivItem_Bitmap::drawFull(const DrawPoint& dstPos, unsigned color)
{
    drawFull(Rect(dstPos, getSize()), color);
}

void glArchivItem_Bitmap::drawPart(const Rect& destArea, const DrawPoint& offset, unsigned color)
{
    draw(destArea, Rect(offset, destArea.getSize()), color);
}

void glArchivItem_Bitmap::drawPart(const Rect& destArea, unsigned color /*= COLOR_WHITE*/)
{
    drawPart(destArea, DrawPoint::all(0), color);
}

void glArchivItem_Bitmap::drawPercent(const DrawPoint& dstPos, unsigned percent, unsigned color /*= COLOR_WHITE*/)
{
    RTTR_Assert(percent <= 100);
    if(percent == 0u)
        return;
    unsigned drawnHeight = getHeight() * std::min(100u, percent) / 100;
    DrawPoint offset(0, getHeight() - drawnHeight);
    drawPart(Rect(dstPos + offset, getWidth(), drawnHeight), offset, color);
}

void glArchivItem_Bitmap::fillTexture()
{
    int iformat = getInternalFormat(), dformat = GL_BGRA;

    const Extent texSize = getTexSize();
    libsiedler2::PixelBufferBGRA buffer(texSize.x, texSize.y);
    print(buffer);
    glTexImage2D(GL_TEXTURE_2D, 0, iformat, texSize.x, texSize.y, 0, dformat, GL_UNSIGNED_BYTE, buffer.getPixelPtr());
}

Extent glArchivItem_Bitmap::calcTextureSize() const
{
    return VIDEODRIVER.calcPreferredTextureSize(getSize());
}
