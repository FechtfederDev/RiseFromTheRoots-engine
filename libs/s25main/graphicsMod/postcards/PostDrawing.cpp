// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/postcards/PostDrawing.h"
#include "Loader.h"
#include "graphicsMod/farview/FarViewPanels.h"
#include "graphicsMod/ui/UiTheme.h"
#include "ogl/ITexture.h"
#include <algorithm>
#include <utility>

namespace graphicsMod::postCards {

namespace {
    namespace panels = farView::panels;

    /// The HD graphics hold three times the pixels of the original
    constexpr float MAX_LARGE_SCALE = 3.f;
    /// A sign of the geologist is tiny: a little softer, but not lost on the sheet
    constexpr float MAX_LARGE_SIGN_SCALE = 4.5f;

    unsigned getCategoryPicture(const PostCategory category)
    {
        switch(category)
        {
            case PostCategory::Military: return 30;
            case PostCategory::Geologist: return 20;
            case PostCategory::Economy: return 28;
            // (the picture of the diplomacy in the main selection)
            case PostCategory::Diplomacy: return 190;
            case PostCategory::General: break;
        }
        return 189;
    }

    ITexture* getSignTexture(const Resource resource)
    {
        // (the signs of a resource follow each other from little to much)
        unsigned index = 0;
        switch(resource.getType())
        {
            case ResourceType::Iron: index = 680; break;
            case ResourceType::Gold: index = 683; break;
            case ResourceType::Coal: index = 686; break;
            case ResourceType::Granite: index = 689; break;
            case ResourceType::Water: index = 692; break;
            case ResourceType::Fish:
            case ResourceType::Nothing: return nullptr;
        }
        return LOADER.getMapTexture(index + std::min(resource.getAmount() / 3u, 2u));
    }

    ITexture* getTexture(const Picture& picture)
    {
        switch(picture.kind)
        {
            case PictureKind::Building: return LOADER.getBuildingTex(picture.nation, picture.building);
            case PictureKind::Ship: return LOADER.getTextureN("boot_z", 12);
            case PictureKind::Sign: return getSignTexture(picture.resource);
            case PictureKind::Category: break;
        }
        return nullptr;
    }
} // namespace

void drawPicture(const Picture& picture, const Rect& box)
{
    if(ITexture* texture = getTexture(picture))
    {
        // (a picture of the map, with its HD graphic)
        const uiTheme::WorldPictureScope worldPicture;
        panels::drawFittedPicture(*texture, box);
    } else
        drawCategory(picture.category, box);
}

void drawLargePicture(const Picture& picture, const Rect& box)
{
    ITexture* const texture = getTexture(picture);
    if(!texture)
    {
        drawCategory(picture.category, box);
        return;
    }
    const Extent size = texture->getSize();
    if(size.x == 0 || size.y == 0)
        return;
    const float fit = std::min(static_cast<float>(box.getSize().x) / static_cast<float>(size.x),
                               static_cast<float>(box.getSize().y) / static_cast<float>(size.y));
    const float scale = std::min(fit, picture.kind == PictureKind::Sign ? MAX_LARGE_SIGN_SCALE : MAX_LARGE_SCALE);
    const Extent drawn(static_cast<unsigned>(static_cast<float>(size.x) * scale),
                       static_cast<unsigned>(static_cast<float>(size.y) * scale));
    const uiTheme::WorldPictureScope worldPicture;
    // (ITexture::draw moves the picture back by its whole origin, whatever the size it draws it in)
    texture->draw(Rect(panels::getCentre(box) - Position(drawn / 2u) + texture->getOrigin(), drawn),
                  Rect(Position(0, 0), size));
}

void drawCategory(const PostCategory category, const Rect& box)
{
    if(ITexture* symbol = LOADER.getTextureN("io", getCategoryPicture(category)))
        panels::drawFittedPicture(*symbol, box);
}

std::vector<std::string> getTextLines(const std::string& text, const uiFont::Face face, const float size,
                                      const int maxWidth, const unsigned maxLines)
{
    std::vector<std::string> lines;
    size_t start = 0;
    while(start < text.size())
    {
        const size_t end = std::min(text.find('\n', start), text.size());
        for(std::string& line : panels::getLines(text.substr(start, end - start), size, maxWidth, face))
            lines.push_back(std::move(line));
        start = end + 1;
    }
    if(lines.size() > maxLines)
    {
        lines.resize(maxLines);
        lines.back() += "...";
    }
    return lines;
}

} // namespace graphicsMod::postCards
