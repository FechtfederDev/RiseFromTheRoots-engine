// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Game.h"
#include "GlobalGameSettings.h"
#include "PlayerInfo.h"
#include "RttrConfig.h"
#include "controls/ctrlText.h"
#include "desktops/dskGameLoader.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/ui/UiLoadingScreen.h"
#include "graphicsMod/ui/UiMenuTree.h"
#include "graphicsMod/ui/UiTheme.h"
#include "hd/HdAssets.h"
#include "hd/HdPng.h"
#include "ogl/glArchivItem_Bitmap_Raw.h"
#include "resources/ResourceId.h"
#include "uiHelper/pngFiles.hpp"
#include "uiHelper/uiHelpers.hpp"
#include "libsiedler2/Archiv.h"
#include "libsiedler2/PixelBufferBGRA.h"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/filesystem/operations.hpp>
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <memory>
#include <string>
#include <vector>

namespace bfs = boost::filesystem;
namespace reg = graphicsMod::reg;
namespace screen = graphicsMod::uiLoadingScreen;
using libsiedler2::ColorBGRA;
using libsiedler2::PixelBufferBGRA;

namespace {
/// A tree of the main menu without pictures: enough for the tree to be shown
constexpr const char* TREE = "rttr-menu-tree 2\n"
                             "canvas 3840 2160\n"
                             "buttons 690 1744 720 77 108\n"
                             "icon 40 22\n"
                             "subtitle 436 568 42\n"
                             "chronicle 2050 640 3610 1740\n"
                             "wave 13\n"
                             "sap 16 650 190\n"
                             "height 1080\n"
                             "image tree tree-1080.png 0 0 900 1080\n";
/// Texts of the loading screen of RttR: the name of the map, then one line for each step
constexpr unsigned ID_MAP_TITLE = 10;
constexpr unsigned ID_FIRST_LINE = 11;
/// Lines shown when the world is put together
constexpr unsigned NUM_LINES_LOADED = 4;
constexpr const char* DURATIONS_FILE = "LoadingTimes.txt";

/// A picture of a loading screen in its archive, 4 x 3 pixels
struct Picture
{
    libsiedler2::Archiv archive;
    Picture()
    {
        auto bmp = std::make_unique<glArchivItem_Bitmap_Raw>();
        BOOST_TEST_REQUIRE(bmp->create(PixelBufferBGRA(4, 3, ColorBGRA(0xFF102030))) == 0);
        archive.alloc(1);
        archive.set(0, std::move(bmp));
    }
    const glArchivItem_Bitmap& get() const { return dynamic_cast<const glArchivItem_Bitmap&>(*archive[0]); }
};

/// The new interface with the tree of the main menu, an HD package with the picture "loadpic" in the area of the
/// interface and the folders of the program and the user in a temporary folder; all back after the test
struct LoadingScreenFixture : uiHelper::Fixture
{
    rttr::test::TmpFolder dir;
    rttr::test::LogAccessor logAcc;
    const bfs::path oldRttr = RTTRCONFIG.expandPath("<RTTR_RTTR>");
    const bfs::path oldUser = RTTRCONFIG.expandPath("<RTTR_USERDATA>");
    Picture picture, otherPicture;

    LoadingScreenFixture()
    {
        RTTRCONFIG.overridePathMapping("RTTR", dir.get() / "rttr");
        RTTRCONFIG.overridePathMapping("USERDATA", dir.get() / "user");
        bfs::create_directories(dir.get() / "rttr/menutree");
        bfs::create_directories(dir.get() / "user");
        bfs::create_directories(dir.get() / "hd");
        boost::nowide::ofstream((dir.get() / "rttr/menutree/menutree.txt").string()) << TREE;
        graphicsMod::uiTheme::setShown(true);
        reg::set(reg::Key::ui_theme, 1);
        reg::set(reg::Key::ui_menu_tree, 1);
        reg::set(reg::Key::ui_menu_chronicle, 0);
        graphicsMod::uiMenuTree::reload();
        if(hdAssets::isPngSupported())
        {
            // 4 x 3 picture, factor 2
            uiHelper::writePng(dir.get() / "hd/img.png", PixelBufferBGRA(8, 6, ColorBGRA(0xFF808080)));
            boost::nowide::ofstream((dir.get() / "hd/hd.json").string())
              << "{\"version\": 1, \"name\": \"test\", \"eintraege\": [{\"archiv\": \"loadpic\", \"index\": 0, "
                 "\"faktor\": 2, \"nx\": 0, \"ny\": 0, \"groesse\": [4, 3], \"ebenen\": {\"bild\": \"img.png\"}, "
                 "\"bereich\": \"ui\"}]}";
            BOOST_TEST_REQUIRE(hdAssets::load((dir.get() / "hd").string()));
            hdAssets::onArchiveLoaded(ResourceId("loadpic"), picture.archive);
            hdAssets::onArchiveLoaded(ResourceId("otherpic"), otherPicture.archive);
        }
        logAcc.clearLog();
    }
    ~LoadingScreenFixture()
    {
        hdAssets::unload();
        hdAssets::setShown(true);
        RTTRCONFIG.overridePathMapping("USERDATA", oldUser);
        RTTRCONFIG.overridePathMapping("RTTR", oldRttr);
        graphicsMod::uiMenuTree::reload();
        for(const reg::Key key :
            {reg::Key::ui_loading_screen, reg::Key::ui_menu_chronicle, reg::Key::ui_menu_tree, reg::Key::ui_theme})
            reg::set(key, reg::entry(key).defaultValue);
    }

    static std::unique_ptr<dskGameLoader> makeLoader()
    {
        return std::make_unique<dskGameLoader>(
          std::make_shared<Game>(GlobalGameSettings(), 0u, std::vector<PlayerInfo>(1)));
    }
    /// The loading screen of RttR shows the lines of the first steps
    static void showLines(dskGameLoader& loader, const unsigned numLines)
    {
        for(unsigned i = 0; i < NUM_LINES_LOADED + 1; ++i)
            loader.getCtrl<ctrlText>(ID_FIRST_LINE + i)->setText(i < numLines ? "step" : "");
    }
    static bool areTextsOfRttrShown(const dskGameLoader& loader)
    {
        return loader.getCtrl<ctrlText>(ID_MAP_TITLE)->isVisible()
               && loader.getCtrl<ctrlText>(ID_FIRST_LINE)->isVisible();
    }
    /// The loading screen logged the durations of a loading since the last call: nothing else writes to the log here
    bool hasLoggedDurations() { return !logAcc.getLog().empty(); }
    bool hasDurationsFile() const { return bfs::exists(dir.get() / "user" / DURATIONS_FILE); }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(UiLoadingScreenFallbackSuite, LoadingScreenFixture)

BOOST_AUTO_TEST_CASE(TheNewScreenNeedsTheTreeAndThePictureInHd)
{
    if(!hdAssets::isPngSupported())
        return;
    BOOST_TEST(screen::isShown(picture.get()));
    // A picture the HD package does not have
    BOOST_TEST(!screen::isShown(otherPicture.get()));

    reg::set(reg::Key::ui_loading_screen, 0);
    BOOST_TEST(!screen::isShown(picture.get()));
    reg::set(reg::Key::ui_loading_screen, 1);

    // The original look by the main switch of the new look
    graphicsMod::uiTheme::setShown(false);
    BOOST_TEST(!screen::isShown(picture.get()));
    graphicsMod::uiTheme::setShown(true);

    // Without the tree of the main menu
    reg::set(reg::Key::ui_menu_tree, 0);
    BOOST_TEST(!screen::isShown(picture.get()));
    reg::set(reg::Key::ui_menu_tree, 1);

    // HD graphics switched off and without an HD package
    hdAssets::setShown(false);
    BOOST_TEST(!screen::isShown(picture.get()));
    hdAssets::setShown(true);
    BOOST_TEST(screen::isShown(picture.get()));
    hdAssets::unload();
    BOOST_TEST(!screen::isShown(picture.get()));
}

BOOST_AUTO_TEST_CASE(TheChoiceOfTheBeginningHoldsWhileTheSwitchStaysOn)
{
    if(!hdAssets::isPngSupported())
        return;
    const auto loader = makeLoader();
    BOOST_TEST(screen::follow(*loader, picture.get()));
    BOOST_TEST(!areTextsOfRttrShown(*loader));
    // The world of the game holds the HD graphics back while it is put together: the screen stays
    showLines(*loader, 2);
    hdAssets::setShown(false);
    showLines(*loader, 3);
    BOOST_TEST(screen::follow(*loader, picture.get()));
    hdAssets::setShown(true);
    // Switched off, the screen of RttR comes back at once
    reg::set(reg::Key::ui_loading_screen, 0);
    BOOST_TEST(!screen::follow(*loader, picture.get()));
    BOOST_TEST(areTextsOfRttrShown(*loader));
}

BOOST_AUTO_TEST_CASE(APictureWithoutHdKeepsTheScreenOfRttrAndNoFile)
{
    if(!hdAssets::isPngSupported())
        return;
    const auto loader = makeLoader();
    BOOST_TEST(!screen::follow(*loader, otherPicture.get()));
    BOOST_TEST(areTextsOfRttrShown(*loader));
    for(unsigned numLines = 1; numLines <= NUM_LINES_LOADED; ++numLines)
    {
        showLines(*loader, numLines);
        BOOST_TEST(!screen::follow(*loader, otherPicture.get()));
    }
    // The durations are logged but not kept
    BOOST_TEST(hasLoggedDurations());
    BOOST_TEST(!hasDurationsFile());
}

BOOST_AUTO_TEST_CASE(EachLoadingKeepsItsDurationsAndANewOneBeginsAgain)
{
    if(!hdAssets::isPngSupported())
        return;
    const auto loader = makeLoader();
    for(unsigned numLines = 0; numLines <= NUM_LINES_LOADED; ++numLines)
    {
        showLines(*loader, numLines);
        BOOST_TEST(screen::follow(*loader, picture.get()));
    }
    BOOST_TEST(hasLoggedDurations());
    BOOST_TEST(hasDurationsFile());
    // Once loaded, drawing it again logs nothing more
    BOOST_TEST(screen::follow(*loader, picture.get()));
    BOOST_TEST(!hasLoggedDurations());

    // Fewer lines on the same desktop are another loading, followed from its beginning
    bfs::remove(dir.get() / "user" / DURATIONS_FILE);
    for(unsigned numLines = 0; numLines <= NUM_LINES_LOADED; ++numLines)
    {
        showLines(*loader, numLines);
        BOOST_TEST(screen::follow(*loader, picture.get()));
    }
    BOOST_TEST(hasLoggedDurations());
    BOOST_TEST(hasDurationsFile());
}

BOOST_AUTO_TEST_CASE(ABrokenFileOfDurationsIsReplacedByTheNextLoading)
{
    if(!hdAssets::isPngSupported())
        return;
    const bfs::path file = dir.get() / "user" / DURATIONS_FILE;
    boost::nowide::ofstream(file.string()) << "rttr-loading-times 2\narchives x\n";
    const auto loader = makeLoader();
    for(unsigned numLines = 0; numLines <= NUM_LINES_LOADED; ++numLines)
    {
        showLines(*loader, numLines);
        BOOST_TEST(screen::follow(*loader, picture.get()));
    }
    boost::nowide::ifstream in(file.string());
    BOOST_TEST(graphicsMod::loadProgress::read(in).has_value());
}

BOOST_AUTO_TEST_SUITE_END()
