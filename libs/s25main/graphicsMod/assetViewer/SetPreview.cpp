// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/assetViewer/SetPreview.h"
#include "RTTR_Assert.h"
#include "graphicsMod/terrain/HdGround.h"
#include "hd/HdPackages.h"
#include "helpers/containerUtils.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "gameData/WorldDescription.h"
#include "s25util/Log.h"
#include "s25util/colors.h"
#include <boost/filesystem/path.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>
#include <algorithm>
#include <exception>

namespace bfs = boost::filesystem;

namespace graphicsMod::assetViewer {

namespace {
    /// The HD ground textures of the package in the folder, none for an empty folder or (with a log line) a
    /// description that cannot be read
    std::vector<hdGround::Spec> readGround(const std::string& dir)
    {
        if(dir.empty())
            return {};
        const std::string description = (bfs::path(dir) / "hd.json").string();
        try
        {
            boost::property_tree::ptree tree;
            boost::property_tree::read_json(description, tree);
            return hdGround::parseSpecs(tree);
        } catch(const std::exception& e)
        {
            LOG.write("Asset viewer: ground textures of %1% not shown: %2%\n") % description % e.what();
            return {};
        }
    }
} // namespace

SetPreview::SetPreview(const std::string& hdFolder)
{
    if(!hdFolder.empty())
        catalog_ = readCatalog(boost::filesystem::path(hdFolder) / CATALOG_FILE);
    if(!catalog_)
        return;
    for(unsigned slot = 0; slot < GROUPS.size(); ++slot)
    {
        const auto group = helpers::findIf(catalog_->groups, [slot](const Group& g) { return g.id == GROUPS[slot]; });
        if(group != catalog_->groups.end() && !group->images.empty())
            slots_[slot].group = &*group;
    }
}

SetPreview::~SetPreview() = default;

void SetPreview::showSet(const hdAssets::PackageInfo* package, const hdAssets::PackageInfo* crafted)
{
    shownSet_ = package ? package->id : std::string();
    images_ = package ? readPackageImages(package->dir) : std::nullopt;
    craftedImages_ = crafted && crafted != package ? readPackageImages(crafted->dir) : std::nullopt;
    const PackageImages none;
    const PackageView view(images_ ? *images_ : none, package && package->isCrafted,
                           craftedImages_ ? &*craftedImages_ : nullptr);
    for(Slot& slot : slots_)
    {
        slot.version = HdPicture{};
        slot.isMissing = true;
        if(!slot.group)
            continue;
        const PackageView::Shown shown = view.getImage(slot.group->images.front());
        slot.isMissing = !shown.image;
        if(shown.image)
            slot.version = loadHdPicture(*shown.image);
    }
}

void SetPreview::showLandscapes(const WorldDescription& world,
                                const std::array<std::string, texturePacks::NUM_LANDSCAPES>& packNames,
                                const std::string& groundDir)
{
    if(shownLandscapes_ && shownLandscapes_->first == packNames && shownLandscapes_->second == groundDir)
        return;
    shownLandscapes_.emplace(packNames, groundDir);
    std::vector<texturePacks::Pack> packs = texturePacks::findPacks(texturePacks::getDefaultRoots());
    const std::vector<hdGround::Spec> ground = readGround(groundDir);
    for(unsigned landscape = 0; landscape < texturePacks::NUM_LANDSCAPES; ++landscape)
    {
        const std::string& name = packNames[landscape];
        const auto pack =
          helpers::findIf(packs, [&name](const texturePacks::Pack& p) { return !p.isHd && p.name == name; });
        terrain_[landscape].clear();
        for(PackEntry& entry : listTerrain(pack == packs.end() ? texturePacks::Pack{} : *pack, world, landscape))
        {
            Terrain terrain{std::move(entry.images.front()), HdPicture{}};
            const auto spec =
              helpers::findIf(ground, [&entry](const hdGround::Spec& s) { return s.terrain == entry.name; });
            if(name.empty() && spec != ground.end())
                terrain.hd = loadGroundPicture((bfs::path(groundDir) / spec->file).string(), spec->pxPerNode);
            terrain_[landscape].push_back(std::move(terrain));
        }
    }
}

bool SetPreview::isMissing(const unsigned slot) const
{
    RTTR_Assert(slot < slots_.size());
    return slots_[slot].isMissing;
}

void SetPreview::drawGraphic(const unsigned slot, const Rect& bounds, const unsigned missingColor)
{
    RTTR_Assert(slot < slots_.size());
    const Slot& shown = slots_[slot];
    if(!shown.isMissing)
    {
        // (a picture that cannot be read leaves the frame empty)
        if(shown.version.image)
            drawHdPicture(shown.version, bounds, PLAYER_COLORS[0]);
        return;
    }
    if(shown.group)
    {
        if(glArchivItem_BitmapBase* original = pictures_.getOriginal(shown.group->images.front()))
            drawOriginal(*original, bounds, PLAYER_COLORS[0]);
    }
    drawMissingMark(bounds, missingColor);
}

unsigned SetPreview::getNumTextures(const unsigned landscape) const
{
    RTTR_Assert(landscape < terrain_.size());
    return static_cast<unsigned>(terrain_[landscape].size());
}

unsigned SetPreview::getNumHdTextures(const unsigned landscape) const
{
    RTTR_Assert(landscape < terrain_.size());
    return static_cast<unsigned>(std::count_if(terrain_[landscape].begin(), terrain_[landscape].end(),
                                               [](const Terrain& terrain) { return terrain.hd.image != nullptr; }));
}

void SetPreview::drawTerrain(const unsigned landscape, const Rect& bounds)
{
    RTTR_Assert(landscape < terrain_.size());
    const unsigned size = bounds.getSize().y;
    Position pos = bounds.getOrigin();
    for(const Terrain& terrain : terrain_[landscape])
    {
        if(pos.x + static_cast<int>(size) > bounds.right)
            break;
        const Rect square(pos, Extent::all(size));
        if(terrain.hd.image)
            drawHdPicture(terrain.hd, square, PLAYER_COLORS[0]);
        else
            drawTexture(pictures_, terrain.atlas, square, 1);
        pos.x += static_cast<int>(size);
    }
}

} // namespace graphicsMod::assetViewer
