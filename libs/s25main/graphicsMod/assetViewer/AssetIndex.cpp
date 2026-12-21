// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/assetViewer/AssetIndex.h"
#include "s25util/Log.h"
#include <boost/filesystem/operations.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>
#include <algorithm>
#include <exception>
#include <stdexcept>

namespace bfs = boost::filesystem;
using boost::property_tree::ptree;

namespace graphicsMod::assetViewer {
namespace {
    /// Version of both files this reader understands
    constexpr unsigned FORMAT_VERSION = 1;

    ptree readFile(const bfs::path& file)
    {
        ptree tree;
        boost::property_tree::read_json(file.string(), tree);
        if(tree.get<unsigned>("version") != FORMAT_VERSION)
            throw std::runtime_error("unknown version");
        return tree;
    }

    /// The values of a JSON array in order
    std::vector<const ptree*> getElements(const ptree& array)
    {
        std::vector<const ptree*> result;
        for(const auto& element : array)
            result.push_back(&element.second);
        return result;
    }

    ImageId readImage(const ptree& node, const std::vector<std::string>& archives)
    {
        const std::vector<const ptree*> pair = getElements(node);
        if(pair.size() != 2u)
            throw std::runtime_error("an image is not [archive, index]");
        const auto archive = pair[0]->get_value<unsigned>();
        if(archive >= archives.size())
            throw std::runtime_error("archive of an image out of range");
        return ImageId(archives[archive], pair[1]->get_value<unsigned>());
    }
} // namespace

std::optional<Catalog> readCatalog(const bfs::path& file)
{
    try
    {
        const ptree tree = readFile(file);
        std::vector<std::string> archives;
        for(const ptree* archive : getElements(tree.get_child("archive")))
            archives.push_back(archive->get_value<std::string>());
        Catalog catalog;
        for(const ptree* category : getElements(tree.get_child("kategorien")))
            catalog.categories.push_back(
              Category{category->get<std::string>("id"), category->get<std::string>("titel")});
        for(const ptree* node : getElements(tree.get_child("gruppen")))
        {
            Group group{node->get<std::string>("id"),
                        node->get<std::string>("kategorie"),
                        node->get<std::string>("volk", ""),
                        {}};
            for(const ptree* image : getElements(node->get_child("bilder")))
                group.images.push_back(readImage(*image, archives));
            catalog.groups.push_back(std::move(group));
        }
        return catalog;
    } catch(const std::exception& e)
    {
        LOG.write("Asset viewer: no catalog from %1%: %2%\n") % file.string() % e.what();
        return std::nullopt;
    }
}

std::optional<PackageImages> readPackageImages(const bfs::path& packageDir)
{
    const bfs::path file = packageDir / PACKAGE_FILE;
    boost::system::error_code ec;
    if(!bfs::exists(file, ec))
        return std::nullopt;
    try
    {
        const ptree tree = readFile(file);
        PackageImages images;
        for(const ptree* node : getElements(tree.get_child("eintraege")))
        {
            PackageImage image;
            image.picture = packageDir / node->get<std::string>("bild");
            if(const auto player = node->get_optional<std::string>("spieler"))
                image.playerPicture = packageDir / *player;
            image.factor = std::max(1u, node->get<unsigned>("faktor", 1u));
            image.model = node->get<std::string>("modell", "");
            image.description = node->get<std::string>("beschreibung", "");
            image.method = node->get<std::string>("verfahren", "");
            image.source = node->get<std::string>("quelle", "");
            if(const auto seed = node->get_optional<unsigned>("seed"))
                image.seed = *seed;
            images.emplace(ImageId(node->get<std::string>("datei"), node->get<unsigned>("index")), std::move(image));
        }
        return images;
    } catch(const std::exception& e)
    {
        LOG.write("Asset viewer: no graphics of the package from %1%: %2%\n") % file.string() % e.what();
        return std::nullopt;
    }
}

PackageView::PackageView(const PackageImages& package, bool isCrafted, const PackageImages* crafted)
    : package_(package), isCrafted_(isCrafted), crafted_(isCrafted ? nullptr : crafted)
{}

PackageView::Shown PackageView::getImage(const ImageId& id) const
{
    if(crafted_)
    {
        const auto it = crafted_->find(id);
        if(it != crafted_->end())
            return Shown{Status::Crafted, &it->second};
    }
    const auto it = package_.find(id);
    if(it == package_.end())
        return Shown{Status::Missing, nullptr};
    return Shown{isCrafted_ ? Status::Crafted : Status::Converted, &it->second};
}

Status PackageView::getStatus(const Group& group) const
{
    std::optional<Status> shared;
    for(const ImageId& id : group.images)
    {
        const Status status = getImage(id).status;
        if(shared && *shared != status)
            return Status::Partly;
        shared = status;
    }
    return shared.value_or(Status::Missing);
}

std::vector<const Group*> filterGroups(const Catalog& catalog, const std::string& category,
                                       const std::optional<std::string>& people)
{
    std::vector<const Group*> result;
    for(const Group& group : catalog.groups)
    {
        if(group.category == category && (!people || group.people == *people))
            result.push_back(&group);
    }
    return result;
}

std::vector<std::string> getPeople(const Catalog& catalog, const std::string& category)
{
    std::vector<std::string> result;
    for(const Group& group : catalog.groups)
    {
        if(group.category == category && !group.people.empty())
            result.push_back(group.people);
    }
    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
}

} // namespace graphicsMod::assetViewer
