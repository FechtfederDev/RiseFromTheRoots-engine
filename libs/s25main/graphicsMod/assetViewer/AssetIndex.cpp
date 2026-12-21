// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/assetViewer/AssetIndex.h"
#include "RTTR_Assert.h"
#include "hd/HdAssets.h"
#include "helpers/containerUtils.h"
#include "s25util/Log.h"
#include "s25util/strAlgos.h"
#include <boost/algorithm/string/classification.hpp>
#include <boost/algorithm/string/split.hpp>
#include <boost/filesystem/operations.hpp>
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>
#include <algorithm>
#include <exception>
#include <map>
#include <set>
#include <stdexcept>

namespace bfs = boost::filesystem;
using boost::property_tree::ptree;

namespace graphicsMod::assetViewer {
namespace {
    /// Version of both files this reader understands
    constexpr unsigned FORMAT_VERSION = 1;
    /// Kind of a group of the catalog whose images are the frames of an animation
    constexpr const char* ANIMATION_KIND = "animation";

    /// Seasons of a building in the ids of the catalog (category/people/season/building/state)
    constexpr const char* SUMMER = "sommer";
    constexpr const char* WINTER = "winter";

    /// What makes a group part of a building
    struct BuildingId
    {
        /// The id without the season and the state, the same for all groups of the building; empty if the id has a
        /// single part
        std::string key;
        /// Name of the building in the catalog, empty if the id names no season
        std::string name;
        bool isWinter = false;
    };

    BuildingId getBuildingId(const Group& group)
    {
        std::vector<std::string> parts;
        boost::split(parts, group.id, boost::is_any_of("/"));
        BuildingId id;
        if(parts.size() == 5 && (parts[2] == SUMMER || parts[2] == WINTER))
        {
            id.key = parts[0] + "/" + parts[1] + "/" + parts[3];
            id.name = parts[3];
            id.isWinter = parts[2] == WINTER;
        } else if(parts.size() > 1)
            id.key = group.id.substr(0, group.id.rfind('/'));
        return id;
    }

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
                        {},
                        node->get<std::string>("art", "") == ANIMATION_KIND};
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

std::vector<SetInfo> readSets(const bfs::path& file)
{
    boost::system::error_code ec;
    if(!bfs::exists(file, ec))
        return {};
    try
    {
        const ptree tree = readFile(file);
        std::vector<SetInfo> sets;
        for(const ptree* node : getElements(tree.get_child("sets")))
        {
            SetInfo set;
            set.id = node->get<std::string>("id");
            set.title = node->get<std::string>("titel", set.id);
            set.folder = node->get<std::string>("ordner", "");
            set.model = node->get<std::string>("modell", "");
            set.license = node->get<std::string>("lizenz", "");
            set.performance = node->get<std::string>("leistung", "");
            set.state = node->get<std::string>("status", "");
            set.source = node->get<std::string>("quelle", "");
            const bfs::path folder(set.folder);
            const bool isInside =
              !folder.has_root_path()
              && std::none_of(folder.begin(), folder.end(), [](const bfs::path& part) { return part == ".."; });
            const bool isKnown = helpers::containsIf(sets, [&set](const SetInfo& other) { return other.id == set.id; });
            if(!isInside || isKnown)
            {
                LOG.write("Asset viewer: set %1% left out: %2%\n") % set.id
                  % (isKnown ? "its id is that of an earlier set" : "its folder is outside");
                continue;
            }
            sets.push_back(std::move(set));
        }
        return sets;
    } catch(const std::exception& e)
    {
        LOG.write("Asset viewer: no sets from %1%: %2%\n") % file.string() % e.what();
        return {};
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

PackageView::PackageView(const PackageImages& package, bool isCrafted, const PackageImages* crafted,
                         IsDrawnByShader isDrawnByShader)
    : package_(package), isCrafted_(isCrafted), crafted_(isCrafted ? nullptr : crafted),
      isDrawnByShader_(std::move(isDrawnByShader))
{
    if(crafted_)
    {
        for(const auto& idAndImage : *crafted_)
            craftedUnits_.insert(getUnit(idAndImage.first));
    }
}

ImageId PackageView::getUnit(const ImageId& id)
{
    const std::string archive = s25util::toLower(bfs::path(id.first).stem().string());
    return ImageId(id.first, hdAssets::getFirstOfUnit(archive, id.second));
}

PackageView::Shown PackageView::getImage(const ImageId& id) const
{
    const auto itPackage = package_.find(id);
    const PackageImage* image = itPackage == package_.end() ? nullptr : &itPackage->second;
    if(isDrawnByShader_ && isDrawnByShader_(id))
        return Shown{Status::Shader, nullptr, image};
    if(isCrafted_)
        return image ? Shown{Status::ConvertedCrafted, image, nullptr} : Shown{Status::Missing, nullptr, nullptr};
    if(crafted_)
    {
        const auto itCrafted = crafted_->find(id);
        if(itCrafted != crafted_->end())
            return Shown{image ? Status::ConvertedCrafted : Status::Crafted, &itCrafted->second, image};
        // The crafted package gives the other graphics of the building: the game shows the original
        if(craftedUnits_.contains(getUnit(id)))
            return Shown{Status::Missing, nullptr, nullptr};
    }
    return image ? Shown{Status::Converted, image, nullptr} : Shown{Status::Missing, nullptr, nullptr};
}

Status PackageView::getStatus(const Group& group) const
{
    std::optional<Status> shared;
    bool isPartly = false;
    for(const ImageId& id : group.images)
    {
        const Status status = getImage(id).status;
        if(status == Status::Shader)
            return status;
        isPartly = isPartly || (shared && *shared != status);
        shared = status;
    }
    return isPartly ? Status::Partly : shared.value_or(Status::Missing);
}

std::vector<Coverage> getCoverage(const Catalog& catalog, const PackageView& view)
{
    std::map<std::string, std::set<ImageId>> imagesOfCategory;
    for(const Group& group : catalog.groups)
        imagesOfCategory[group.category].insert(group.images.begin(), group.images.end());
    std::vector<Coverage> result;
    result.reserve(catalog.categories.size());
    for(const Category& category : catalog.categories)
    {
        Coverage coverage;
        for(const ImageId& id : imagesOfCategory[category.id])
        {
            const PackageView::Shown shown = view.getImage(id);
            coverage.numImages++;
            if(shown.status == Status::Converted || shown.status == Status::ConvertedCrafted
               || (shown.status == Status::Shader && shown.packageImage))
                coverage.numConverted++;
            if(shown.status == Status::ConvertedCrafted || shown.status == Status::Crafted
               || shown.status == Status::Shader)
                coverage.numCrafted++;
        }
        result.push_back(coverage);
    }
    return result;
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

std::vector<ListEntry> makeEntries(const std::vector<const Group*>& groups, const IsSamePicture& isSame)
{
    struct Building
    {
        std::optional<unsigned> entryIdx;
        /// The groups of each season by their state, in the order of the catalog
        std::vector<const Group*> summer, winter;
    };
    std::map<std::string, Building> buildings;
    for(const Group* group : groups)
    {
        const BuildingId id = getBuildingId(*group);
        if(getState(*group) == FINISHED_STATE && !id.key.empty())
            buildings.emplace(id.key, Building{});
    }
    // An entry for each building where its first finished group is, the other groups in their place
    std::vector<ListEntry> entries;
    for(const Group* group : groups)
    {
        const BuildingId id = getBuildingId(*group);
        const auto building = buildings.find(id.key);
        if(building == buildings.end())
        {
            ListEntry& entry = entries.emplace_back(
              ListEntry{.id = group->id, .group = group, .parts = {}, .people = {}, .building = {}});
            if(group->images.size() > 1u)
            {
                for(unsigned i = 0; i < group->images.size(); ++i)
                    entry.parts.push_back(ListPart{.group = group, .state = {}, .imageIdx = i});
            }
            continue;
        }
        if(getState(*group) == FINISHED_STATE && !building->second.entryIdx)
        {
            building->second.entryIdx = static_cast<unsigned>(entries.size());
            entries.push_back(ListEntry{id.key, group, {}, group->people, id.name});
        }
        (id.isWinter ? building->second.winter : building->second.summer).push_back(group);
    }
    for(const auto& idAndBuilding : buildings)
    {
        const Building& building = idAndBuilding.second;
        RTTR_Assert(building.entryIdx);
        ListEntry& entry = entries[*building.entryIdx];
        const auto findState = [](const std::vector<const Group*>& season, const std::string& state) -> const Group* {
            const auto it = std::find_if(season.begin(), season.end(),
                                         [&state](const Group* group) { return getState(*group) == state; });
            return it == season.end() ? nullptr : *it;
        };
        const Group* summerFinished = findState(building.summer, FINISHED_STATE);
        const Group* winterFinished = findState(building.winter, FINISHED_STATE);
        entry.group = summerFinished ? summerFinished : winterFinished;
        if(summerFinished && winterFinished)
            entry.parts.push_back(ListPart{winterFinished, FINISHED_STATE, true});
        for(const Group* summer : building.summer)
        {
            const std::string state = getState(*summer);
            if(state == FINISHED_STATE)
                continue;
            entry.parts.push_back(ListPart{summer, state, false});
            const Group* winter = findState(building.winter, state);
            if(winter && !isSame(*summer, *winter))
                entry.parts.push_back(ListPart{winter, state, true});
        }
        // States only in the winter, or of a building only of the winter
        for(const Group* winter : building.winter)
        {
            const std::string state = getState(*winter);
            if(winter != entry.group && state != FINISHED_STATE && !findState(building.summer, state))
                entry.parts.push_back(ListPart{winter, state, summerFinished != nullptr});
        }
    }
    return entries;
}

std::string getState(const Group& group)
{
    const auto pos = group.id.rfind('/');
    return pos == std::string::npos ? group.id : group.id.substr(pos + 1);
}

} // namespace graphicsMod::assetViewer
