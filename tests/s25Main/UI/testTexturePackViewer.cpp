// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Loader.h"
#include "RttrConfig.h"
#include "controls/ctrlComboBox.h"
#include "controls/ctrlTable.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextDeepening.h"
#include "desktops/dskTexturePackViewer.h"
#include "graphicsMod/assetViewer/AssetPictures.h"
#include "graphicsMod/assetViewer/PackContents.h"
#include "graphicsMod/assetViewer/SetPreview.h"
#include "hd/HdPng.h"
#include "lua/GameDataLoader.h"
#include "ogl/glArchivItem_Bitmap_Raw.h"
#include "texturePacks/TexturePacks.h"
#include "uiHelper/pngFiles.hpp"
#include "uiHelper/uiHelpers.hpp"
#include "gameData/TerrainDesc.h"
#include "gameData/WorldDescription.h"
#include "libsiedler2/Archiv.h"
#include "libsiedler2/ArchivItem_Palette.h"
#include "libsiedler2/PixelBufferBGRA.h"
#include "libsiedler2/PixelBufferPaletted.h"
#include "libsiedler2/libsiedler2.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/filesystem/operations.hpp>
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <memory>
#include <string>
#include <vector>

namespace av = graphicsMod::assetViewer;
namespace bfs = boost::filesystem;

namespace {
/// Size of an atlas of the terrain
constexpr unsigned ATLAS_SIZE = 256;
/// Images of the map the pack with objects has: the first frame of the first tree, its first shadow, another object
constexpr unsigned TREE_IMAGE = 200;
constexpr unsigned TREE_SHADOW = 350;
constexpr unsigned OTHER_OBJECT = 700;
/// Images of a tree: its frames, then its shadows
constexpr unsigned TREE_FRAMES = 15;

struct PackViewerFixture : uiHelper::Fixture
{
    rttr::test::TmpFolder dir;
    rttr::test::LogAccessor logAcc;
    const bfs::path oldUser = RTTRCONFIG.expandPath("<RTTR_USERDATA>");
    const bfs::path oldGame = RTTRCONFIG.expandPath("<RTTR_GAME>");

    PackViewerFixture()
    {
        LOADER.loadDummyMapFiles();
        RTTRCONFIG.overridePathMapping("USERDATA", dir / "user");
        RTTRCONFIG.overridePathMapping("GAME", dir / "game");
        writeAtlas(getPackDir("green_by_someone") / "TEX5(Green).LBM");
        writeAtlas(getPackDir("described") / "TEX7.LBM");
        boost::nowide::ofstream(getPackDir("described") / "Readme.txt")
          << "A pack\nAuthor: Alice\nLicense: CC-BY 4.0\nSource: example.org\n";
        libsiedler2::Archiv objects;
        objects.alloc(OTHER_OBJECT + 1);
        for(const unsigned index : {TREE_IMAGE, TREE_SHADOW, OTHER_OBJECT})
            objects.set(index, makeBitmap());
        BOOST_TEST_REQUIRE(
          libsiedler2::write(getPackDir("objects") / "MAP_0_Z.LST", objects, LOADER.getPaletteN("pal5")) == 0);
    }
    ~PackViewerFixture()
    {
        RTTRCONFIG.overridePathMapping("USERDATA", oldUser);
        RTTRCONFIG.overridePathMapping("GAME", oldGame);
    }

    bfs::path getPackDir(const std::string& name) const
    {
        const bfs::path packDir = dir / "user" / "textures" / name;
        bfs::create_directories(packDir);
        return packDir;
    }
    static std::unique_ptr<glArchivItem_Bitmap_Raw> makeBitmap()
    {
        auto bmp = std::make_unique<glArchivItem_Bitmap_Raw>();
        libsiedler2::PixelBufferBGRA buffer(2, 2);
        BOOST_TEST_REQUIRE(bmp->create(buffer) == 0);
        return bmp;
    }
    static void writeAtlas(const bfs::path& file)
    {
        auto palette = std::make_unique<libsiedler2::ArchivItem_Palette>();
        libsiedler2::PixelBufferPaletted buffer(ATLAS_SIZE, ATLAS_SIZE, 1);
        auto image = std::make_unique<glArchivItem_Bitmap_Raw>();
        BOOST_TEST_REQUIRE(image->create(buffer, palette.get()) == 0);
        image->setPalette(std::move(palette));
        libsiedler2::Archiv archive;
        archive.push(std::move(image));
        BOOST_TEST_REQUIRE(libsiedler2::write(file, archive) == 0);
    }
    const texturePacks::Pack& findPack(const std::string& name)
    {
        packs = texturePacks::findPacks(texturePacks::getDefaultRoots());
        const auto it = std::find_if(packs.begin(), packs.end(),
                                     [&name](const texturePacks::Pack& pack) { return pack.name == name; });
        BOOST_TEST_REQUIRE((it != packs.end()));
        return *it;
    }
    std::vector<texturePacks::Pack> packs;
};

const av::PackSection& findSection(const std::vector<av::PackSection>& sections, av::PackSectionKind kind)
{
    const auto it = std::find_if(sections.begin(), sections.end(),
                                 [kind](const av::PackSection& section) { return section.kind == kind; });
    BOOST_TEST_REQUIRE((it != sections.end()));
    return *it;
}

std::vector<std::string> getItems(const ctrlComboBox& choice)
{
    std::vector<std::string> items;
    for(unsigned i = 0; i < choice.getNumItems(); i++)
        items.push_back(choice.getText(i));
    return items;
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(ReturnToFutureSuite, PackViewerFixture)

BOOST_AUTO_TEST_CASE(PackListsItsTexturesAndObjectsByLandscape)
{
    WorldDescription world;
    BOOST_TEST_REQUIRE(GameDataLoader(world).load());
    av::Pictures pictures;

    // An atlas: every texture of the terrain cut from it, the edges and roads
    const auto green = av::listContents(findPack("green_by_someone"), world, pictures);
    BOOST_TEST_REQUIRE(!green.empty());
    BOOST_TEST(std::all_of(green.begin(), green.end(), [](const av::PackSection& s) { return s.landscape == 0u; }));
    const av::PackSection& terrain = findSection(green, av::PackSectionKind::Terrain);
    const auto numGreenTerrains = std::count_if(world.terrain.begin(), world.terrain.end(), [](const TerrainDesc& t) {
        const auto file = texturePacks::parseFileName(bfs::path(t.texturePath).filename().string());
        return file && file->kind == texturePacks::FileKind::Atlas && file->landscape == 0u;
    });
    BOOST_TEST(terrain.entries.size() == static_cast<size_t>(numGreenTerrains));
    for(const av::PackEntry& entry : terrain.entries)
    {
        BOOST_TEST_REQUIRE(entry.images.size() == 1u);
        BOOST_TEST(entry.isInPack());
        BOOST_TEST(entry.images[0].part.has_value());
    }
    findSection(green, av::PackSectionKind::EdgesAndRoads);

    // An archive of objects: each tree with its frames and shadows, the others the pack has one by one
    const auto objects = av::listContents(findPack("objects"), world, pictures);
    const av::PackSection& trees = findSection(objects, av::PackSectionKind::Trees);
    BOOST_TEST_REQUIRE(trees.entries.size() > 1u);
    BOOST_TEST(trees.entries[0].name == "Tree 1");
    BOOST_TEST_REQUIRE(trees.entries[0].images.size() == 2 * TREE_FRAMES);
    BOOST_TEST(trees.entries[0].images[0].inPack.has_value());
    BOOST_TEST(!trees.entries[0].images[1].inPack.has_value());
    BOOST_TEST(trees.entries[0].images[TREE_FRAMES].inPack.has_value());
    BOOST_TEST(!trees.entries[1].isInPack());
    const av::PackSection& granite = findSection(objects, av::PackSectionKind::Granite);
    BOOST_TEST(std::none_of(granite.entries.begin(), granite.entries.end(),
                            [](const av::PackEntry& entry) { return entry.isInPack(); }));
    const av::PackSection& others = findSection(objects, av::PackSectionKind::OtherObjects);
    BOOST_TEST_REQUIRE(others.entries.size() == 1u);
    BOOST_TEST(others.entries[0].name == "Object 700");
    BOOST_TEST(others.entries[0].images[0].original.second == OTHER_OBJECT);
}

BOOST_AUTO_TEST_CASE(WaterAndLavaAreDiamondsTheOtherTexturesOfTheTerrainRectangles)
{
    WorldDescription world;
    BOOST_TEST_REQUIRE(GameDataLoader(world).load());
    av::Pictures pictures;
    const auto green = av::listContents(findPack("green_by_someone"), world, pictures);
    const av::PackSection& terrain = findSection(green, av::PackSectionKind::Terrain);
    const auto isDiamond = [&terrain](const std::string& name) {
        const auto it = std::find_if(terrain.entries.begin(), terrain.entries.end(),
                                     [&name](const av::PackEntry& entry) { return entry.name == name; });
        BOOST_TEST_REQUIRE((it != terrain.entries.end()));
        return it->images.front().isDiamond;
    };
    BOOST_TEST(isDiamond("gl_water"));
    BOOST_TEST(isDiamond("gl_lava"));
    BOOST_TEST(isDiamond("gl_lava2"));
    BOOST_TEST(!isDiamond("gl_meadow1"));
    BOOST_TEST(!isDiamond("gl_mountain1"));
    // Edges and roads are no diamonds, the terrain of the preview is the same
    const av::PackSection& edges = findSection(green, av::PackSectionKind::EdgesAndRoads);
    BOOST_TEST(std::none_of(edges.entries.begin(), edges.entries.end(),
                            [](const av::PackEntry& entry) { return entry.images.front().isDiamond; }));
    const auto listed = av::listTerrain(findPack("green_by_someone"), world, 0);
    BOOST_TEST_REQUIRE(listed.size() == terrain.entries.size());
    for(unsigned i = 0; i < listed.size(); ++i)
    {
        BOOST_TEST(listed[i].name == terrain.entries[i].name);
        BOOST_TEST(listed[i].images.front().isDiamond == terrain.entries[i].images.front().isDiamond);
    }
}

BOOST_AUTO_TEST_CASE(PackSaysWhatItIsOrIsUnknown)
{
    const av::PackInfo described = av::readInfo(findPack("described"));
    BOOST_TEST(described.author == "Alice");
    BOOST_TEST(described.license == "CC-BY 4.0");
    BOOST_TEST(described.origin == "example.org");
    const av::PackInfo named = av::readInfo(findPack("green_by_someone"));
    BOOST_TEST(named.origin == "someone");
    BOOST_TEST(named.author.empty());
    BOOST_TEST(named.license.empty());
}

BOOST_AUTO_TEST_CASE(PageListsThePacksAndMarksWhatAPackDoesNotHave)
{
    dskTexturePackViewer page;
    Window& base = page;
    const auto choices = base.getCtrls<ctrlComboBox>();
    BOOST_TEST_REQUIRE(choices.size() == 2u);
    ctrlComboBox& packChoice = *choices[0];
    const ctrlComboBox& sectionChoice = *choices[1];
    BOOST_TEST(getItems(packChoice) == (std::vector<std::string>{"described", "green_by_someone", "objects"}),
               boost::test_tools::per_element());
    // The first pack shows its landscape, first as an overview
    BOOST_TEST(sectionChoice.getText(0) == "Winter world: overview");
    BOOST_TEST(sectionChoice.getText(1) == "Winter world: terrain");

    base.msgComboSelectItem(packChoice.getID(), 2);
    const auto sections = getItems(sectionChoice);
    const auto treesIt = std::find(sections.begin(), sections.end(), "Greenland: trees");
    BOOST_TEST_REQUIRE((treesIt != sections.end()));
    base.msgComboSelectItem(sectionChoice.getID(), static_cast<unsigned>(treesIt - sections.begin()));
    auto& table = *base.getCtrls<ctrlTable>().front();
    BOOST_TEST_REQUIRE(table.getNumRows() > 1u);
    BOOST_TEST(table.getItemText(0, 0) == "Tree 1");
    BOOST_TEST(table.getItemText(0, 1) == "in pack");
    BOOST_TEST(table.getItemText(1, 1) == "not in pack");

    // The frames of the original, the version and the overview of the original and of the pack
    const auto findVersionField = [&base]() -> const ctrlTextDeepening& {
        const auto frames = base.getCtrls<ctrlTextDeepening>();
        BOOST_TEST_REQUIRE(frames.size() == 4u);
        return *frames[1];
    };
    table.setSelection(0);
    BOOST_TEST(findVersionField().getText().empty());
    table.setSelection(1);
    BOOST_TEST(findVersionField().getText() == "not in pack");
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(OverviewShowsTheTexturesOfTheLandscapeWithTheFolderOfThePack)
{
    dskTexturePackViewer page;
    Window& base = page;
    const auto choices = base.getCtrls<ctrlComboBox>();
    BOOST_TEST_REQUIRE(choices.size() == 2u);
    ctrlComboBox& packChoice = *choices[0];
    const ctrlComboBox& sectionChoice = *choices[1];
    const auto folderText = "Folder: " + (dir / "user" / "textures" / "green_by_someone").string();
    const auto findText = [&base](const std::string& text) -> const ctrlText* {
        for(const ctrlText* ctrl : base.getCtrls<ctrlText>())
        {
            if(ctrl->getText() == text)
                return ctrl;
        }
        return nullptr;
    };
    // The overview lists each texture of the terrain, without the pictures of one: the original files beside the pack
    base.msgComboSelectItem(packChoice.getID(), 1);
    BOOST_TEST(sectionChoice.getText(0) == "Greenland: overview");
    const ctrlText* folder = findText(folderText);
    BOOST_TEST_REQUIRE(folder);
    BOOST_TEST(folder->isVisible());
    const auto frames = base.getCtrls<ctrlTextDeepening>();
    BOOST_TEST_REQUIRE(frames.size() == 4u);
    BOOST_TEST(!frames[0]->isVisible());
    BOOST_TEST(!frames[1]->isVisible());
    BOOST_TEST(frames[2]->isVisible());
    BOOST_TEST(frames[3]->isVisible());
    BOOST_TEST(frames[2]->getPos().x < frames[3]->getPos().x);
    for(const std::string& heading : {"Original", "green_by_someone"})
    {
        const ctrlText* text = findText(heading);
        BOOST_TEST_REQUIRE(text);
        BOOST_TEST(text->isVisible());
    }
    const auto& table = *base.getCtrls<ctrlTable>().front();
    const unsigned numTextures = table.getNumRows();
    BOOST_TEST(numTextures > 1u);

    // The terrain shows the pictures of the same textures
    base.msgComboSelectItem(sectionChoice.getID(), 1);
    BOOST_TEST(sectionChoice.getText(1) == "Greenland: terrain");
    BOOST_TEST(table.getNumRows() == numTextures);
    BOOST_TEST(frames[0]->isVisible());
    BOOST_TEST(!frames[2]->isVisible());
    BOOST_TEST(!frames[3]->isVisible());
    BOOST_TEST(!folder->isVisible());
    logAcc.clearLog();
}

BOOST_AUTO_TEST_CASE(PreviewShowsTheHdGroundForTheNewLookAndElseThePackOrTheOriginal)
{
    if(!hdAssets::isPngSupported())
        return;
    WorldDescription world;
    BOOST_TEST_REQUIRE(GameDataLoader(world).load());
    // A ground package with a texture for a meadow and one for another meadow that cannot be read
    const bfs::path ground = dir / "ground";
    bfs::create_directories(ground);
    uiHelper::writePng(ground / "meadow.png", libsiedler2::PixelBufferBGRA(8, 8, libsiedler2::ColorBGRA(0xFF40A040)));
    boost::nowide::ofstream((ground / "hd.json").string()) << R"({"version": 1, "id": "ground", "eintraege": [],
        "boden": [{"terrain": "gl_meadow1", "datei": "meadow.png"},
                  {"terrain": "gl_meadow2", "datei": "missing.png"}]})";
    av::SetPreview preview("");

    // The new look in greenland, the original files in the wasteland, a pack in winter
    preview.showLandscapes(world, {{"", texturePacks::ORIGINAL_NAME, "green_by_someone"}}, ground.string());
    BOOST_TEST(preview.getNumTextures(0) == av::listTerrain(texturePacks::Pack{}, world, 0).size());
    // The HD textures are read in the background, the preview has them when they are read
    preview.finishLoading();
    BOOST_TEST(preview.getNumHdTextures(0) == 1u);
    BOOST_TEST(preview.getNumHdTextures(1) == 0u);
    BOOST_TEST(preview.getNumHdTextures(2) == 0u);
    // The ground of greenland in the pack or the original files, the new look without a ground package
    preview.showLandscapes(world, {{"green_by_someone", "", ""}}, ground.string());
    BOOST_TEST(preview.getNumHdTextures(0) == 0u);
    preview.showLandscapes(world, {{"", "", ""}}, "");
    BOOST_TEST(preview.getNumHdTextures(0) == 0u);

    // Read before the page is made (the menu before it): the next preview shows the same
    av::SetPreview::prefetchGround(ground.string());
    av::SetPreview next("");
    next.showLandscapes(world, {{"", "", ""}}, ground.string());
    next.finishLoading();
    BOOST_TEST(next.getNumHdTextures(0) == 1u);
    logAcc.clearLog();
}

BOOST_AUTO_TEST_SUITE_END()
