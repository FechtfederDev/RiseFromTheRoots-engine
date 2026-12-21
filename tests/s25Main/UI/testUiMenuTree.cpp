// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "RttrConfig.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/ui/UiMenuTree.h"
#include "graphicsMod/ui/UiTheme.h"
#include "uiHelper/uiHelpers.hpp"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/filesystem/operations.hpp>
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <string>

namespace bfs = boost::filesystem;
namespace reg = graphicsMod::reg;
namespace tree = graphicsMod::uiMenuTree;
using graphicsMod::uiPainter::RectF;

namespace {
/// Description of a tree on a canvas of 3840 x 2160: the column of buttons, the room of the chronicle and one picture
constexpr const char* DESCRIPTION = "rttr-menu-tree 1\n"
                                    "canvas 3840 2160\n"
                                    "buttons 690 1744 720 77 108\n"
                                    "icon 40 22\n"
                                    "subtitle 436 568 42\n"
                                    "chronicle 2050 640 3610 1740\n"
                                    "height 1080\n"
                                    "image tree tree-1080.png 0 0 900 1080\n";
constexpr float TOLERANCE = 0.01f;

/// The theme shown and chosen, the switch of the tree on and the folder of the pictures in a temporary folder; all
/// back on their defaults after the test
struct MenuTreeFixture : uiHelper::Fixture
{
    rttr::test::TmpFolder dir;
    bfs::path oldRttr;
    rttr::test::LogAccessor logAcc;

    MenuTreeFixture() : oldRttr(RTTRCONFIG.expandPath("<RTTR_RTTR>"))
    {
        graphicsMod::uiTheme::setShown(true);
        set("ui_theme", 1);
        set("ui_menu_tree", 1);
        RTTRCONFIG.overridePathMapping("RTTR", dir);
        bfs::create_directories(dir / "menutree");
        tree::reload();
    }
    ~MenuTreeFixture()
    {
        RTTRCONFIG.overridePathMapping("RTTR", oldRttr);
        tree::reload();
        set("ui_menu_tree", -1);
        set("ui_theme", -1);
    }
    /// Sets a switch, -1 for its default
    static void set(const char* name, int value)
    {
        const reg::Entry* entry = reg::find(name);
        BOOST_TEST_REQUIRE(entry);
        reg::set(reg::keyOf(*entry), value < 0 ? entry->defaultValue : value);
    }
    void writeDescription(const std::string& text) const
    {
        boost::nowide::ofstream file((dir / "menutree/menutree.txt").string());
        file << text;
    }
};

void checkRect(const RectF& actual, const RectF& expected)
{
    BOOST_TEST(actual.left == expected.left, boost::test_tools::tolerance(TOLERANCE));
    BOOST_TEST(actual.top == expected.top, boost::test_tools::tolerance(TOLERANCE));
    BOOST_TEST(actual.right == expected.right, boost::test_tools::tolerance(TOLERANCE));
    BOOST_TEST(actual.bottom == expected.bottom, boost::test_tools::tolerance(TOLERANCE));
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(UiMenuTreeSuite, MenuTreeFixture)

BOOST_AUTO_TEST_CASE(TreeIsShownOnlyWithTheSwitchAndThePictures)
{
    BOOST_TEST(!tree::isShown());
    RTTR_REQUIRE_LOG_CONTAINS("no usable pictures", false);
    writeDescription(DESCRIPTION);
    tree::reload();
    BOOST_TEST(tree::isShown());
    set("ui_menu_tree", 0);
    BOOST_TEST(!tree::isShown());
}

BOOST_AUTO_TEST_CASE(DescriptionWithAnUnreadableLineKeepsTheTitlePage)
{
    writeDescription(std::string(DESCRIPTION) + "buttons 690 wide\n");
    BOOST_TEST(!tree::isShown());
    RTTR_REQUIRE_LOG_CONTAINS("unreadable line", false);
}

BOOST_AUTO_TEST_CASE(ButtonsKeepTheGapsOfRttRScaledToTheHeightOfTheScreen)
{
    writeDescription(DESCRIPTION);
    // Half of the canvas: the first button of RttR (top 180) at the top of the column, the button two rows (60 units)
    // further down two pitches of the design lower
    const RectF fullHd(0.f, 0.f, 1920.f, 1080.f);
    checkRect(tree::getButtonRect(fullHd, 180), RectF(345.f, 360.f, 872.f, 398.5f));
    checkRect(tree::getButtonRect(fullHd, 240), RectF(345.f, 468.f, 872.f, 506.5f));
    // A visible part away from the origin of the desktop moves the column with it
    checkRect(tree::getButtonRect(RectF(100.f, 50.f, 2020.f, 1130.f), 180), RectF(445.f, 410.f, 972.f, 448.5f));
}

BOOST_AUTO_TEST_CASE(ChronicleKeepsTheRightMarginOfTheCanvasOnANarrowerScreen)
{
    writeDescription(DESCRIPTION);
    checkRect(tree::getChronicleRoom(RectF(0.f, 0.f, 1920.f, 1080.f)), RectF(1025.f, 320.f, 1805.f, 870.f));
    // 16:10 at 800 pixels height: the canvas is wider than the screen, the room ends 230 canvas pixels before its edge
    const float scale = 800.f / 2160.f;
    checkRect(tree::getChronicleRoom(RectF(0.f, 0.f, 1280.f, 800.f)),
              RectF(2050.f * scale, 640.f * scale, 1280.f - 230.f * scale, 1740.f * scale));
}

BOOST_AUTO_TEST_SUITE_END()
