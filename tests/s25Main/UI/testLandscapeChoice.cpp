// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Loader.h"
#include "RttrConfig.h"
#include "Settings.h"
#include "controls/ctrlComboBox.h"
#include "controls/ctrlText.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/LandscapeChoice.h"
#include "graphicsMod/NewLook.h"
#include "graphicsMod/WorldLook.h"
#include "hd/HdAssets.h"
#include "hd/HdPackages.h"
#include "ingameWindows/iwGraphicsMod.h"
#include "ogl/glArchivItem_Bitmap_Raw.h"
#include "resources/ResourceId.h"
#include "texturePacks/TexturePacks.h"
#include "uiHelper/uiHelpers.hpp"
#include "libsiedler2/Archiv.h"
#include "libsiedler2/ArchivItem_Palette.h"
#include "libsiedler2/PixelBufferBGRA.h"
#include "libsiedler2/PixelBufferPaletted.h"
#include "libsiedler2/libsiedler2.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/filesystem/operations.hpp>
#include <boost/nowide/fstream.hpp>
#include <boost/test/data/test_case.hpp>
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <memory>
#include <string>
#include <vector>

namespace bfs = boost::filesystem;
namespace choice = graphicsMod::landscapeChoice;
namespace newLook = graphicsMod::newLook;

namespace {
constexpr unsigned ATLAS_SIZE = 256;

std::unique_ptr<glArchivItem_Bitmap_Raw> makeImage()
{
    auto palette = std::make_unique<libsiedler2::ArchivItem_Palette>();
    libsiedler2::PixelBufferPaletted buffer(ATLAS_SIZE, ATLAS_SIZE, 1);
    auto image = std::make_unique<glArchivItem_Bitmap_Raw>();
    BOOST_TEST_REQUIRE(image->create(buffer, palette.get()) == 0);
    image->setPalette(std::move(palette));
    return image;
}

struct LandscapeFixture : uiHelper::Fixture
{
    rttr::test::TmpFolder dir;
    rttr::test::LogAccessor logAcc;
    const bfs::path oldUser = RTTRCONFIG.expandPath("<RTTR_USERDATA>");
    const bfs::path oldGame = RTTRCONFIG.expandPath("<RTTR_GAME>");
    const std::unique_ptr<glArchivItem_Bitmap_Raw> original = makeImage();
    GraphicsModSettings settings;

    LandscapeFixture()
    {
        RTTRCONFIG.overridePathMapping("USERDATA", dir / "user");
        RTTRCONFIG.overridePathMapping("GAME", dir / "game");
        addPack("good");
        addPack("zweite");
        bfs::create_directories(dir / "user/textures/damaged");
        writeFile(dir / "user/textures/damaged/TEX5.LBM", "not an image");
        bfs::create_directories(dir / "user/textures/hdpack");
        writeFile(dir / "user/textures/hdpack/hd.json", "{}");

        const bfs::path hdDir = dir / "hd";
        bfs::create_directories(hdDir / "ground");
        writeFile(hdDir / "ground/hd.json", "{\"version\": 1, \"id\": \"ground\", \"eintraege\": [], "
                                            "\"boden\": [{\"terrain\": \"gl_meadow1\", \"datei\": \"ground.png\"}]}");
        BOOST_TEST_REQUIRE(hdAssets::loadPackages(hdDir.string(), "", ""));
        hdAssets::setShown(true);
        choice::findPacks();
        choice::sync(settings);
    }
    ~LandscapeFixture()
    {
        settings = GraphicsModSettings();
        hdAssets::setShown(true);
        choice::select(choice::Entry{}, settings);
        choice::sync(settings);
        hdAssets::unload();
        RTTRCONFIG.overridePathMapping("USERDATA", oldUser);
        RTTRCONFIG.overridePathMapping("GAME", oldGame);
        choice::findPacks();
    }

    static void writeFile(const bfs::path& file, const std::string& text)
    {
        boost::nowide::ofstream stream(file, std::ios::binary);
        stream << text;
    }
    void addPack(const std::string& name) const
    {
        const bfs::path packDir = dir / "user/textures" / name;
        bfs::create_directories(packDir);
        libsiedler2::Archiv archive;
        archive.push(makeImage());
        BOOST_TEST_REQUIRE(libsiedler2::write(packDir / "TEX5.LBM", archive) == 0);
    }
    static choice::Entry findEntry(const std::string& name)
    {
        const auto entries = choice::getEntries();
        const auto it = std::find_if(entries.begin(), entries.end(), [&name](const choice::Entry& entry) {
            return entry.packName == name || (entry.groundPackage && entry.groundPackage->id == name);
        });
        BOOST_TEST_REQUIRE((it != entries.end()));
        return *it;
    }
    bool isPackAtlasShown() const { return &texturePacks::getAtlas(ResourceId("tex5"), *original) != original.get(); }
    unsigned getCurrent() const { return choice::getCurrent(choice::getEntries(), settings); }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(LandscapeChoice, LandscapeFixture)

BOOST_AUTO_TEST_CASE(EntriesAreOriginalThenGroundThenClassicPacks)
{
    const auto entries = choice::getEntries();
    BOOST_TEST_REQUIRE(entries.size() == 5u);
    BOOST_TEST(entries[0].isOriginal());
    BOOST_TEST_REQUIRE(entries[1].groundPackage);
    BOOST_TEST(entries[1].groundPackage->id == "ground");
    // The folder with the description of an HD package is not listed
    BOOST_TEST(entries[2].packName == "damaged");
    BOOST_TEST(entries[3].packName == "good");
    BOOST_TEST(entries[4].packName == "zweite");
    BOOST_TEST(getCurrent() == 0u);
}

BOOST_AUTO_TEST_CASE(PackHoldsTheHdGroundBackAndTheTerrainIsMadeAgainOnce)
{
    BOOST_TEST_REQUIRE(choice::select(findEntry("ground"), settings));
    BOOST_TEST(settings.hdGroundPackageId == "ground");
    BOOST_TEST(hdAssets::getGroundPackage());
    BOOST_TEST(getCurrent() == 1u);
    BOOST_TEST(!choice::sync(settings));

    BOOST_TEST_REQUIRE(choice::select(findEntry("good"), settings));
    BOOST_TEST(settings.texturePack == "good");
    BOOST_TEST(getCurrent() == 3u);
    BOOST_TEST(choice::sync(settings));
    BOOST_TEST(!choice::sync(settings));
    BOOST_TEST(isPackAtlasShown());
    BOOST_TEST(!hdAssets::isShown());
    // The choice of the ground stays for the time after the pack
    BOOST_TEST(settings.hdGroundPackageId == "ground");
    BOOST_TEST(hdAssets::getGroundPackage());

    BOOST_TEST_REQUIRE(choice::select(findEntry("zweite"), settings));
    BOOST_TEST(choice::sync(settings));
    BOOST_TEST(texturePacks::getActive()->name == "zweite");

    BOOST_TEST_REQUIRE(choice::select(findEntry("ground"), settings));
    BOOST_TEST(settings.texturePack.empty());
    BOOST_TEST(choice::sync(settings));
    BOOST_TEST(!isPackAtlasShown());
    BOOST_TEST(hdAssets::isShown());
    BOOST_TEST(hdAssets::getGroundPackage());

    BOOST_TEST_REQUIRE(choice::select(choice::Entry{}, settings));
    BOOST_TEST(settings.hdGroundPackageId.empty());
    BOOST_TEST(!hdAssets::getGroundPackage());
    BOOST_TEST(getCurrent() == 0u);
    BOOST_TEST(!choice::sync(settings));
}

BOOST_AUTO_TEST_CASE(SavedPackIsShownAndHoldsTheNewLookBack)
{
    settings.texturePack = "good";
    BOOST_TEST_REQUIRE(hdAssets::selectGroundPackage("ground"));
    BOOST_TEST(choice::sync(settings));
    BOOST_TEST(isPackAtlasShown());
    BOOST_TEST(!hdAssets::isShown());
    BOOST_TEST(!hdAssets::isActive());
    BOOST_TEST(!newLook::isOn());
    BOOST_TEST(hdAssets::getGroundPackage());
}

BOOST_DATA_TEST_CASE(SwitchesOfTheNewLookKeepTheirValuesWhileHeldBack, boost::unit_test::data::make({false, true}),
                     shownBefore)
{
    hdAssets::setShown(shownBefore);
    graphicsMod::worldLook::setShown(shownBefore);
    const GraphicsModSettings settingsBefore = settings;

    BOOST_TEST_REQUIRE(choice::select(findEntry("good"), settings));
    choice::sync(settings);
    BOOST_TEST(!hdAssets::isShown());
    BOOST_TEST(!graphicsMod::worldLook::isShown());

    BOOST_TEST_REQUIRE(choice::select(choice::Entry{}, settings));
    choice::sync(settings);
    BOOST_TEST(hdAssets::isShown() == shownBefore);
    BOOST_TEST(settings.hdGroundPackageId == settingsBefore.hdGroundPackageId);
    graphicsMod::worldLook::setShown(false);
}

BOOST_AUTO_TEST_CASE(AllKeySwitchesBetweenPackAndOriginalWithoutTheNewLook)
{
    BOOST_TEST_REQUIRE(choice::select(findEntry("good"), settings));
    BOOST_TEST(choice::sync(settings));

    BOOST_TEST(!choice::togglePack(settings));
    BOOST_TEST(choice::sync(settings));
    BOOST_TEST(!isPackAtlasShown());
    BOOST_TEST(!choice::sync(settings));
    BOOST_TEST(!hdAssets::isShown());
    // The choice stays
    BOOST_TEST(settings.texturePack == "good");
    BOOST_TEST(getCurrent() == 3u);

    BOOST_TEST(choice::togglePack(settings));
    BOOST_TEST(choice::sync(settings));
    BOOST_TEST(isPackAtlasShown());
    BOOST_TEST(!hdAssets::isShown());
}

BOOST_AUTO_TEST_CASE(MainSwitchOffShowsTheOriginalUntilTheKeyOrTheMenuSaysOtherwise)
{
    settings.set(graphicsMod::reg::Key::new_look, 0);
    settings.texturePack = "good";
    choice::sync(settings);
    BOOST_TEST(!isPackAtlasShown());
    BOOST_TEST(choice::togglePack(settings));
    BOOST_TEST(choice::sync(settings));
    BOOST_TEST(isPackAtlasShown());

    BOOST_TEST_REQUIRE(choice::select(choice::Entry{}, settings));
    choice::sync(settings);
    BOOST_TEST_REQUIRE(choice::select(findEntry("good"), settings));
    choice::sync(settings);
    BOOST_TEST(isPackAtlasShown());
}

BOOST_AUTO_TEST_CASE(LeavingTheGameEndsTheHoldUntilTheNextSync)
{
    settings.texturePack = "good";
    choice::sync(settings);
    BOOST_TEST(!hdAssets::isShown());
    choice::leaveGame();
    BOOST_TEST(hdAssets::isShown());
    choice::sync(settings);
    BOOST_TEST(!hdAssets::isShown());
}

BOOST_AUTO_TEST_CASE(DamagedPackKeepsTheChoiceAndIsReported)
{
    BOOST_TEST_REQUIRE(choice::select(findEntry("ground"), settings));
    BOOST_TEST(!choice::select(findEntry("damaged"), settings));
    BOOST_TEST(choice::getFailedPack() == "damaged");
    BOOST_TEST(settings.texturePack.empty());
    BOOST_TEST(settings.hdGroundPackageId == "ground");
    BOOST_TEST(hdAssets::getGroundPackage());
    BOOST_TEST(getCurrent() == 1u);
    BOOST_TEST(!choice::sync(settings));
    BOOST_TEST(!isPackAtlasShown());

    BOOST_TEST(choice::select(findEntry("good"), settings));
    BOOST_TEST(choice::getFailedPack().empty());
}

BOOST_AUTO_TEST_CASE(SavedDamagedOrMissingPackStaysOriginal)
{
    for(const std::string name : {"damaged", "gone", "hdpack"})
    {
        BOOST_TEST_CONTEXT(name)
        {
            settings.texturePack = name;
            BOOST_TEST(!choice::sync(settings));
            BOOST_TEST(choice::getFailedPack() == name);
            BOOST_TEST(!isPackAtlasShown());
            BOOST_TEST(getCurrent() == 0u);
            // One try, not one per frame
            logAcc.clearLog();
            BOOST_TEST(!choice::sync(settings));
            BOOST_TEST(logAcc.getLog(false).empty());
        }
    }
}

BOOST_AUTO_TEST_CASE(HdPackageChosenWhilePackIsShownBindsToTheOriginalGraphics)
{
    constexpr unsigned mapIndex = 20;
    LOADER.loadDummyMapFiles();
    const glArchivItem_Bitmap* const originalBmp = LOADER.getMapImage(mapIndex);
    BOOST_TEST_REQUIRE(originalBmp);

    const bfs::path packDir = dir / "user/textures/objects";
    bfs::create_directories(packDir);
    libsiedler2::Archiv packArchive;
    packArchive.alloc(mapIndex + 1);
    auto packBmp = std::make_unique<glArchivItem_Bitmap_Raw>();
    libsiedler2::PixelBufferBGRA buffer(originalBmp->getWidth() + 1, originalBmp->getHeight());
    BOOST_TEST_REQUIRE(packBmp->create(buffer) == 0);
    packArchive.set(mapIndex, std::move(packBmp));
    BOOST_TEST_REQUIRE(libsiedler2::write(packDir / "MAP_0_Z.LST", packArchive, LOADER.getPaletteN("pal5")) == 0);
    choice::findPacks();

    // Two packages with one layer for the graphic of the original files
    const std::string entry = "{\"archiv\": \"map_0_z\", \"index\": " + std::to_string(mapIndex)
                              + ", \"faktor\": 2, \"nx\": " + std::to_string(originalBmp->getNx())
                              + ", \"ny\": " + std::to_string(originalBmp->getNy()) + ", \"groesse\": ["
                              + std::to_string(originalBmp->getWidth()) + ", "
                              + std::to_string(originalBmp->getHeight()) + "], \"ebenen\": {\"bild\": \"img.png\"}}";
    const bfs::path hdDir = dir / "hdObjects";
    for(const std::string id : {"first", "second"})
    {
        bfs::create_directories(hdDir / id);
        writeFile(hdDir / id / "img.png", "");
        writeFile(hdDir / id / "hd.json", "{\"version\": 1, \"id\": \"" + id + "\", \"eintraege\": [" + entry + "]}");
    }
    BOOST_TEST_REQUIRE(hdAssets::loadPackages(hdDir.string(), "first"));
    hdAssets::setShown(true);
    BOOST_TEST_REQUIRE(hdAssets::getNumResolved() == 1u);

    BOOST_TEST_REQUIRE(choice::select(findEntry("objects"), settings));
    choice::sync(settings);
    const glArchivItem_Bitmap* const shownBmp = LOADER.getMapImage(mapIndex);
    BOOST_TEST(shownBmp != originalBmp);

    BOOST_TEST_REQUIRE(choice::selectHdPackage("second"));
    BOOST_TEST(hdAssets::getActivePackage()->id == "second");
    // The layer found its graphic, the pack is shown as before, and the main switch waits for the way back
    BOOST_TEST(hdAssets::getNumResolved() == 1u);
    BOOST_TEST(LOADER.getMapImage(mapIndex) == shownBmp);
    BOOST_TEST(!hdAssets::isShown());

    BOOST_TEST_REQUIRE(choice::select(choice::Entry{}, settings));
    choice::sync(settings);
    BOOST_TEST(LOADER.getMapImage(mapIndex) == originalBmp);
    BOOST_TEST(hdAssets::isShown());
}

BOOST_AUTO_TEST_CASE(MenuListsThePacksAndSavesTheChoice)
{
    GraphicsModSettings& saved = SETTINGS.getGraphicsMod();
    const GraphicsModSettings before = saved;
    {
        iwGraphicsMod window;
        const auto lists = window.getCtrls<ctrlComboBox>();
        BOOST_TEST_REQUIRE(lists.size() == 2u);
        const ctrlComboBox& landscape = *lists[1];
        BOOST_TEST_REQUIRE(landscape.getNumItems() == 5u);
        BOOST_TEST(landscape.getText(3) == "good");
        BOOST_TEST(landscape.getSelection().value_or(99u) == 0u);

        const auto hasHint = [&window]() {
            const auto texts = window.getCtrls<ctrlText>();
            return std::any_of(texts.begin(), texts.end(), [](const ctrlText* text) {
                return text->getText() == "Texture pack damaged is damaged";
            });
        };
        BOOST_TEST(!hasHint());
        window.msgComboSelectItem(landscape.getID(), 2);
        BOOST_TEST(hasHint());
        BOOST_TEST(saved.texturePack.empty());
        BOOST_TEST(landscape.getSelection().value_or(99u) == 0u);

        window.msgComboSelectItem(landscape.getID(), 3);
        BOOST_TEST(!hasHint());
        BOOST_TEST(saved.texturePack == "good");
        BOOST_TEST(landscape.getSelection().value_or(99u) == 3u);
    }
    saved = before;
}

BOOST_AUTO_TEST_SUITE_END()
