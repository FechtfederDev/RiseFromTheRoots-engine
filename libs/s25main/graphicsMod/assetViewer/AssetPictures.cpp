// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/assetViewer/AssetPictures.h"
#include "Loader.h"
#include "RTTR_Assert.h"
#include "RttrConfig.h"
#include "Window.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTheme.h"
#include "hd/HdAssets.h"
#include "hd/HdPng.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "ogl/glArchivItem_Bitmap_Player.h"
#include "ogl/glArchivItem_Bitmap_Raw.h"
#include "libsiedler2/Archiv.h"
#include "libsiedler2/ArchivItem_Bob.h"
#include "libsiedler2/PixelBufferBGRA.h"
#include "libsiedler2/libsiedler2.h"
#include "s25util/Log.h"
#include "s25util/colors.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <stdexcept>

namespace graphicsMod::assetViewer {
namespace {
    /// A bitmap of an HD graphic, filtered linearly as it is scaled
    std::unique_ptr<glArchivItem_Bitmap> toBitmap(const libsiedler2::PixelBufferBGRA& buffer)
    {
        auto bitmap = std::make_unique<glArchivItem_Bitmap_Raw>();
        bitmap->create(buffer);
        // The bitmaps of RttR take the nearest pixel while they interpolate (glArchivItem_BitmapBase::generateTexture)
        bitmap->setInterpolateTexture(false);
        return bitmap;
    }

    /// The square of the edge from the top left corner of the image, shrunk to size x size by the mean of the pixels
    libsiedler2::PixelBufferBGRA shrink(const libsiedler2::PixelBufferBGRA& image, const unsigned edge,
                                        const unsigned size)
    {
        RTTR_Assert(size > 0u && size <= edge && edge <= image.getWidth() && edge <= image.getHeight());
        libsiedler2::PixelBufferBGRA shrunk(static_cast<uint16_t>(size), static_cast<uint16_t>(size));
        const auto from = [edge, size](const unsigned i) { return i * edge / size; };
        for(unsigned y = 0; y < size; ++y)
        {
            for(unsigned x = 0; x < size; ++x)
            {
                std::array<unsigned, 4> sum{};
                unsigned count = 0;
                for(unsigned sy = from(y); sy < from(y + 1u); ++sy)
                {
                    for(unsigned sx = from(x); sx < from(x + 1u); ++sx)
                    {
                        const libsiedler2::ColorBGRA color =
                          image.get(static_cast<uint16_t>(sx), static_cast<uint16_t>(sy));
                        sum[0] += color.getBlue();
                        sum[1] += color.getGreen();
                        sum[2] += color.getRed();
                        sum[3] += color.getAlpha();
                        ++count;
                    }
                }
                const auto mean = [&sum, count](const unsigned channel) {
                    return static_cast<uint8_t>((sum[channel] + count / 2u) / count);
                };
                shrunk.set(static_cast<uint16_t>(x), static_cast<uint16_t>(y),
                           libsiedler2::ColorBGRA(mean(0), mean(1), mean(2), mean(3)));
            }
        }
        return shrunk;
    }

    /// Share of the half diagonal from the middle of a crossed out field that stays free for its text
    constexpr float MISSING_MARK_GAP = 0.45f;
    /// Width of the lines crossing out a field in pixels
    constexpr unsigned short MISSING_MARK_WIDTH = 2;

    /// The picture of this size fitted into the bounds on whole units
    Rect fitInto(const Extent& size, const Rect& bounds)
    {
        const uiPainter::RectF fitted = uiTheme::fitPicture(size, uiPainter::toRectF(bounds));
        const auto left = static_cast<int>(std::lround(fitted.left));
        const auto top = static_cast<int>(std::lround(fitted.top));
        const auto right = static_cast<int>(std::lround(fitted.right));
        const auto bottom = static_cast<int>(std::lround(fitted.bottom));
        return Rect(left, top, static_cast<unsigned>(right - left), static_cast<unsigned>(bottom - top));
    }
} // namespace

Pictures::Pictures() = default;
Pictures::~Pictures() = default;

libsiedler2::Archiv* Pictures::getArchive(const std::string& archive, const bool isResource)
{
    auto it = archives_.find(archive);
    if(it == archives_.end())
    {
        auto loaded = std::make_unique<libsiedler2::Archiv>();
        const libsiedler2::ArchivItem_Palette* palette = LOADER.getPaletteN("pal5");
        const bool isLoaded = isResource ? LOADER.load(*loaded, RTTRCONFIG.expandPath(archive), palette) :
                                           libsiedler2::load(archive, *loaded, palette) == 0;
        if(!isLoaded)
            loaded.reset();
        it = archives_.emplace(archive, std::move(loaded)).first;
    }
    return it->second.get();
}

unsigned Pictures::getNumImagesInFile(const std::string& file)
{
    const libsiedler2::Archiv* loaded = getArchive(file, false);
    return loaded ? static_cast<unsigned>(loaded->size()) : 0u;
}

glArchivItem_BitmapBase* Pictures::getOriginal(const ImageId& id)
{
    return getImage(id, true);
}

bool Pictures::isSameOriginal(const Group& group, const Group& other)
{
    if(group.images.size() != other.images.size())
        return false;
    for(unsigned i = 0; i < group.images.size(); ++i)
    {
        if(group.images[i] == other.images[i])
            continue;
        const glArchivItem_BitmapBase* image = getOriginal(group.images[i]);
        const glArchivItem_BitmapBase* otherImage = getOriginal(other.images[i]);
        if(!image || !otherImage || image->getWidth() != otherImage->getWidth()
           || image->getHeight() != otherImage->getHeight() || image->getNx() != otherImage->getNx()
           || image->getNy() != otherImage->getNy() || image->getFormat() != otherImage->getFormat()
           || image->getPixelData() != otherImage->getPixelData())
            return false;
    }
    return true;
}

glArchivItem_BitmapBase* Pictures::getFromFile(const ImageId& id)
{
    return getImage(id, false);
}

glArchivItem_BitmapBase* Pictures::getImage(const ImageId& id, const bool isResource)
{
    libsiedler2::Archiv* archive = getArchive(id.first, isResource);
    if(!archive)
        return nullptr;
    // The images of a figure file (BOB) are those of its only item, the bodies and the overlays
    if(auto* bob = dynamic_cast<libsiedler2::ArchivItem_Bob*>(archive->get(0)))
        archive = bob;
    auto* bitmap = dynamic_cast<glArchivItem_BitmapBase*>(archive->get(id.second));
    // The pixels of the old graphics stay visible as they are scaled up: the nearest pixel (as in toBitmap)
    if(bitmap)
        bitmap->setInterpolateTexture(true);
    return bitmap;
}

HdPicture loadHdPicture(const PackageImage& image)
{
    HdPicture result;
    if(!hdAssets::isPngSupported())
        return result;
    try
    {
        result.image = toBitmap(hdAssets::loadPng(image.picture.string()));
        if(!image.playerPicture.empty())
            result.player =
              toBitmap(hdAssets::getPlayerColors(hdAssets::loadPng(image.playerPicture.string()), image.factor));
    } catch(const std::exception& e)
    {
        LOG.write("Asset viewer: %1% not shown: %2%\n") % image.picture.string() % e.what();
        return HdPicture{};
    }
    return result;
}

GroundPixels loadGroundPixels(const std::string& file, const float pxPerNode)
{
    GroundPixels result;
    if(!hdAssets::isPngSupported())
        return result;
    try
    {
        const libsiedler2::PixelBufferBGRA texture = hdAssets::loadPng(file);
        const unsigned largest = std::min<unsigned>(texture.getWidth(), texture.getHeight());
        const auto wanted = static_cast<unsigned>(std::lround(std::max(pxPerNode, 1.f) * GROUND_PICTURE_NODES));
        const unsigned edge = std::min(largest, wanted);
        if(edge == 0u)
            throw std::runtime_error("empty image");
        result.pixels = shrink(texture, edge, std::min(edge, GROUND_PICTURE_SIZE));
    } catch(const std::exception& e)
    {
        result.error = e.what();
    }
    return result;
}

HdPicture toGroundPicture(const GroundPixels& ground, const std::string& file)
{
    HdPicture result;
    if(!ground.error.empty())
        LOG.write("Asset viewer: %1% not shown: %2%\n") % file % ground.error;
    else if(ground.pixels.getWidth() > 0u)
        result.image = toBitmap(ground.pixels);
    return result;
}

void drawOriginal(glArchivItem_BitmapBase& original, const Rect& bounds, unsigned playerColor)
{
    // The bitmaps draw themselves less their origin
    const Rect rect = Rect::move(fitInto(original.getSize(), bounds), original.getOrigin());
    if(auto* player = dynamic_cast<glArchivItem_Bitmap_Player*>(&original))
        player->drawFull(rect, COLOR_WHITE, playerColor);
    else if(auto* bitmap = dynamic_cast<glArchivItem_Bitmap*>(&original))
        bitmap->drawFull(rect);
}

void drawPart(glArchivItem_BitmapBase& image, const Rect& part, const Rect& bounds)
{
    auto* bitmap = dynamic_cast<glArchivItem_Bitmap*>(&image);
    if(!bitmap)
        return;
    bitmap->draw(fitInto(part.getSize(), bounds), part);
}

void drawTiled(glArchivItem_BitmapBase& image, const Rect& part, const Rect& bounds, const unsigned tiles)
{
    auto* bitmap = dynamic_cast<glArchivItem_Bitmap*>(&image);
    if(!bitmap || tiles == 0u)
        return;
    const Rect inner = part.getSize().x > 2u && part.getSize().y > 2u ?
                         Rect(part.left + 1, part.top + 1, part.getSize().x - 2u, part.getSize().y - 2u) :
                         part;
    const Extent size = bounds.getSize();
    const auto getEdge = [&bounds, &size, tiles](const unsigned x, const unsigned y) {
        return Position(bounds.left + static_cast<int>(size.x * x / tiles),
                        bounds.top + static_cast<int>(size.y * y / tiles));
    };
    for(unsigned y = 0; y < tiles; ++y)
    {
        for(unsigned x = 0; x < tiles; ++x)
        {
            const Position from = getEdge(x, y);
            const Position to = getEdge(x + 1u, y + 1u);
            bitmap->draw(Rect(from, Extent(static_cast<unsigned>(to.x - from.x), static_cast<unsigned>(to.y - from.y))),
                         inner);
        }
    }
}

void drawDiamond(glArchivItem_BitmapBase& image, const Rect& part, const Rect& bounds)
{
    const unsigned texture = image.getTexture();
    if(!texture)
        return;
    // The middles of the outermost pixels as the terrain takes them, so no neighbour in the atlas shows
    const PointF texSize(image.getTexSize());
    const PointF from = (PointF(part.getOrigin()) + PointF::all(.5f)) / texSize;
    const PointF to = (PointF(part.getEndPt()) - PointF::all(.5f)) / texSize;
    const PointF texMiddle = (from + to) / 2.f;
    const uiPainter::RectF rect = uiPainter::toRectF(fitInto(part.getSize(), bounds));
    const PointF middle((rect.left + rect.right) / 2.f, (rect.top + rect.bottom) / 2.f);
    uiPainter::texturedQuad(
      {PointF(middle.x, rect.top), PointF(rect.left, middle.y), PointF(middle.x, rect.bottom),
       PointF(rect.right, middle.y)},
      {PointF(texMiddle.x, from.y), PointF(from.x, texMiddle.y), PointF(texMiddle.x, to.y), PointF(to.x, texMiddle.y)},
      texture, uiTokens::fromArgb(COLOR_WHITE));
}

void drawHdPicture(const HdPicture& picture, const Rect& bounds, unsigned playerColor)
{
    if(!picture.image)
        return;
    const Rect rect = fitInto(picture.image->getSize(), bounds);
    picture.image->drawFull(rect);
    if(picture.player)
        picture.player->drawFull(rect, playerColor);
}

void drawMissingMark(const Rect& bounds, unsigned color)
{
    const Position middle = bounds.getOrigin() + Position(bounds.getSize() / 2u);
    const auto width =
      static_cast<unsigned short>(std::max(1l, std::lround(MISSING_MARK_WIDTH * uiPainter::getScale())));
    for(const Position& corner : {bounds.getOrigin(), Position(bounds.right, bounds.top), bounds.getEndPt(),
                                  Position(bounds.left, bounds.bottom)})
    {
        const auto toCorner = PointF(corner - middle);
        Window::drawLine(DrawPoint(middle + Position(toCorner * MISSING_MARK_GAP)), DrawPoint(corner), width, color);
    }
}

} // namespace graphicsMod::assetViewer
