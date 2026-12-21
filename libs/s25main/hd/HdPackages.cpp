// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "HdPackages.h"
#include "HdAssets.h"
#include "helpers/containerUtils.h"
#include "s25util/Log.h"
#include <boost/filesystem.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>
#include <algorithm>
#include <exception>
#include <stdexcept>

namespace bfs = boost::filesystem;

namespace hdAssets {
namespace {
    constexpr const char* DESCRIPTION_FILE = "hd.json";
    /// Value of the field "ebene" of a package of crafted graphics
    constexpr const char* CRAFTED_LAYER = "eigenbau";

    /// Packages found by loadPackages, in the order of their ids
    std::vector<PackageInfo> packages;
    /// Folder given to loadPackages
    std::string folder;
    /// Id of the package chosen for the ground, empty: the original ground
    std::string groundPackageId;

    /// Name of the folder, also when the path ends with a separator
    std::string getFolderName(const bfs::path& dir)
    {
        const bfs::path name = dir.filename();
        return (name.empty() || name == ".") ? dir.parent_path().filename().string() : name.string();
    }

    std::optional<PackageInfo> readPackageInfo(const bfs::path& dir)
    {
        const bfs::path descPath = dir / DESCRIPTION_FILE;
        try
        {
            boost::property_tree::ptree tree;
            boost::property_tree::read_json(descPath.string(), tree);
            PackageInfo info;
            info.id = tree.get<std::string>("id", getFolderName(dir));
            info.title = tree.get<std::string>("titel", info.id);
            info.isExperimental = tree.get<bool>("experimentell", false) && !tree.get<bool>("freigegeben", false);
            if(const auto layer = tree.get_optional<std::string>("ebene"))
            {
                if(*layer != CRAFTED_LAYER)
                    throw std::runtime_error(std::string("'ebene' must be '") + CRAFTED_LAYER + "'");
                info.isCrafted = true;
            }
            info.wallLightPercent = std::clamp(tree.get<int>("wandlicht_prozent", 100), 0, 100);
            info.dir = dir.string();
            const auto entries = tree.get_child_optional("eintraege");
            info.numEntries = entries ? static_cast<unsigned>(entries->size()) : 0u;
            const auto ground = tree.get_child_optional("boden");
            info.numGroundTextures = ground ? static_cast<unsigned>(ground->size()) : 0u;
            return info;
        } catch(const std::exception& e)
        {
            LOG.write("HD assets: package %1% left out: %2%\n") % descPath.string() % e.what();
            return std::nullopt;
        }
    }

    void logPackage(const PackageInfo& info)
    {
        LOG.write("HD assets: package %1% \"%2%\"%3%%4% with %5% entries and %6% ground textures in %7%\n") % info.id
          % info.title % (info.isExperimental ? " (experimental)" : "") % (info.isCrafted ? " (crafted)" : "")
          % info.numEntries % info.numGroundTextures % info.dir;
    }

    /// The texture packs among the packages, all of them that are not crafted if none is one
    std::vector<const PackageInfo*> filterTexturePacks(std::vector<const PackageInfo*> candidates)
    {
        helpers::eraseIf(candidates, [](const PackageInfo* info) { return info->isCrafted; });
        if(helpers::containsIf(candidates, [](const PackageInfo* info) { return isTexturePack(*info); }))
            helpers::eraseIf(candidates, [](const PackageInfo* info) { return !isTexturePack(*info); });
        return candidates;
    }

    std::vector<const PackageInfo*> getPointers(const std::vector<PackageInfo>& infos)
    {
        std::vector<const PackageInfo*> result;
        result.reserve(infos.size());
        for(const PackageInfo& info : infos)
            result.push_back(&info);
        return result;
    }

    /// Folders to load with the texture pack (nullptr: none): the crafted package first, it takes precedence
    std::vector<std::string> getDirsToLoad(const PackageInfo* texturePack)
    {
        std::vector<std::string> dirs;
        if(const std::optional<unsigned> crafted = chooseCraftedPackage(packages))
            dirs.push_back(packages[*crafted].dir);
        if(texturePack)
            dirs.push_back(texturePack->dir);
        return dirs;
    }

    /// The package of the loaded ones that is crafted or not
    const PackageInfo* findLoaded(const bool isCrafted)
    {
        if(!isLoaded())
            return nullptr;
        const auto it = helpers::findIf(packages, [isCrafted](const PackageInfo& info) {
            return info.isCrafted == isCrafted && helpers::contains(getDirs(), info.dir);
        });
        return it == packages.end() ? nullptr : &*it;
    }
} // namespace

bool isTexturePack(const PackageInfo& package)
{
    return !package.isCrafted && (package.numEntries > 0 || !hasGround(package));
}

bool hasGround(const PackageInfo& package)
{
    return package.numGroundTextures > 0;
}

std::vector<PackageInfo> findPackages(const std::string& dir)
{
    const bfs::path dirPath(dir);
    std::vector<PackageInfo> result;
    boost::system::error_code ec;
    if(bfs::exists(dirPath / DESCRIPTION_FILE, ec))
    {
        if(auto info = readPackageInfo(dirPath))
            result.push_back(std::move(*info));
        return result;
    }
    std::vector<bfs::path> subFolders;
    for(bfs::directory_iterator it(dirPath, ec), end; !ec && it != end; it.increment(ec))
    {
        boost::system::error_code entryEc;
        if(bfs::is_directory(it->path(), entryEc) && bfs::exists(it->path() / DESCRIPTION_FILE, entryEc))
            subFolders.push_back(it->path());
    }
    // Same result on every file system: the folder name decides between packages with the same id
    helpers::sort(subFolders);
    for(const bfs::path& subFolder : subFolders)
    {
        if(auto info = readPackageInfo(subFolder))
            result.push_back(std::move(*info));
    }
    std::stable_sort(result.begin(), result.end(),
                     [](const PackageInfo& lhs, const PackageInfo& rhs) { return lhs.id < rhs.id; });
    const auto isSameId = [](const PackageInfo& lhs, const PackageInfo& rhs) { return lhs.id == rhs.id; };
    for(auto it = std::adjacent_find(result.begin(), result.end(), isSameId); it != result.end();
        it = std::adjacent_find(it, result.end(), isSameId))
    {
        LOG.write("HD assets: package %1% left out: the id %2% is also that of %3%\n") % (it + 1)->dir % it->id
          % it->dir;
        result.erase(it + 1);
    }
    return result;
}

std::optional<unsigned> choosePackage(const std::vector<PackageInfo>& packages, const std::string& wantedId)
{
    const std::vector<const PackageInfo*> candidates = filterTexturePacks(getPointers(packages));
    if(candidates.empty())
        return std::nullopt;
    const auto findIndex = [&packages, &candidates](auto predicate) -> std::optional<unsigned> {
        const auto it = helpers::findIf(candidates, [&predicate](const PackageInfo* info) { return predicate(*info); });
        if(it == candidates.end())
            return std::nullopt;
        return static_cast<unsigned>(*it - packages.data());
    };
    if(!wantedId.empty())
    {
        if(const auto index = findIndex([&wantedId](const PackageInfo& info) { return info.id == wantedId; }))
            return index;
    }
    if(const auto index = findIndex([](const PackageInfo& info) { return info.id == DEFAULT_PACKAGE_ID; }))
        return index;
    if(const auto index = findIndex([](const PackageInfo& info) { return !info.isExperimental; }))
        return index;
    return static_cast<unsigned>(candidates.front() - packages.data());
}

std::optional<unsigned> chooseCraftedPackage(const std::vector<PackageInfo>& packages)
{
    const auto isCrafted = [](const PackageInfo& info) { return info.isCrafted; };
    auto it = helpers::findIf(packages, [&isCrafted](const PackageInfo& info) {
        return isCrafted(info) && info.id == DEFAULT_CRAFTED_PACKAGE_ID;
    });
    if(it == packages.end())
        it = helpers::findIf(packages, isCrafted);
    if(it == packages.end())
        return std::nullopt;
    return static_cast<unsigned>(it - packages.begin());
}

bool loadPackages(const std::string& dir, const std::string& wantedId, const std::string& wantedGroundId,
                  const bool isTexturePackNeeded)
{
    folder = dir;
    packages = findPackages(dir);
    groundPackageId.clear();
    const std::optional<unsigned> chosen = choosePackage(packages, wantedId);
    if(!chosen && !chooseCraftedPackage(packages))
    {
        LOG.write("HD assets: no package in %1% (%2% in it or in its sub folders)\n") % dir % DESCRIPTION_FILE;
        return false;
    }
    for(const PackageInfo& info : packages)
        logPackage(info);
    const PackageInfo* texturePack = chosen ? &packages[*chosen] : nullptr;
    if(isTexturePackNeeded && (!texturePack || !isTexturePack(*texturePack)))
    {
        LOG.write("HD assets: no texture pack in %1%\n") % dir;
        return false;
    }
    if(!wantedId.empty() && (!texturePack || texturePack->id != wantedId))
        LOG.write("HD assets: no package %1%, using %2%\n") % wantedId % (texturePack ? texturePack->id : "none");
    if(wantedGroundId != ORIGINAL_GROUND_ID && (wantedGroundId.empty() || !selectGroundPackage(wantedGroundId)))
    {
        if(helpers::containsIf(
             packages, [](const PackageInfo& info) { return info.id == DEFAULT_GROUND_PACKAGE_ID && hasGround(info); }))
            selectGroundPackage(DEFAULT_GROUND_PACKAGE_ID);
        if(!wantedGroundId.empty())
            LOG.write("HD assets: no ground package %1%, using %2%\n") % wantedGroundId
              % (groundPackageId.empty() ? ORIGINAL_GROUND_ID : groundPackageId);
    }
    if(load(getDirsToLoad(texturePack)))
        return true;
    // Nothing of the folder is shown, also not its ground
    groundPackageId.clear();
    return false;
}

const std::vector<PackageInfo>& getPackages()
{
    return packages;
}

const std::string& getFolder()
{
    return folder;
}

std::vector<const PackageInfo*> getTexturePacks()
{
    return filterTexturePacks(getPointers(packages));
}

std::vector<const PackageInfo*> getGroundPackages()
{
    std::vector<const PackageInfo*> result = getPointers(packages);
    helpers::eraseIf(result, [](const PackageInfo* info) { return !hasGround(*info); });
    return result;
}

const PackageInfo* getActivePackage()
{
    return findLoaded(false);
}

const PackageInfo* getCraftedPackage()
{
    return findLoaded(true);
}

bool selectPackage(const std::string& id)
{
    const std::vector<const PackageInfo*> texturePacks = getTexturePacks();
    const auto it = helpers::findIf(texturePacks, [&id](const PackageInfo* info) { return info->id == id; });
    if(it == texturePacks.end())
    {
        LOG.write("HD assets: no texture pack %1%\n") % id;
        return false;
    }
    const PackageInfo& package = **it;
    if(&package == getActivePackage())
        return true;
    const bool wasShown = isSwitchedOn();
    // Fails before it drops the active package if the description cannot be read
    if(!load(getDirsToLoad(&package)))
        return false;
    setShown(wasShown);
    repeatPreload();
    LOG.write("HD assets: switched to package %1% \"%2%\"\n") % package.id % package.title;
    return true;
}

bool selectGroundPackage(const std::string& id)
{
    if(id.empty())
    {
        if(!groundPackageId.empty())
            LOG.write("HD assets: original ground\n");
        groundPackageId.clear();
        return true;
    }
    const auto it =
      helpers::findIf(packages, [&id](const PackageInfo& info) { return info.id == id && hasGround(info); });
    if(it == packages.end())
    {
        LOG.write("HD assets: no package %1% with ground textures\n") % id;
        return false;
    }
    if(groundPackageId != id)
        LOG.write("HD assets: ground from package %1% \"%2%\"\n") % it->id % it->title;
    groundPackageId = id;
    return true;
}

const PackageInfo* getGroundPackage()
{
    if(groundPackageId.empty())
        return nullptr;
    const auto it = helpers::findIf(packages, [](const PackageInfo& info) { return info.id == groundPackageId; });
    return it == packages.end() ? nullptr : &*it;
}

} // namespace hdAssets
