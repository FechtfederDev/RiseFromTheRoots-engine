// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Loader.h"
#include "RTTR_Assert.h"
#include "UiPainter.h"
#include "UiTheme.h"
#include "hd/HdAssets.h"
#include "helpers/EnumArray.h"
#include "ogl/ITexture.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/Nation.h"
#include "s25util/colors.h"
#include <algorithm>
#include <memory>

/// The parts of the theme in the game interface: buttons and icons with pictures of buildings, tabs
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

    /// The HD texture of a graphic of the given size drawn into the rectangle (screen pixels at its edges), modulated
    /// by the colour
    void drawHdTexture(const hdAssets::DirectTexture& texture, const Extent& size, const RectF& rect, tok::Rgba color)
    {
        const auto margin = static_cast<float>(texture.margin);
        const RectF texCoords(margin / texture.texSize.x, margin / texture.texSize.y,
                              (margin + static_cast<float>(size.x)) / texture.texSize.x,
                              (margin + static_cast<float>(size.y)) / texture.texSize.y);
        uiPainter::texturedRect(uiPainter::snap(rect, uiPainter::getScale()), texCoords, texture.texture, color);
    }

    /// The icon of a building that shows the HD graphic of the building while the theme is active
    class BuildingPicture final : public ITexture
    {
    public:
        BuildingPicture(Nation nation, BuildingType type) : nation_(nation), type_(type) {}

        Position getOrigin() const override { return getIcon().getOrigin(); }
        Extent getSize() const override { return getIcon().getSize(); }
        void drawFull(const Position& dstPos, unsigned color) override
        {
            // As the icon: drawn at the position less its origin
            if(!drawBuilding(Rect(dstPos - getOrigin(), getSize()), color))
                getIcon().drawFull(dstPos, color);
        }
        void draw(Rect dstArea, Rect srcArea, unsigned color) override
        {
            if(!drawBuilding(Rect::move(dstArea, -getOrigin()), color))
                getIcon().draw(dstArea, srcArea, color);
        }

    private:
        glArchivItem_Bitmap& getIcon() const
        {
            glArchivItem_Bitmap* icon = LOADER.getNationIcon(nation_, type_);
            RTTR_Assert(icon != nullptr);
            return *icon;
        }
        /// The HD graphic of the building fitted into the rectangle, false without the theme or the graphic
        bool drawBuilding(const Rect& rect, unsigned color) const
        {
            if(!isActive())
                return false;
            const auto* building = dynamic_cast<const glArchivItem_Bitmap*>(LOADER.getBuildingTex(nation_, type_));
            const hdAssets::DirectTexture* texture = building ? getWorldTexture(*building) : nullptr;
            if(!texture)
                return false;
            const Extent size = building->getSize();
            drawHdTexture(*texture, size, fitPicture(size, uiPainter::toRectF(rect)), tok::fromArgb(color));
            return true;
        }

        Nation nation_;
        BuildingType type_;
    };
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
        drawHdTexture(*texture, size, fitPicture(size, r.grown(-PICTURE_INSET)), WHITE);
        return true;
    }
    if(button.icon)
        button.icon->drawFull(button.rect.getOrigin() + DrawPoint(button.rect.getSize() / 2u), COLOR_WHITE);
    return true;
}

ITexture* getBuildingPicture(Nation nation, BuildingType type)
{
    // One picture per icon, made when a window first asks for it; it holds no graphics of its own
    static helpers::MultiEnumArray<std::unique_ptr<BuildingPicture>, Nation, BuildingType> pictures;
    std::unique_ptr<BuildingPicture>& picture = pictures[nation][type];
    if(!picture)
        picture = std::make_unique<BuildingPicture>(nation, type);
    return picture.get();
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
