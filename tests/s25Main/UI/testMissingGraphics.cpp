// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PointOutput.h"
#include "Settings.h"
#include "WindowManager.h"
#include "controls/ctrlMultiline.h"
#include "controls/ctrlScrollBar.h"
#include "controls/ctrlTextButton.h"
#include "controls/ctrlTimer.h"
#include "desktops/dskMainMenu.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/GraphicsModSwitches.h"
#include "graphicsMod/NewLook.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/StartOptions.h"
#include "graphicsMod/WorldLook.h"
#include "graphicsMod/core/DevConfig.h"
#include "graphicsMod/ui/UiMissingGraphics.h"
#include "hd/HdAssets.h"
#include "hd/HdPackages.h"
#include "ingameWindows/IngameWindow.h"
#include "uiHelper/uiHelpers.hpp"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/algorithm/string/predicate.hpp>
#include <boost/filesystem/operations.hpp>
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <memory>
#include <optional>
#include <string>

namespace bfs = boost::filesystem;
namespace notice = graphicsMod::uiMissingGraphics;

namespace {
constexpr const char* TEXTURE_PACK = R"({"version": 1, "id": "oshd", "eintraege": []})";
constexpr const char* CRAFTED_PACK = R"({"version": 1, "id": "eigenbau", "ebene": "eigenbau", "eintraege": []})";

/// Start of the game with a folder for the graphics as the starters of the release give it
struct StartFixture : uiHelper::Fixture
{
    rttr::test::TmpFolder dir;
    rttr::test::LogAccessor logAcc;
    const bfs::path hdFolder = dir / "hd";
    const SubmitDebugData submitDebugData = SETTINGS.global.submitDebugData;
    GraphicsModSettings settings;

    StartFixture() { SETTINGS.global.submitDebugData = SubmitDebugData::AlwaysAsk; }
    ~StartFixture()
    {
        SETTINGS.global.submitDebugData = submitDebugData;
        graphicsMod::devConfig::setReproducible(false);
        notice::setFolder("");
        hdAssets::unload();
        graphicsMod::worldLook::setNeeded(nullptr);
        graphicsMod::switches::applyAtStart(GraphicsModSettings());
        graphicsMod::newLook::setGraphicsOn(true);
        logAcc.clearLog();
    }

    void addPackage(const std::string& name, const std::string& description) const
    {
        writePackage(hdFolder / name, description);
    }
    static void writePackage(const bfs::path& folder, const std::string& description)
    {
        bfs::create_directories(folder);
        boost::nowide::ofstream((folder / "hd.json").string()) << description;
    }

    void start(const std::optional<std::string>& hd)
    {
        graphicsMod::startOptions::Options options;
        options.hd = hd;
        options.lookNeedsHd = true;
        BOOST_TEST_REQUIRE(graphicsMod::startOptions::apply(options, settings));
    }
    void startWithFolder() { start(hdFolder.string()); }

    /// The main menu after its timer (if it has one) ran out
    static void openMainMenu()
    {
        WINDOWMANAGER.switchTo(std::make_unique<dskMainMenu>());
        WINDOWMANAGER.draw();
        runTimer(*WINDOWMANAGER.getCurrentDesktop());
    }
    /// The same without drawing, which needs more of OpenGL with a loaded set than the dummy renderer has
    static bool hasNoticeWithLoadedSet()
    {
        dskMainMenu menu;
        runTimer(menu);
        return getMsgbox() != nullptr;
    }
    /// All running timers of the window and its controls run out
    static void runTimer(Window& window)
    {
        for(const ctrlTimer* timer : window.getCtrls<ctrlTimer>())
        {
            if(timer->isRunning())
                window.msgTimer(timer->getID());
        }
        for(Window* ctrl : window.getCtrls<Window>())
            runTimer(*ctrl);
    }
    static IngameWindow* getMsgbox() { return WINDOWMANAGER.getTopMostWindow(); }
    /// The text, a path broken into several lines in one piece
    static std::string getText(const IngameWindow& msgbox)
    {
        const ctrlMultiline& text = *msgbox.getCtrls<ctrlMultiline>().at(0);
        std::string result;
        for(unsigned i = 0; i < text.getNumLines(); i++)
            result += text.getLine(i);
        return result;
    }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(MissingGraphics, StartFixture)

BOOST_AUTO_TEST_CASE(MissingOrEmptyFolderIsNamedOnce)
{
    for(const bool isThere : {false, true})
    {
        BOOST_TEST_CONTEXT("folder is there: " << isThere)
        {
            if(isThere)
                bfs::create_directories(hdFolder);
            startWithFolder();
            openMainMenu();
            const IngameWindow* msgbox = getMsgbox();
            BOOST_TEST_REQUIRE(msgbox);
            BOOST_TEST(boost::algorithm::contains(getText(*msgbox), "were not found"));
            BOOST_TEST(boost::algorithm::contains(getText(*msgbox), "folder:" + hdFolder.string() + "Please"));
            // Not again on the way back to the main menu
            openMainMenu();
            BOOST_TEST(!getMsgbox());
        }
    }
}

BOOST_AUTO_TEST_CASE(RelativeFolderIsShownAsAbsolutePath)
{
    start("missingGraphicsTest/../missingGraphicsFolder");
    openMainMenu();
    const IngameWindow* msgbox = getMsgbox();
    BOOST_TEST_REQUIRE(msgbox);
    BOOST_TEST(boost::algorithm::contains(
      getText(*msgbox), "folder:" + (bfs::current_path() / "missingGraphicsFolder").string() + "Please"));
}

BOOST_AUTO_TEST_CASE(FolderWithoutUsableSetIsIncomplete)
{
    const auto checkIncomplete = [this] {
        startWithFolder();
        openMainMenu();
        const IngameWindow* msgbox = getMsgbox();
        BOOST_TEST_REQUIRE(msgbox);
        BOOST_TEST(boost::algorithm::contains(getText(*msgbox), "missing or incomplete"));
    };
    addPackage("eigenbau", CRAFTED_PACK);
    checkIncomplete();
    addPackage("oshd", "{");
    checkIncomplete();
}

BOOST_AUTO_TEST_CASE(NoNoticeWithALoadedSet)
{
    addPackage("oshd", TEXTURE_PACK);
    startWithFolder();
    BOOST_TEST_REQUIRE(hdAssets::isLoaded());
    BOOST_TEST(!hasNoticeWithLoadedSet());
    // The player switched the new look off
    settings.set(graphicsMod::reg::Key::new_look, 0);
    startWithFolder();
    BOOST_TEST_REQUIRE(!hdAssets::isShown());
    BOOST_TEST(!hasNoticeWithLoadedSet());
}

BOOST_AUTO_TEST_CASE(NoNoticeWithoutTheGraphicsModOrInCaptures)
{
    start(std::nullopt);
    openMainMenu();
    BOOST_TEST(!getMsgbox());
    // Captures
    startWithFolder();
    graphicsMod::devConfig::setReproducible(true);
    openMainMenu();
    BOOST_TEST(!getMsgbox());
}

BOOST_AUTO_TEST_CASE(FolderOfTheSettingsIsNamed)
{
    settings.hdPackage = hdFolder.string();
    start(std::nullopt);
    openMainMenu();
    const IngameWindow* msgbox = getMsgbox();
    BOOST_TEST_REQUIRE(msgbox);
    BOOST_TEST(boost::algorithm::contains(getText(*msgbox), hdFolder.string()));
}

// The starters name their folder always, also without a set in it
BOOST_AUTO_TEST_CASE(FolderOfTheSettingsFollowsThatOfTheStarter)
{
    const bfs::path otherFolder = dir / "other";
    settings.hdPackage = otherFolder.string();
    // Nothing in both: the notice names the folder of the starter
    startWithFolder();
    BOOST_TEST_REQUIRE(!hdAssets::isLoaded());
    openMainMenu();
    const IngameWindow* msgbox = getMsgbox();
    BOOST_TEST_REQUIRE(msgbox);
    BOOST_TEST(boost::algorithm::contains(getText(*msgbox), "folder:" + hdFolder.string() + "Please"));
    WINDOWMANAGER.closeNow(getMsgbox());
    // The crafted package alone is no set
    addPackage("eigenbau", CRAFTED_PACK);
    writePackage(otherFolder, TEXTURE_PACK);
    startWithFolder();
    BOOST_TEST_REQUIRE(hdAssets::isLoaded());
    BOOST_TEST(hdAssets::getFolder() == otherFolder.string());
    BOOST_TEST(!hasNoticeWithLoadedSet());
    // A set in the folder of the starter comes first
    addPackage("oshd", TEXTURE_PACK);
    startWithFolder();
    BOOST_TEST(hdAssets::getFolder() == hdFolder.string());
}

// --hd alone, the way of the developers: an error instead of other graphics
BOOST_AUTO_TEST_CASE(ExplicitFolderIsRequired)
{
    settings.hdPackage = (dir / "other").string();
    writePackage(settings.hdPackage, TEXTURE_PACK);
    graphicsMod::startOptions::Options options;
    options.hd = hdFolder.string();
    BOOST_TEST(!graphicsMod::startOptions::apply(options, settings));
    BOOST_TEST(!hdAssets::isLoaded());
}

BOOST_AUTO_TEST_CASE(QuestionOfRttRFollowsTheNotice)
{
    SETTINGS.global.submitDebugData = SubmitDebugData::AskAtStart;
    startWithFolder();
    openMainMenu();
    IngameWindow* msgbox = getMsgbox();
    BOOST_TEST_REQUIRE(msgbox);
    BOOST_TEST(boost::algorithm::contains(getText(*msgbox), hdFolder.string()));
    runTimer(*WINDOWMANAGER.getCurrentDesktop());
    BOOST_TEST(getMsgbox() == msgbox);
    Window& noticeWindow = *msgbox;
    noticeWindow.msgButtonClick(msgbox->getCtrls<ctrlTextButton>().at(0)->getID());
    WINDOWMANAGER.draw();
    BOOST_TEST(!getMsgbox());
    runTimer(*WINDOWMANAGER.getCurrentDesktop());
    msgbox = getMsgbox();
    BOOST_TEST_REQUIRE(msgbox);
    BOOST_TEST(boost::algorithm::contains(getText(*msgbox), "debug data"));
}

// A long path is broken after the separators and can be read without scrolling
BOOST_AUTO_TEST_CASE(LongPathFitsTheSmallestScreen)
{
    const std::string folderName(38, 'W');
    std::string path;
    for(unsigned i = 0; i < 6; i++)
        path += "/" + folderName;
    start(path);
    openMainMenu();
    const IngameWindow* msgbox = getMsgbox();
    BOOST_TEST_REQUIRE(msgbox);
    BOOST_TEST(boost::algorithm::contains(getText(*msgbox), path));
    const ctrlMultiline& text = *msgbox->getCtrls<ctrlMultiline>().at(0);
    unsigned numPathLines = 0;
    for(unsigned i = 0; i < text.getNumLines(); i++)
    {
        const std::string& line = text.getLine(i);
        if(!boost::algorithm::contains(line, folderName))
            continue;
        ++numPathLines;
        // Only whole names
        BOOST_TEST((line.back() == '/' || boost::algorithm::contains(path + "|", line + "|")));
    }
    BOOST_TEST(numPathLines > 1u);
    // No line needs the scroll bar
    const auto* scrollBar = text.getCtrl<ctrlScrollBar>(0);
    BOOST_TEST_REQUIRE(scrollBar);
    BOOST_TEST(!scrollBar->isVisible());
    const DrawPoint textEnd = text.getPos() + DrawPoint(text.getSize());
    BOOST_TEST(textEnd.x <= static_cast<int>(msgbox->getSize().x));
    BOOST_TEST(textEnd.y <= msgbox->getCtrls<ctrlTextButton>().at(0)->getPos().y);
    // In the middle with its final height
    const Extent screenSize = VIDEODRIVER.getRenderSize();
    BOOST_TEST_REQUIRE(screenSize == Extent(800, 600));
    BOOST_TEST(msgbox->getSize().x <= screenSize.x);
    BOOST_TEST(msgbox->getSize().y <= screenSize.y);
    BOOST_TEST(msgbox->getPos() == DrawPoint(screenSize - msgbox->getSize()) / 2);
}

BOOST_AUTO_TEST_SUITE_END()
