// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/overview/OverviewFile.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/core/DevConfig.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/overview/OverviewHooks.h"
#include "graphicsMod/ui/UiTokens.h"
#include "lua/GameDataLoader.h"
#include "gameData/LandscapeDesc.h"
#include "gameData/TerrainDesc.h"
#include "gameData/WorldDescription.h"
#include "libsiedler2/ArchivItem_Map.h"
#include "libsiedler2/ArchivItem_Map_Header.h"
#include "s25util/Log.h"
#include <boost/functional/hash.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <list>
#include <utility>

namespace graphicsMod::overview {

namespace {
    constexpr unsigned FADE_MS = 250;
    /// The terrain of a triangle without the mark of a harbour
    constexpr uint8_t TERRAIN_MASK = libsiedler2::HARBOR_MASK - 1u;

    /// The terrains and landscapes of the game, read once; nullptr if they cannot be read
    const WorldDescription* getDescription()
    {
        static const std::unique_ptr<const WorldDescription> description = []() {
            auto result = std::make_unique<WorldDescription>();
            if(!GameDataLoader(*result).load())
            {
                LOG.write("Pictures of the maps: the data of the game cannot be read\n");
                result.reset();
            }
            return result;
        }();
        return description.get();
    }

    /// Types of the objects of a map file
    Growth getGrowth(const uint8_t objectType)
    {
        constexpr uint8_t FIRST_TREE = 0xC4, LAST_TREE = 0xC6;
        constexpr uint8_t FIRST_GRANITE = 0xCC, LAST_GRANITE = 0xCD;
        if(objectType >= FIRST_TREE && objectType <= LAST_TREE)
            return Growth::Tree;
        return objectType >= FIRST_GRANITE && objectType <= LAST_GRANITE ? Growth::Granite : Growth::None;
    }

    /// The same for maps that look the same on the same ground textures
    size_t getMapId(const FileMap& map)
    {
        size_t id = boost::hash_value(getGroundDir());
        boost::hash_combine(id, map.source.scene.width);
        for(const Node& node : map.nodes)
        {
            const uint64_t all = uint64_t(node.terrain1) | uint64_t(node.terrain2) << 8u
                                 | uint64_t(node.altitude) << 16u | static_cast<uint64_t>(node.growth) << 24u;
            boost::hash_combine(id, all);
        }
        return id;
    }

    /// The pictures of the map files painted last, also those being painted
    class KeptPictures
    {
    public:
        /// The widest picture of the map, nullptr for none
        std::shared_ptr<Picture> find(const size_t mapId)
        {
            std::shared_ptr<Picture> widest;
            for(const Entry& entry : entries_)
            {
                if(entry.mapId == mapId && (!widest || entry.picture->getMaxWidth() > widest->getMaxWidth()))
                    widest = entry.picture;
            }
            return widest;
        }
        void add(const size_t mapId, const std::shared_ptr<Picture>& picture)
        {
            entries_.push_front({mapId, picture});
            size_t numBytes = 0;
            const auto isTooMuch = [&numBytes](const Entry& entry) {
                // About square, with mipmaps
                const size_t width = entry.picture->getMaxWidth();
                numBytes += width * width * 4u * 4u / 3u;
                return numBytes > MAX_BYTES;
            };
            entries_.erase(std::find_if(entries_.begin(), entries_.end(), isTooMuch), entries_.end());
        }
        void clear() { entries_.clear(); }

    private:
        /// Several pages of the gallery on a large screen
        static constexpr size_t MAX_BYTES = 96u * 1024u * 1024u;
        struct Entry
        {
            size_t mapId;
            std::shared_ptr<Picture> picture;
        };
        /// The last one added first
        std::list<Entry> entries_;
    };
    KeptPictures keptPictures;

    /// A larger picture is painted in this width first, which takes only a few frames
    constexpr unsigned QUICK_WIDTH = 384;
    constexpr unsigned MAX_QUICK_WIDTH = 2u * QUICK_WIDTH;

    /// Not less than a pixel of the picture per pixel of the screen, so that small maps stay sharp
    unsigned getPictureWidth(const uiPainter::RectF& rect, const unsigned mapWidth)
    {
        const auto width = static_cast<unsigned>(std::ceil(rect.getWidth() * uiPainter::getScale()));
        return std::min(Picture::MAX_WIDTH, (width + mapWidth - 1u) / mapWidth * mapWidth);
    }

    std::shared_ptr<Picture> startPainting(FileMap map, const size_t mapId, const unsigned maxWidth)
    {
        static const bool isRegistered =
          (glContext::addReleaser([](bool) { releaseFilePictures(); }, glContext::Objects::FromData), true);
        static_cast<void>(isRegistered);
        auto picture = std::make_shared<Picture>(std::move(map.source), maxWidth);
        picture->startPainting(std::move(map.nodes), 0.f);
        keptPictures.add(mapId, picture);
        return picture;
    }
} // namespace

void readAhead()
{
    if(isShown())
        GroundTextures::getShared(getGroundDir())->readAhead();
}

void releaseFilePictures()
{
    keptPictures.clear();
}

std::optional<FileMap> readFileMap(const libsiedler2::ArchivItem_Map& map)
{
    using libsiedler2::MapLayer;
    const libsiedler2::ArchivItem_Map_Header& header = map.getHeader();
    const MapExtent size(header.getWidth(), header.getHeight());
    const size_t numNodes = static_cast<size_t>(size.x) * size.y;
    const WorldDescription* const description = getDescription();
    if(numNodes == 0 || !description)
        return std::nullopt;
    const auto landscape = description->landscapes.find(
      [gfxSet = header.getGfxSet()](const LandscapeDesc& desc) { return desc.s2Id == gfxSet; });
    if(!landscape)
        return std::nullopt;

    // Index of the terrains of the files in the description. An unknown one is shown as the first of the landscape
    const auto getIndex = [&](const unsigned s2Id) {
        return description->terrain.find(
          [&](const TerrainDesc& desc) { return desc.s2Id == s2Id && desc.landscape == landscape; });
    };
    const auto any = description->terrain.find([&](const TerrainDesc& desc) { return desc.landscape == landscape; });
    if(!any)
        return std::nullopt;
    std::array<uint8_t, TERRAIN_MASK + 1u> indices{};
    for(unsigned s2Id = 0; s2Id < indices.size(); ++s2Id)
    {
        const auto index = getIndex(s2Id);
        indices[s2Id] = index ? index.value : any.value;
    }

    const std::vector<uint8_t>& terrain1 = map.getLayer(MapLayer::Terrain1);
    const std::vector<uint8_t>& terrain2 = map.getLayer(MapLayer::Terrain2);
    const std::vector<uint8_t>& altitudes = map.getLayer(MapLayer::Altitude);
    const std::vector<uint8_t>& objects = map.getLayer(MapLayer::ObjectType);
    if(std::min({terrain1.size(), terrain2.size(), altitudes.size(), objects.size()}) < numNodes)
        return std::nullopt;
    FileMap result;
    result.nodes.resize(numNodes);
    std::vector<bool> isOnMap(description->terrain.size(), false);
    for(size_t i = 0; i < numNodes; ++i)
    {
        Node& node = result.nodes[i];
        node.terrain1 = indices[terrain1[i] & TERRAIN_MASK];
        node.terrain2 = indices[terrain2[i] & TERRAIN_MASK];
        node.altitude = altitudes[i];
        node.sight = Sight::Visible;
        node.growth = getGrowth(objects[i]);
        isOnMap[node.terrain1] = true;
        isOnMap[node.terrain2] = true;
    }
    result.source = makeSceneSource(*description, description->get(landscape), size, isOnMap);
    return result;
}

void FilePicture::setMap(const libsiedler2::ArchivItem_Map* const map)
{
    picture_.reset();
    standIn_.reset();
    readyTime_.reset();
    map_.reset();
    if(!map || !isShown())
        return;
    map_ = readFileMap(*map);
    if(map_)
        mapId_ = getMapId(*map_);
}

void FilePicture::prepare(const uiPainter::RectF& rect)
{
    if(!map_ || !isShown() || rect.getWidth() <= 0.f)
        return;
    const unsigned maxWidth = getPictureWidth(rect, map_->source.scene.width);
    standIn_ = keptPictures.find(mapId_);
    if(!standIn_ || standIn_->getMaxWidth() < maxWidth)
    {
        if(!standIn_ && maxWidth > MAX_QUICK_WIDTH)
            standIn_ = startPainting(*map_, mapId_, QUICK_WIDTH);
        picture_ = startPainting(std::move(*map_), mapId_, maxWidth);
    } else
        useKept();
    map_.reset();
}

void FilePicture::useKept()
{
    picture_ = std::move(standIn_);
    // It needs not fade in
    if(picture_->getTexture())
        readyTime_ = VIDEODRIVER.getTickCount() - FADE_MS;
}

void FilePicture::update(const bool isWaiting)
{
    for(const std::shared_ptr<Picture>& picture : {standIn_, picture_})
    {
        if(!picture || !picture->isPainting())
            continue;
        picture->update(isWaiting);
        if(!picture->isPainting())
            picture->finish();
    }
    if(!readyTime_ && picture_ && picture_->getTexture())
        readyTime_ = VIDEODRIVER.getTickCount();
}

float FilePicture::getOpacity() const
{
    if(!readyTime_)
        return 0.f;
    if(devConfig::isReproducible())
        return 1.f;
    const unsigned age = VIDEODRIVER.getTickCount() - *readyTime_;
    return std::min(1.f, static_cast<float>(age) / static_cast<float>(FADE_MS));
}

bool FilePicture::isCovering() const
{
    return isShown() && (map_ || (picture_ && !picture_->hasFailed()));
}

void FilePicture::draw(const uiPainter::RectF& rect, const bool mayStart)
{
    if(!isShown() || rect.getWidth() <= 0.f || rect.getHeight() <= 0.f)
        return;
    if(map_ && mayStart)
        prepare(rect);
    update(devConfig::isReproducible());
    if(!isCovering())
        return;
    const auto drawPicture = [&rect](const Picture& picture, const float opacity) {
        uiPainter::texturedRect(rect, uiPainter::RectF(0.f, 0.f, 1.f, 1.f), picture.getTexture(),
                                uiTokens::withAlpha(uiTokens::Rgba(0xff, 0xff, 0xff, 0xff), opacity));
    };
    const float opacity = getOpacity();
    if(opacity >= 1.f)
        standIn_.reset();
    else if(standIn_ && standIn_->getTexture())
        drawPicture(*standIn_, 1.f);
    else
        drawPlaceOfPicture(rect);
    if(opacity > 0.f)
        drawPicture(*picture_, opacity);
}

} // namespace graphicsMod::overview
