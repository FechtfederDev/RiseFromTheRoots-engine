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
        setLayout(1);
    }
    static void setLayout(int layout)
    {
        const reg::Entry* entry = reg::find("ui_menu_chronicle_full");
        BOOST_TEST_REQUIRE(entry);
        reg::set(reg::keyOf(*entry), layout);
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
    setLayout(0);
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
    choose(true);
    setLayout(0);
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

BOOST_AUTO_TEST_CASE(EveryLayoutUsesTheRoomRightOfTheButtons)
{
    choose(true);
    const RectF desktop(0.f, 0.f, 1280.f, 800.f);
    setLayout(0);
    const RectF room = menu::getRoom(desktop);
    BOOST_TEST(room.left > desktop.left + menu::BUTTON_COLUMN_LEFT);
    BOOST_TEST(room.right <= desktop.right);
    for(const int layout : {1, 2})
    {
        setLayout(layout);
        const RectF other = menu::getRoom(desktop);
        BOOST_TEST(other.left == room.left);
        BOOST_TEST(other.top == room.top);
        BOOST_TEST(other.right == room.right);
        BOOST_TEST(other.bottom == room.bottom);
    }
}

BOOST_AUTO_TEST_CASE(GrowingZoomOnlyZoomsOutAndSmoothly)
{
    // A border growing in three steps, the HQ near its first extent
    graphicsMod::chronicle::Chronicle c;
    c.endGf = 10000;
    c.hq = MapPoint(50, 50);
    for(unsigned i = 0; i < 6; ++i)
    {
        graphicsMod::chronicle::Sample sample;
        sample.gf = i * 2000;
        const unsigned r = 5 + (i * 5);
        for(unsigned d = 0; d <= r; ++d)
        {
            sample.points.push_back(MapPoint(50 - r + d, 50 - d));
            sample.points.push_back(MapPoint(50 + r - d, 50 + d));
        }
        c.borders.push_back(sample);
    }
    const RectF room(0.f, 0.f, 1000.f, 600.f);
    float previous = menu::getZoom(c, 0.f, room, true);
    const float last = menu::getZoom(c, 10000.f, room, false);
    BOOST_TEST(previous > last);
    for(unsigned gf = 10; gf <= 10000; gf += 10)
    {
        const float zoom = menu::getZoom(c, static_cast<float>(gf), room, true);
        BOOST_TEST(zoom <= previous + 1e-6f);
        BOOST_TEST(previous - zoom < 0.04f * previous);
        previous = zoom;
    }
    BOOST_TEST(previous == last, boost::test_tools::tolerance(1e-4f));
}

BOOST_AUTO_TEST_SUITE_END()
