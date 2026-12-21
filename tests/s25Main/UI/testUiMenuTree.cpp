// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "RttrConfig.h"
#include "controls/ctrlImage.h"
#include "controls/ctrlTextButton.h"
#include "desktops/dskDirectIP.h"
#include "desktops/dskMultiPlayer.h"
#include "desktops/dskReturnToFuture.h"
#include "desktops/dskSinglePlayer.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/ui/UiMenuTree.h"
#include "graphicsMod/ui/UiMenuTreeControls.h"
#include "graphicsMod/ui/UiMenuTreeMotion.h"
#include "graphicsMod/ui/UiTheme.h"
#include "uiHelper/uiHelpers.hpp"
#include "rttr/test/LogAccessor.hpp"
#include "rttr/test/TmpFolder.hpp"
#include <boost/filesystem/operations.hpp>
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <chrono>
#include <cmath>
#include <locale>
#include <optional>
#include <string>
#include <vector>

namespace bfs = boost::filesystem;
namespace reg = graphicsMod::reg;
namespace tree = graphicsMod::uiMenuTree;
namespace motion = graphicsMod::uiMenuTree::motion;
using graphicsMod::uiPainter::RectF;

namespace {
/// Description of a tree on a canvas of 3840 x 2160: the column of buttons, the room of the chronicle and one picture
constexpr const char* DESCRIPTION = "rttr-menu-tree 2\n"
                                    "canvas 3840 2160\n"
                                    "buttons 690 1744 720 77 108\n"
                                    "icon 40 22\n"
                                    "subtitle 436 568 42\n"
                                    "chronicle 2050 640 3610 1740\n"
                                    "wave 13\n"
                                    "sap 16 650 190\n"
                                    "height 1080\n"
                                    "image tree tree-1080.png 0 0 900 1080\n";
constexpr float TOLERANCE = 0.01f;

/// The theme shown and chosen, the switch of the tree on, the chronicle off (it moves the buttons of RttR beside it)
/// and the folder of the pictures in a temporary folder; all back on their defaults after the test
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
        set("ui_menu_chronicle", 0);
        RTTRCONFIG.overridePathMapping("RTTR", dir);
        bfs::create_directories(dir / "menutree");
        tree::reload();
    }
    ~MenuTreeFixture()
    {
        RTTRCONFIG.overridePathMapping("RTTR", oldRttr);
        tree::reload();
        set("ui_menu_chronicle", -1);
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

/// Numbers like in German: a decimal comma and a point between thousands (as de_DE, which the test system may lack)
struct CommaDecimal : std::numpunct<char>
{
    char do_decimal_point() const override { return ','; }
    char do_thousands_sep() const override { return '.'; }
    std::string do_grouping() const override { return "\3"; }
};

const ctrlTextButton* findButton(const Window& desktop, const std::string& text)
{
    for(const ctrlTextButton* button : desktop.getCtrls<ctrlTextButton>())
    {
        if(button->getText() == text)
            return button;
    }
    return nullptr;
}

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

BOOST_AUTO_TEST_CASE(TreeIsOnByDefaultWithTheNewInterfaceOnly)
{
    BOOST_TEST(reg::entry(reg::Key::ui_menu_tree).defaultValue == 1);
    writeDescription(DESCRIPTION);
    tree::reload();
    set("ui_menu_tree", -1);
    BOOST_TEST(tree::isShown());
    // Without the new interface the title page stays the original
    set("ui_theme", 0);
    BOOST_TEST(!tree::isShown());
}

BOOST_AUTO_TEST_CASE(DescriptionWithAnUnreadableLineKeepsTheTitlePage)
{
    writeDescription(std::string(DESCRIPTION) + "buttons 690 wide\n");
    BOOST_TEST(!tree::isShown());
    RTTR_REQUIRE_LOG_CONTAINS("unreadable line", false);
}

BOOST_AUTO_TEST_CASE(RootsSapAndMistAreRead)
{
    // A root of two points, a weave of it, a pulse in the branches and a particle of mist
    writeDescription(std::string(DESCRIPTION)
                     + "root root0 0.5 2 160 0 9 3 2 0 0 0 0 0 0 10 100 0 1 0 0 2 10\n"
                       "weave 0 0 0 50 50\n"
                       "branchsap 13 5 2 0 0 0 100\n"
                       "mist 6 8 3 0.7 2.2 2 0 0 50 50\n");
    BOOST_TEST(tree::isShown());
    // A weave of a root that is not there, a root whose sap begins after its last point: both unusable
    writeDescription(std::string(DESCRIPTION) + "weave 1 0 0 50 50\n");
    tree::reload();
    BOOST_TEST(!tree::isShown());
    RTTR_REQUIRE_LOG_CONTAINS("no usable pictures", false);
    writeDescription(std::string(DESCRIPTION) + "root root0 0.5 2 160 2 9 3 2 0 0 0 0 0 0 10 100 0 1 0 0 2 10\n");
    tree::reload();
    BOOST_TEST(!tree::isShown());
    RTTR_REQUIRE_LOG_CONTAINS("unreadable line", false);
}

BOOST_AUTO_TEST_CASE(DescriptionIsReadWithTheDecimalPointInAGermanLocale)
{
    // The game sets the locale of the user globally: a German one read "6.86" as 6, the root line failed and the main
    // menu kept its title page (seen on a 4K screen)
    const std::locale oldLocale = std::locale::global(std::locale(std::locale::classic(), new CommaDecimal));
    writeDescription(std::string(DESCRIPTION)
                     + "root root0 6.86 1 146.85 0 9 2.5 2 0 0 -0.36 7.38 0.12 -4.12 7 "
                       "100.5 0 1 0 0 2 10\n");
    const bool isShown = tree::isShown();
    std::locale::global(oldLocale);
    BOOST_TEST(isShown);
    // The fraction counts: the column starts at 690 of the canvas, at half its height 345 units of the desktop
    writeDescription(std::string(DESCRIPTION).replace(std::string(DESCRIPTION).find("690 1744"), 8, "690.5 1744"));
    std::locale::global(std::locale(std::locale::classic(), new CommaDecimal));
    tree::reload();
    const RectF button = tree::getButtonRect(RectF(0.f, 0.f, 1920.f, 1080.f), 180);
    std::locale::global(oldLocale);
    BOOST_TEST(button.left == 345.25f, boost::test_tools::tolerance(TOLERANCE));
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

BOOST_AUTO_TEST_CASE(SubMenusPutTheirColumnBesideTheTreeAndBackInTheLayoutOfRttRWithoutIt)
{
    writeDescription(DESCRIPTION);
    tree::reload();
    // The first and the last button of the column of each sub menu, and its logo
    const auto check = [this](dskMenuBase& desktop, const std::string& firstText, int firstTop, int lastTop) {
        const auto* first = findButton(desktop, firstText);
        const auto* last = findButton(desktop, "Back");
        const auto logos = desktop.getCtrls<ctrlImage>();
        BOOST_TEST_REQUIRE((first && last && logos.size() == 1u));
        const Window* logo = logos.front();
        const Rect firstOriginal = first->getBoundaryRect(), lastOriginal = last->getBoundaryRect();

        desktop.msgPaintBefore();
        const RectF visible = tree::getVisible(desktop.getSize());
        for(const auto& [button, top] : {std::pair(first, firstTop), std::pair(last, lastTop)})
        {
            const RectF expected = tree::getColumnButtonRect(visible, top);
            BOOST_TEST(button->getPos().x == static_cast<int>(expected.left));
            BOOST_TEST(button->getPos().y == static_cast<int>(expected.top));
            BOOST_TEST(button->getSize().x == static_cast<unsigned>(expected.getWidth()));
        }
        BOOST_TEST(!logo->isVisible());

        set("ui_menu_tree", 0);
        desktop.msgPaintBefore();
        BOOST_TEST((first->getBoundaryRect() == firstOriginal));
        BOOST_TEST((last->getBoundaryRect() == lastOriginal));
        BOOST_TEST(logo->isVisible());
        set("ui_menu_tree", 1);
    };
    dskSinglePlayer singlePlayer;
    check(singlePlayer, "Resume last game", 180, 390);
    dskMultiPlayer multiPlayer;
    check(multiPlayer, "Internet Lobby", 180, 290);
    dskReturnToFuture modOptions;
    check(modOptions, "Mod settings", 180, 390);
    dskDirectIP directIp;
    check(directIp, "Create Game", 180, 250);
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

BOOST_AUTO_TEST_CASE(DecorationDivesUnderTheFrameAndKeepsTheRightEdge)
{
    // Pictures of the decoration at 1080 pixels: the left one from the left edge, the right one to the right edge of
    // the canvas, both ending on the line of the frame of the design at 2028 (1014 at 1080)
    const std::string pictures = "image decoleft decoleft-1080.png 0 927 832 87\n"
                                 "image decoright decoright-1080.png 1101 928 819 86\n";
    writeDescription(std::string(DESCRIPTION) + pictures);
    tree::reload();
    const RectF fullHd(0.f, 0.f, 1920.f, 1080.f);
    BOOST_TEST(!tree::getRootDecoration(fullHd, 1073.f));

    writeDescription(std::string(DESCRIPTION) + pictures + "decoration 2028\n");
    tree::reload();
    // The line of the design on the line of the frame
    const auto onFullHd = tree::getRootDecoration(fullHd, 1073.f);
    BOOST_TEST_REQUIRE(onFullHd.has_value());
    checkRect((*onFullHd)[0], RectF(0.f, 986.f, 832.f, 1073.f));
    checkRect((*onFullHd)[1], RectF(1101.f, 987.f, 1920.f, 1073.f));
    // 16:10 at 800 pixels: the canvas is wider than the screen, the right part stays at the right edge
    const float scale = 800.f / 1080.f;
    const RectF deck(0.f, 0.f, 1280.f, 800.f);
    const auto onDeck = tree::getRootDecoration(deck, 793.f);
    BOOST_TEST_REQUIRE(onDeck.has_value());
    checkRect((*onDeck)[0], RectF(0.f, 793.f - 87.f * scale, 832.f * scale, 793.f));
    checkRect((*onDeck)[1], RectF(1280.f - 819.f * scale, 793.f - 86.f * scale, 1280.f, 793.f));

    set("ui_menu_tree", 0);
    BOOST_TEST(!tree::getRootDecoration(fullHd, 1073.f));
}

BOOST_AUTO_TEST_CASE(TreeStaysWhenTheNextMenuIsMadeRightAfterIt)
{
    using Clock = std::chrono::steady_clock;
    const Clock::time_point now = Clock::now();
    // Never shown (from the settings, the lobby, the game): the tree enters with the menu
    BOOST_TEST(!tree::isContinued(std::nullopt, now));
    // Drawn in the last frames: it stays
    BOOST_TEST(tree::isContinued(now, now));
    BOOST_TEST(tree::isContinued(now - std::chrono::milliseconds(50), now));
    // Shown a while ago: enters again
    BOOST_TEST(!tree::isContinued(now - std::chrono::seconds(2), now));
    BOOST_TEST(!tree::wasDrawnJustNow());
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE(UiMenuTreeMotionSuite)

BOOST_AUTO_TEST_CASE(EaseRunsFromStartToEndAndKeepsTheLinearCurve)
{
    BOOST_TEST(motion::cubicBezier(0.3f, 0.f, 0.45f, 1.f, -1.f) == 0.f);
    BOOST_TEST(motion::cubicBezier(0.3f, 0.f, 0.45f, 1.f, 2.f) == 1.f);
    // Control points on the diagonal give the time itself, the ease of the growth starts slowly and ends gently
    BOOST_TEST(motion::cubicBezier(0.25f, 0.25f, 0.75f, 0.75f, 0.3f) == 0.3f, boost::test_tools::tolerance(1e-4f));
    BOOST_TEST(motion::cubicBezier(0.3f, 0.f, 0.45f, 1.f, 0.1f) < 0.1f);
    BOOST_TEST(motion::cubicBezier(0.3f, 0.f, 0.45f, 1.f, 0.9f) > 0.9f);
    float last = 0.f;
    for(int i = 1; i <= 20; ++i)
    {
        const float y = motion::cubicBezier(0.3f, 0.f, 0.45f, 1.f, static_cast<float>(i) / 20.f);
        BOOST_TEST(y >= last);
        last = y;
    }
}

BOOST_AUTO_TEST_CASE(RootPointWindsAroundItsPlaceAtPhaseZero)
{
    const motion::RootPoint pt{PointF(100.f, 50.f), PointF(2.f, 0.f), PointF(0.f, 3.f), 10.f};
    const PointF atZero = motion::getPlace(pt, 1.f, 0.f);
    BOOST_TEST(atZero.x == 100.f);
    BOOST_TEST(atZero.y == 50.f);
    // A quarter of the wave: back by P, aside by Q; half of it: back by twice P
    const PointF quarter = motion::getPlace(pt, 0.f, 1.f);
    BOOST_TEST(quarter.x == 98.f);
    BOOST_TEST(quarter.y == 53.f);
    const PointF half = motion::getPlace(pt, -1.f, 0.f);
    BOOST_TEST(half.x == 96.f);
    BOOST_TEST(half.y == 50.f);
}

BOOST_AUTO_TEST_CASE(RootGrowsFromItsStartOverItsDuration)
{
    BOOST_TEST(motion::getGrownLength(1.f, 2.f, 300.f, 0.5f) == 0.f);
    BOOST_TEST(motion::getGrownLength(1.f, 2.f, 300.f, 2.f) > 0.f);
    BOOST_TEST(motion::getGrownLength(1.f, 2.f, 300.f, 2.f) < 300.f);
    BOOST_TEST(motion::getGrownLength(1.f, 2.f, 300.f, 3.f) == 300.f);
    BOOST_TEST(motion::getGrownLength(1.f, 2.f, 300.f, 100.f) == 300.f);
}

BOOST_AUTO_TEST_CASE(PulseRunsAlongThePathOncePerPeriod)
{
    const motion::Pulse pulse{8.f, 16.f, 650.f, 190.f};
    BOOST_TEST(!motion::getPulse(pulse, 1000.f, 7.f));
    // Half a second after its begin the head is 325 pixels along, the tail one pulse length behind it
    const auto span = motion::getPulse(pulse, 1000.f, 8.5f);
    BOOST_TEST_REQUIRE(span.has_value());
    BOOST_TEST(span->from == 135.f, boost::test_tools::tolerance(1e-3f));
    BOOST_TEST(span->to == 325.f, boost::test_tools::tolerance(1e-3f));
    // Off the path after (1000 + 190) / 650 s until the next period, then the same again
    BOOST_TEST(!motion::getPulse(pulse, 1000.f, 8.f + 1.9f));
    const auto again = motion::getPulse(pulse, 1000.f, 8.5f + 16.f);
    BOOST_TEST_REQUIRE(again.has_value());
    BOOST_TEST(again->to == 325.f, boost::test_tools::tolerance(1e-2f));
    // A path too long for the period is run in 97 % of it
    const auto longPath = motion::getPulse(pulse, 20000.f, 8.f + 0.97f * 16.f - 0.01f);
    BOOST_TEST_REQUIRE(longPath.has_value());
    BOOST_TEST(longPath->to == 20000.f);
}

BOOST_AUTO_TEST_CASE(MistFadesInAndOutAlongItsRun)
{
    BOOST_TEST(!motion::getMist(6.f, 10.f, 0.8f, 5.f));
    const auto start = motion::getMist(6.f, 10.f, 0.8f, 6.f);
    BOOST_TEST_REQUIRE(start.has_value());
    BOOST_TEST(start->alpha == 0.f);
    BOOST_TEST(start->progress == 0.f);
    // Full brightness after a fifth of the run, 80 % of it after four fifths, then the next run from the start
    BOOST_TEST(motion::getMist(6.f, 10.f, 0.8f, 8.f)->alpha == 0.8f, boost::test_tools::tolerance(1e-4f));
    BOOST_TEST(motion::getMist(6.f, 10.f, 0.8f, 14.f)->alpha == 0.64f, boost::test_tools::tolerance(1e-4f));
    BOOST_TEST(motion::getMist(6.f, 10.f, 0.8f, 15.f)->progress > 0.9f);
    BOOST_TEST(motion::getMist(6.f, 10.f, 0.8f, 16.5f)->progress < 0.1f);
}

BOOST_AUTO_TEST_CASE(SoftDiscKeepsTheLightOfTheBlurredDisc)
{
    const motion::SoftDisc small = motion::getSoftDisc(3.f, 2.2f);
    BOOST_TEST(small.peak == 1.f - std::exp(-9.f / (2.f * 2.2f * 2.2f)), boost::test_tools::tolerance(1e-4f));
    // Light of the Gaussian (2 pi s^2 peak) equals the area of the disc
    BOOST_TEST(2.f * small.deviation * small.deviation * small.peak == 9.f, boost::test_tools::tolerance(1e-3f));
    BOOST_TEST(motion::getSoftDisc(0.f, 2.2f).peak == 0.f);
}

BOOST_AUTO_TEST_CASE(PolylineIsCutAtLengthsAlongIt)
{
    const std::vector<PointF> line = {PointF(0.f, 0.f), PointF(10.f, 0.f), PointF(10.f, 10.f)};
    const std::vector<float> lengths = motion::getArcLengths(line);
    BOOST_TEST(lengths.back() == 20.f);
    const PointF mid = motion::getPointAt(line, lengths, 15.f);
    BOOST_TEST(mid.x == 10.f);
    BOOST_TEST(mid.y == 5.f);
    const std::vector<PointF> part = motion::cutPolyline(line, lengths, motion::Span{5.f, 15.f});
    BOOST_TEST_REQUIRE(part.size() == 3u);
    BOOST_TEST(part.front().x == 5.f);
    BOOST_TEST(part[1].x == 10.f);
    BOOST_TEST(part.back().y == 5.f);
    // Normals are the direction turned by a quarter, (-dy, dx)
    const std::vector<PointF> normals = motion::getNormals(line);
    BOOST_TEST(normals.front().x == 0.f);
    BOOST_TEST(normals.front().y == 1.f);
}

BOOST_AUTO_TEST_SUITE_END()
