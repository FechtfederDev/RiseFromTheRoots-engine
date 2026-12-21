// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/assetViewer/PackContents.h"
#include "RTTR_Assert.h"
#include "graphicsMod/assetViewer/AssetPictures.h"
#include "graphicsMod/ui/UiPainter.h"
#include "helpers/containerUtils.h"
#include "helpers/format.hpp"
#include "texturePacks/TexturePacks.h"
#include "gameData/EdgeDesc.h"
#include "gameData/LandscapeDesc.h"
#include "gameData/TerrainDesc.h"
#include "gameData/WorldDescription.h"
#include <boost/algorithm/string/case_conv.hpp>
#include <boost/algorithm/string/predicate.hpp>
#include <boost/algorithm/string/trim.hpp>
#include <boost/filesystem/directory.hpp>
#include <boost/filesystem/operations.hpp>
#include <boost/filesystem/path.hpp>
#include <boost/nowide/fstream.hpp>
#include <algorithm>
#include <array>
#include <mygettext/mygettext.h>
#include <utility>

namespace bfs = boost::filesystem;

namespace graphicsMod::assetViewer {

namespace {
    /// Objects of the map in its archive, as the loader takes them (Loader::fillCaches): a type has its images one
    /// after the other from the first, its shadows follow at shadowOffset
    struct ObjectRange
    {
        /// Name of a type with its number
        const char* name;
        unsigned first;
        unsigned numTypes;
        unsigned imagesPerType;
        unsigned shadowOffset;
    };
    constexpr ObjectRange TREES{gettext_noop("Tree %1%"), 200, 9, 15, 150};
    constexpr ObjectRange GRANITE{gettext_noop("Granite %1%"), 516, 2, 6, 100};
    /// Names of the roads by LandRoadType
    constexpr std::array<const char*, 4> ROAD_NAMES{{"road", "road_upgraded", "road_boat", "road_mountain"}};
    /// Folder name of a pack with its origin: "<name>_by_<origin>"
    constexpr const char* ORIGIN_MARK = "_by_";
    /// Names of the text files of a pack that say what it is, without extension and in lower case
    constexpr std::array<const char*, 3> INFO_FILES{{"readme", "info", "license"}};
    /// Neutral dark grey around a texture of a diamond, so the corners of the bounds show nothing of the atlas
    constexpr unsigned DIAMOND_GROUND = 0xFF2A2A2A;

    std::optional<unsigned> getAtlasLandscape(const std::string& texturePath)
    {
        const auto file = texturePacks::parseFileName(bfs::path(texturePath).filename().string());
        if(!file || file->kind != texturePacks::FileKind::Atlas)
            return std::nullopt;
        return file->landscape;
    }

    /// The texture of the atlas as an entry, nothing for a texture of another file
    std::optional<std::pair<unsigned, PackEntry>> makeTexture(const texturePacks::Pack& pack, const std::string& name,
                                                              const std::string& texturePath, const Rect& part,
                                                              const bool isDiamond)
    {
        const auto landscape = getAtlasLandscape(texturePath);
        if(!landscape)
            return std::nullopt;
        PackImage image{{texturePath, 0}, std::nullopt, part, isDiamond};
        const bfs::path& atlas = pack.atlases[*landscape];
        if(!atlas.empty())
            image.inPack = ImageId(atlas.string(), 0);
        return std::make_pair(*landscape, PackEntry{name, {image}});
    }

    /// The terrain takes the triangles of a texture of this type from the diamond of its part
    /// (TerrainDesc::getUSDTriangle), the overlapped ones cover all of it
    bool hasDiamondTexture(const TerrainDesc& terrain) { return terrain.texType != ETexType::Overlapped; }

    void addTo(std::vector<PackSection>& sections, unsigned landscape, PackSectionKind kind, PackEntry entry)
    {
        auto it =
          helpers::findIf(sections, [&](const PackSection& s) { return s.landscape == landscape && s.kind == kind; });
        if(it == sections.end())
        {
            sections.push_back(PackSection{landscape, kind, {}});
            it = sections.end() - 1;
        }
        it->entries.push_back(std::move(entry));
    }

    PackImage makeObject(const std::string& original, const std::string& packFile, Pictures& pictures, unsigned index)
    {
        PackImage image{{original, index}, std::nullopt, std::nullopt};
        if(pictures.getFromFile(ImageId(packFile, index)))
            image.inPack = ImageId(packFile, index);
        return image;
    }

    bool isIn(const ObjectRange& range, unsigned index)
    {
        const unsigned size = range.numTypes * range.imagesPerType;
        return (index >= range.first && index < range.first + size)
               || (index >= range.first + range.shadowOffset && index < range.first + range.shadowOffset + size);
    }

    /// The types of the range, each with its images and then its shadows
    void addRange(std::vector<PackEntry>& entries, const ObjectRange& range, const std::string& original,
                  const std::string& packFile, Pictures& pictures)
    {
        for(unsigned type = 0; type < range.numTypes; type++)
        {
            PackEntry entry{helpers::format(_(range.name), type + 1), {}};
            for(const unsigned offset : {0u, range.shadowOffset})
            {
                for(unsigned i = 0; i < range.imagesPerType; i++)
                    entry.images.push_back(
                      makeObject(original, packFile, pictures, range.first + offset + type * range.imagesPerType + i));
            }
            entries.push_back(std::move(entry));
        }
    }

    std::string getValue(const std::string& line, const std::array<const char*, 2>& keys)
    {
        for(const char* key : keys)
        {
            const std::string prefix = std::string(key) + ":";
            if(boost::algorithm::istarts_with(line, prefix))
                return boost::algorithm::trim_copy(line.substr(prefix.size()));
        }
        return {};
    }
} // namespace

bool PackEntry::isInPack() const
{
    return helpers::containsIf(images, [](const PackImage& image) { return image.inPack.has_value(); });
}

std::vector<PackSection> listContents(const texturePacks::Pack& pack, const WorldDescription& world, Pictures& pictures)
{
    std::vector<PackSection> sections;
    for(const TerrainDesc& terrain : world.terrain)
    {
        if(auto entry =
             makeTexture(pack, terrain.name, terrain.texturePath, terrain.posInTexture, hasDiamondTexture(terrain)))
            addTo(sections, entry->first, PackSectionKind::Terrain, std::move(entry->second));
    }
    for(const EdgeDesc& edge : world.edges)
    {
        if(auto entry = makeTexture(pack, edge.name, edge.texturePath, edge.posInTexture, false))
            addTo(sections, entry->first, PackSectionKind::EdgesAndRoads, std::move(entry->second));
    }
    for(const LandscapeDesc& landscape : world.landscapes)
    {
        for(unsigned road = 0; road < ROAD_NAMES.size(); road++)
        {
            const RoadTextureDesc& desc = landscape.roadTexDesc[static_cast<LandRoadType>(road)];
            if(auto entry =
                 makeTexture(pack, landscape.name + " " + ROAD_NAMES[road], desc.texturePath, desc.posInTexture, false))
                addTo(sections, entry->first, PackSectionKind::EdgesAndRoads, std::move(entry->second));
        }

        const auto objects = texturePacks::parseFileName(bfs::path(landscape.mapGfxPath).filename().string());
        if(!objects || objects->kind != texturePacks::FileKind::Objects || pack.objects[objects->landscape].empty())
            continue;
        const std::string packFile = pack.objects[objects->landscape].string();
        std::vector<PackEntry> trees, granite, others;
        addRange(trees, TREES, landscape.mapGfxPath, packFile, pictures);
        addRange(granite, GRANITE, landscape.mapGfxPath, packFile, pictures);
        for(unsigned index = 0; index < pictures.getNumImagesInFile(packFile); index++)
        {
            if(isIn(TREES, index) || isIn(GRANITE, index))
                continue;
            PackImage image = makeObject(landscape.mapGfxPath, packFile, pictures, index);
            if(image.inPack)
                others.push_back(PackEntry{helpers::format(_("Object %1%"), index), {image}});
        }
        for(auto& [kind, entries] :
            {std::make_pair(PackSectionKind::Trees, &trees), std::make_pair(PackSectionKind::Granite, &granite),
             std::make_pair(PackSectionKind::OtherObjects, &others)})
        {
            for(PackEntry& entry : *entries)
                addTo(sections, objects->landscape, kind, std::move(entry));
        }
    }
    sections.erase(std::remove_if(sections.begin(), sections.end(),
                                  [&pack](const PackSection& section) {
                                      return !texturePacks::hasLandscape(pack, section.landscape);
                                  }),
                   sections.end());
    std::stable_sort(sections.begin(), sections.end(), [](const PackSection& a, const PackSection& b) {
        return std::make_pair(a.landscape, a.kind) < std::make_pair(b.landscape, b.kind);
    });
    return sections;
}

std::vector<PackImage> listTerrain(const texturePacks::Pack& pack, const WorldDescription& world,
                                   const unsigned landscape)
{
    std::vector<PackImage> textures;
    for(const TerrainDesc& terrain : world.terrain)
    {
        const auto entry =
          makeTexture(pack, terrain.name, terrain.texturePath, terrain.posInTexture, hasDiamondTexture(terrain));
        if(entry && entry->first == landscape)
            textures.push_back(entry->second.images.front());
    }
    return textures;
}

void drawTexture(Pictures& pictures, const PackImage& texture, const Rect& bounds, const unsigned tiles)
{
    RTTR_Assert(texture.part);
    glArchivItem_BitmapBase* atlas =
      texture.inPack ? pictures.getFromFile(*texture.inPack) : pictures.getOriginal(texture.original);
    if(!atlas)
        return;
    if(!texture.isDiamond)
    {
        drawTiled(*atlas, *texture.part, bounds, tiles);
        return;
    }
    uiPainter::fillRect(uiPainter::toRectF(bounds), uiTokens::fromArgb(DIAMOND_GROUND));
    drawDiamond(*atlas, *texture.part, bounds);
}

PackInfo readInfo(const texturePacks::Pack& pack)
{
    PackInfo info;
    boost::system::error_code ec;
    for(bfs::directory_iterator it(pack.dir, ec), end; !ec && it != end; it.increment(ec))
    {
        const std::string stem = boost::algorithm::to_lower_copy(it->path().stem().string());
        if(!helpers::containsIf(INFO_FILES,
                                [&stem](const char* name) { return boost::algorithm::starts_with(stem, name); }))
            continue;
        boost::nowide::ifstream file(it->path());
        for(std::string line; std::getline(file, line);)
        {
            const std::string trimmed = boost::algorithm::trim_copy(line);
            for(auto& [part, keys] : {std::make_pair(&info.author, std::array<const char*, 2>{{"Author", "Autor"}}),
                                      std::make_pair(&info.license, std::array<const char*, 2>{{"License", "Lizenz"}}),
                                      std::make_pair(&info.origin, std::array<const char*, 2>{{"Source", "Origin"}})})
            {
                if(part->empty())
                    *part = getValue(trimmed, keys);
            }
        }
    }
    const auto mark = pack.name.find(ORIGIN_MARK);
    if(info.origin.empty() && mark != std::string::npos)
        info.origin = pack.name.substr(mark + std::string(ORIGIN_MARK).size());
    return info;
}

} // namespace graphicsMod::assetViewer
