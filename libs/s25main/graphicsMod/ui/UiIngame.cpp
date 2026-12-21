// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Loader.h"
#include "UiPainter.h"
#include "UiTheme.h"
#include "hd/HdAssets.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "s25util/colors.h"
#include <algorithm>

/// The parts of the theme in the game interface: buttons with pictures of buildings, tabs
namespace graphicsMod::uiTheme {

namespace {
    namespace tok = uiTokens;
    using uiPainter::RectF;

    /// The picture of a building keeps this distance to the edges of its button
    constexpr float PICTURE_INSET = 2.f;

    constexpr tok::Rgba WHITE(0xff, 0xff, 0xff, 0xff);

    /// HD texture of the graphic in the game world, nullptr without one
    const hdAssets::DirectTexture* getWorldTexture(const glArchivItem_BitmapBase& bitmap)
    {
        const hdAssets::WorldScope world;
        const hdAssets::DirectTexture* texture = hdAssets::getDirectTexture(bitmap);
        if(!texture || texture->texSize.x <= 0.f || texture->texSize.y <= 0.f)
            return nullptr;
        return texture;
    }

    /// The HD texture of a graphic of the given size drawn into the rectangle (screen pixels at its edges)
    void drawHdTexture(const hdAssets::DirectTexture& texture, const Extent& size, const RectF& rect)
    {
        const auto margin = static_cast<float>(texture.margin);
        const RectF texCoords(margin / texture.texSize.x, margin / texture.texSize.y,
                              (margin + static_cast<float>(size.x)) / texture.texSize.x,
                              (margin + static_cast<float>(size.y)) / texture.texSize.y);
        uiPainter::texturedRect(uiPainter::snap(rect, uiPainter::getScale()), texCoords, texture.texture, WHITE);
    }
} // namespace

RectF fitPicture(const Extent& pictureSize, const RectF& bounds)
{
    if(pictureSize.x == 0 || pictureSize.y == 0 || bounds.getWidth() <= 0.f || bounds.getHeight() <= 0.f)
        return RectF(bounds.left, bounds.top, bounds.left, bounds.top);
    const float scale = std::min(bounds.getWidth() / static_cast<float>(pictureSize.x),
                                 bounds.getHeight() / static_cast<float>(pictureSize.y));
    const float width = static_cast<float>(pictureSize.x) * scale;
    const float height = static_cast<float>(pictureSize.y) * scale;
    const float left = bounds.left + ((bounds.getWidth() - width) / 2.f);
    const float top = bounds.top + ((bounds.getHeight() - height) / 2.f);
    return RectF(left, top, left + width, top + height);
}

bool drawBuildingButton(const BuildingButton& button)
{
    if(!isActive())
        return false;
    const RectF r = uiPainter::snap(uiPainter::toRectF(button.rect), uiPainter::getScale());
    if(button.isPressed)
    {
        uiPainter::fillRoundRect(r, tok::RADIUS, tok::ACCENT_SOFT);
        uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, tok::ACCENT);
    } else if(button.isHighlighted)
    {
        uiPainter::fillRoundRect(r, tok::RADIUS, tok::SURFACE_HOVER);
        uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, tok::ORNAMENT);
    }
    if(const hdAssets::DirectTexture* texture = button.building ? getWorldTexture(*button.building) : nullptr)
    {
        const Extent size = button.building->getSize();
        drawHdTexture(*texture, size, fitPicture(size, r.grown(-PICTURE_INSET)));
        return true;
    }
    if(button.icon)
        button.icon->drawFull(button.rect.getOrigin() + DrawPoint(button.rect.getSize() / 2u), COLOR_WHITE);
    return true;
}

WorldPictureScope::WorldPictureScope()
{
    if(isActive())
        world_ = std::make_unique<hdAssets::WorldScope>();
}

WorldPictureScope::~WorldPictureScope() = default;

bool drawTabBackground(const Rect& rect)
{
    if(!isActive())
        return false;
    uiPainter::fillRect(uiPainter::snap(uiPainter::toRectF(rect), uiPainter::getScale()), tok::BAR);
    return true;
}

} // namespace graphicsMod::uiTheme
