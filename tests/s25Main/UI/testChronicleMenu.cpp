// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PointOutput.h"
#include "RescaleWindowProp.h"
#include "controls/ctrlTextButton.h"
#include "desktops/dskMainMenu.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/chronicle/ChronicleMenu.h"
#include "graphicsMod/ui/UiMenus.h"
#include "graphicsMod/ui/UiTheme.h"
#include "uiHelper/uiHelpers.hpp"
#include <boost/test/unit_test.hpp>
#include <vector>

namespace reg = graphicsMod::reg;
namespace menu = graphicsMod::chronicleMenu;
using graphicsMod::uiPainter::RectF;

namespace {
/// Width of the buttons of the main menu in the units of its layout (800 x 600)
constexpr int BUTTON_WIDTH = 220;

/// The theme and the chronicle chosen or not for one test, both back on their defaults after it
struct ChronicleFixture : uiHelper::Fixture
{
    ChronicleFixture() { graphicsMod::uiTheme::setShown(true); }
    ~ChronicleFixture() { choose(false); }
    static void choose(bool isChosen)
    {
        for(const char* key : {"ui_theme", "ui_menu_chronicle"})
        {
            const reg::Entry* entry = reg::find(key);
            BOOST_TEST_REQUIRE(entry);
            reg::set(reg::keyOf(*entry), isChosen ? 1 : entry->defaultValue);
        }
    }
};

std::vector<DrawPoint> getButtonPositions(dskMainMenu& desktop)
{
    std::vector<DrawPoint> positions;
    for(const ctrlTextButton* button : desktop.getCtrls<ctrlTextButton>())
        positions.push_back(button->getPos());
    return positions;
}
} // namespace

BOOST_FIXTURE_TEST_SUITE(ChronicleMenuSuite, ChronicleFixture)

BOOST_AUTO_TEST_CASE(ButtonsStayWithoutTheChronicle)
{
    dskMainMenu desktop;
    const std::vector<DrawPoint> original = getButtonPositions(desktop);
    BOOST_TEST_REQUIRE(original.size() == 7u);
    BOOST_TEST(!menu::isShown());
    desktop.msgPaintBefore();
    BOOST_TEST(getButtonPositions(desktop) == original, boost::test_tools::per_element());
}

BOOST_AUTO_TEST_CASE(ButtonsMoveToTheLeftEdgeBesideTheChronicle)
{
    dskMainMenu desktop;
    const std::vector<DrawPoint> original = getButtonPositions(desktop);
    choose(true);
    BOOST_TEST_REQUIRE(menu::isShown());
    desktop.msgPaintBefore();

    const Extent screen = VIDEODRIVER.getRenderSize();
    const int left = ScaleWindowPropUp::scale(DrawPoint(menu::BUTTON_COLUMN_LEFT, 0), screen).x;
    const int right = ScaleWindowPropUp::scale(DrawPoint(menu::BUTTON_COLUMN_LEFT + BUTTON_WIDTH, 0), screen).x;
    const std::vector<DrawPoint> moved = getButtonPositions(desktop);
    BOOST_TEST_REQUIRE(moved.size() == original.size());
    for(unsigned i = 0; i < moved.size(); ++i)
    {
        BOOST_TEST(moved[i].x == left);
        BOOST_TEST(moved[i].y == original[i].y);
    }
    const RectF room = menu::getRoom(RectF(0.f, 0.f, static_cast<float>(screen.x), static_cast<float>(screen.y)));
    BOOST_TEST(room.left > static_cast<float>(right));

    // Back where RttR puts them once the chronicle is no longer shown
    choose(false);
    desktop.msgPaintBefore();
    BOOST_TEST(getButtonPositions(desktop) == original, boost::test_tools::per_element());
}

BOOST_AUTO_TEST_CASE(RoomOfTheChronicleIsLargerAndOnTheDesktop)
{
    // A screen of 4K at 250 %, of 1080p and of the Steam Deck
    for(const RectF desktop :
        {RectF(0.f, 0.f, 1536.f, 864.f), RectF(0.f, 0.f, 1920.f, 1080.f), RectF(0.f, 0.f, 1280.f, 800.f)})
    {
        const RectF room = menu::getRoom(desktop);
        const RectF plan = graphicsMod::uiMenus::getPlanRoom(desktop);
        BOOST_TEST(room.left >= desktop.left);
        BOOST_TEST(room.top >= desktop.top);
        BOOST_TEST(room.right <= desktop.right);
        BOOST_TEST(room.bottom <= desktop.bottom);
        // Both sides grow, so a drawing of any shape becomes larger
        BOOST_TEST(room.getWidth() > 1.25f * plan.getWidth());
        BOOST_TEST(room.getHeight() > 1.25f * plan.getHeight());
    }
}

BOOST_AUTO_TEST_SUITE_END()
