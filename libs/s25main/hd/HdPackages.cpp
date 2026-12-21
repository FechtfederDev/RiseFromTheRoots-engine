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

namespace bfs = boost::filesystem;

namespace hdAssets {
namespace {
    constexpr const char* DESCRIPTION_FILE = "hd.json";

    /// Packages found by loadPackages, in the order of their ids
    std::vector<PackageInfo> packages;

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
            info.isExperimental = tree.get<bool>("experimentell", false);
            info.dir = dir.string();
            const auto entries = tree.get_child_optional("eintraege");
            info.numEntries = entries ? static_cast<unsigned>(entries->size()) : 0u;
            return info;
        } catch(const std::exception& e)
        {
            LOG.write("HD assets: package %1% left out: %2%\n") % descPath.string() % e.what();
            return std::nullopt;
        }
    }

    void logPackage(const PackageInfo& info)
    {
        LOG.write("HD assets: package %1% \"%2%\"%3% with %4% entries in %5%\n") % info.id % info.title
          % (info.isExperimental ? " (experimental)" : "") % info.numEntries % info.dir;
    }
} // namespace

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
    std::ranges::stable_sort(result, {}, &PackageInfo::id);
    const auto isSameId = [](const PackageInfo& lhs, const PackageInfo& rhs) { return lhs.id == rhs.id; };
    for(auto it = std::ranges::adjacent_find(result, isSameId); it != result.end();
        it = std::ranges::adjacent_find(it, result.end(), isSameId))
    {
        LOG.write("HD assets: package %1% left out: the id %2% is also that of %3%\n") % (it + 1)->dir % it->id
          % it->dir;
        result.erase(it + 1);
    }
    return result;
}

std::optional<unsigned> choosePackage(const std::vector<PackageInfo>& packages, const std::string& wantedId)
{
    if(packages.empty())
        return std::nullopt;
    const auto findIndex = [&packages](auto predicate) -> std::optional<unsigned> {
        const std::ptrdiff_t index = helpers::indexOfIf(packages, predicate);
        if(index < 0)
            return std::nullopt;
        return static_cast<unsigned>(index);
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
    return 0u;
}

bool loadPackages(const std::string& dir, const std::string& wantedId)
{
    packages = findPackages(dir);
    const std::optional<unsigned> chosen = choosePackage(packages, wantedId);
    if(!chosen)
    {
        LOG.write("HD assets: no package in %1% (%2% in it or in its sub folders)\n") % dir % DESCRIPTION_FILE;
        return false;
    }
    for(const PackageInfo& info : packages)
        logPackage(info);
    const PackageInfo& info = packages[*chosen];
    if(!wantedId.empty() && info.id != wantedId)
        LOG.write("HD assets: no package %1%, using %2%\n") % wantedId % info.id;
    return load(info.dir);
}

const std::vector<PackageInfo>& getPackages()
{
    return packages;
}

const PackageInfo* getActivePackage()
{
    if(!isLoaded())
        return nullptr;
    const auto it = helpers::findIf(packages, [](const PackageInfo& info) { return info.dir == getDir(); });
    return it == packages.end() ? nullptr : &*it;
}

bool selectPackage(const std::string& id)
{
    const auto it = helpers::findIf(packages, [&id](const PackageInfo& info) { return info.id == id; });
    if(it == packages.end())
    {
        LOG.write("HD assets: no package %1%\n") % id;
        return false;
    }
    if(&*it == getActivePackage())
        return true;
    const bool wasShown = isShown();
    // Fails before it drops the active package if the description cannot be read
    if(!load(it->dir))
        return false;
    setShown(wasShown);
    repeatPreload();
    LOG.write("HD assets: switched to package %1% \"%2%\"\n") % it->id % it->title;
    return true;
}

std::string getNextPackageId()
{
    if(packages.empty())
        return "";
    const PackageInfo* active = getActivePackage();
    if(!active)
        return packages.front().id;
    const auto next = static_cast<size_t>(active - packages.data()) + 1;
    return packages[next % packages.size()].id;
}

} // namespace hdAssets
