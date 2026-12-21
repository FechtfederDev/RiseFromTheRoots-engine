// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <boost/filesystem/path.hpp>
#include <functional>
#include <map>
#include <optional>
#include <set>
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
/// File listing the sets of HD graphics in the folder of the HD packages
constexpr const char* SETS_FILE = "assetsets.json";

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
    /// The images are the frames of an animation the game plays (not stages or variants)
    bool isAnimation = false;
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

/// A set of HD graphics made by one model: an HD package of the game or a set only for the viewer (samples of a model
/// the game does not use). Its graphics are in its folder like those of a package. Empty texts are unknown.
struct SetInfo
{
    /// Id of the package, else of the set
    std::string id;
    /// Name shown in the choice of the set, the id if none is given
    std::string title;
    /// Folder of a set that is no package, relative to the folder of the HD packages; empty for a package
    std::string folder;
    std::string model;
    std::string license;
    /// What it takes to make the set, like the memory of the graphics card
    std::string performance;
    /// How far the set is: complete, experimental, a sample
    std::string state;
    /// Where it comes from: the run or the folder it was made in
    std::string source;
};

/// The catalog in the file, nullopt (and a log line) if it is missing or cannot be read
std::optional<Catalog> readCatalog(const boost::filesystem::path& file);
/// The sets in the file in their order, empty without it (and a log line if it cannot be read). A set with the id of an
/// earlier one and one with a folder outside the folder of the file are left out.
std::vector<SetInfo> readSets(const boost::filesystem::path& file);
/// The graphics of the package in the folder with their paths in it, nullopt (and a log line) if it has no file of
/// them or it cannot be read
std::optional<PackageImages> readPackageImages(const boost::filesystem::path& packageDir);

enum class Status
{
    /// The set has it, the game shows it
    Converted,
    /// The set has it, but the game shows the crafted graphic
    ConvertedCrafted,
    /// The set does not have it, the game shows the crafted graphic
    Crafted,
    /// The game draws it with a shader of the mod, whether the set has it or not
    Shader,
    /// The images of the group do not share their status
    Partly,
    /// The game shows the original
    Missing
};

/// Whether the game draws the image with a shader instead of a graphic
using IsDrawnByShader = std::function<bool(const ImageId&)>;

/// The graphics the game shows with a package: images drawn by a shader come first, then those of the crafted package.
/// A building (with its shadow, construction site and door) with a crafted graphic takes none of its graphics from the
/// package, as in the game.
class PackageView
{
public:
    /// isCrafted: the package is the one of the crafted graphics; crafted: that package, shown with this one (nullptr
    /// if there is none or this is it); isDrawnByShader: the images the game draws with a shader (none if empty)
    PackageView(const PackageImages& package, bool isCrafted, const PackageImages* crafted,
                IsDrawnByShader isDrawnByShader = {});

    struct Shown
    {
        /// Not Partly
        Status status;
        /// The graphic the game shows, nullptr if missing or drawn by a shader
        const PackageImage* image;
        /// The graphic of the package if the game shows a crafted one or a shader instead, else nullptr
        const PackageImage* packageImage;
    };
    Shown getImage(const ImageId& id) const;
    /// Status of all images of the group: Shader if the game draws one of them with a shader, else the one they share,
    /// else Partly (Missing if it has none)
    Status getStatus(const Group& group) const;

private:
    /// Unit of the image (hdAssets::getFirstOfUnit) as the archive of the game and the first index
    static ImageId getUnit(const ImageId& id);

    const PackageImages& package_;
    bool isCrafted_;
    const PackageImages* crafted_;
    IsDrawnByShader isDrawnByShader_;
    /// Units with a crafted graphic
    std::set<ImageId> craftedUnits_;
};

/// Number of images of a category of the catalog, each counted once
struct Coverage
{
    unsigned numImages = 0;
    /// Images the set has (also those the game shows crafted instead)
    unsigned numConverted = 0;
    /// Images the game shows from the crafted graphics or draws with a shader
    unsigned numCrafted = 0;
};
/// The coverage of each category of the catalog by the view, in the order of the categories
std::vector<Coverage> getCoverage(const Catalog& catalog, const PackageView& view);

/// The groups of the category in the order of the catalog, only those of the people if one is given
std::vector<const Group*> filterGroups(const Catalog& catalog, const std::string& category,
                                       const std::optional<std::string>& people);
/// The people of the groups of the category, sorted, without the empty one
std::vector<std::string> getPeople(const Catalog& catalog, const std::string& category);

/// State of a finished building in the ids of the catalog, the other states of the building are its parts
constexpr const char* FINISHED_STATE = "fertig";

/// A part of an entry of the list: another state or the winter of a building, or an image of the group of the entry
struct ListPart
{
    const Group* group;
    /// State of the group, the last part of its id; empty for an image
    std::string state;
    /// The group is of the winter
    bool isWinter = false;
    /// Index of the image in the group if the part is one of its images (a frame of an animation)
    std::optional<unsigned> imageIdx = std::nullopt;
};

/// An entry of the list of graphics: a group with the groups that are parts of it
struct ListEntry
{
    /// Id of what the entry shows: the id of the group, for a building its category, people and name
    std::string id;
    const Group* group;
    /// The winter and the other states of a building or the images of a group, in the order of makeEntries
    std::vector<ListPart> parts;
    /// People and name of a building in the catalog, empty for another group
    std::string people, building;
};

/// Whether two groups show the same pictures
using IsSamePicture = std::function<bool(const Group&, const Group&)>;

/// The groups as entries of the list in their order. A building is one entry for its seasons: the finished building
/// of the summer (of the only season it has) with as its parts the finished building of the winter, then every other
/// state of the summer, each followed by that of the winter if the winter looks different (isSame). Every other group
/// is an entry of its own, with its images as its parts if it has more than one.
std::vector<ListEntry> makeEntries(const std::vector<const Group*>& groups, const IsSamePicture& isSame);
/// State of the group, the last part of its id
std::string getState(const Group& group);

} // namespace graphicsMod::assetViewer
