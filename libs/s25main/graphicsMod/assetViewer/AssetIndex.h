// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <boost/filesystem/path.hpp>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

/// Index of the asset viewer: the groups of the catalog of the original graphics (a building, a ware, the frames of an
/// animation) and, for each HD package, which of their images it has and what is known of how they were made. Read
/// from files the installation puts into the folder of the HD packages (the catalog) and into each package (its
/// graphics); without them the viewer has no list. Display only, nothing here touches the game.
namespace graphicsMod::assetViewer {

/// File of the catalog in the folder of the HD packages
constexpr const char* CATALOG_FILE = "assetkatalog.json";
/// File with the graphics of a package in the folder of the package
constexpr const char* PACKAGE_FILE = "assetinfo.json";

/// An image of an archive of the game: the path of the archive (with the placeholders of RttrConfig) and the index
using ImageId = std::pair<std::string, unsigned>;

struct Category
{
    std::string id;
    /// English title, translated when shown
    std::string title;
};

struct Group
{
    /// Id in the catalog, the path of category, people or landscape, object and state
    std::string id;
    std::string category;
    /// People of the group, empty if it belongs to none
    std::string people;
    std::vector<ImageId> images;
};

struct Catalog
{
    std::vector<Category> categories;
    std::vector<Group> groups;
};

/// An HD graphic of a package and how it was made; empty texts are unknown
struct PackageImage
{
    boost::filesystem::path picture;
    /// Layer of the player color, empty if the graphic has none
    boost::filesystem::path playerPicture;
    /// Size of the HD graphic over the size of the original
    unsigned factor = 1;
    std::string model;
    /// Prompt or description given to the model
    std::string description;
    std::string method;
    /// What it was made from: the generated candidate, the graphic it was taken from
    std::string source;
    std::optional<unsigned> seed;
};

using PackageImages = std::map<ImageId, PackageImage>;

/// The catalog in the file, nullopt (and a log line) if it is missing or cannot be read
std::optional<Catalog> readCatalog(const boost::filesystem::path& file);
/// The graphics of the package in the folder with their paths in it, nullopt (and a log line) if it has no file of
/// them or it cannot be read
std::optional<PackageImages> readPackageImages(const boost::filesystem::path& packageDir);

enum class Status
{
    /// Scaled up from the original by the package
    Converted,
    /// Made for the game, shown with every package
    Crafted,
    /// Some images of the group are there, others not
    Partly,
    Missing
};

/// The graphics the game shows with a package: a crafted graphic before the one of the package
class PackageView
{
public:
    /// isCrafted: the package is the one of the crafted graphics; crafted: that package, shown with this one (nullptr
    /// if there is none or this is it)
    PackageView(const PackageImages& package, bool isCrafted, const PackageImages* crafted);

    struct Shown
    {
        /// Converted, Crafted or Missing
        Status status;
        /// nullptr if missing
        const PackageImage* image;
    };
    Shown getImage(const ImageId& id) const;
    /// Status of all images of the group: the one they share, else Partly (Missing if it has none)
    Status getStatus(const Group& group) const;

private:
    const PackageImages& package_;
    bool isCrafted_;
    const PackageImages* crafted_;
};

/// The groups of the category in the order of the catalog, only those of the people if one is given
std::vector<const Group*> filterGroups(const Catalog& catalog, const std::string& category,
                                       const std::optional<std::string>& people);
/// The people of the groups of the category, sorted, without the empty one
std::vector<std::string> getPeople(const Catalog& catalog, const std::string& category);

} // namespace graphicsMod::assetViewer
