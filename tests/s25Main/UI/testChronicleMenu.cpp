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
#include "gameTypes/BuildingType.h"
#include "gameData/MapConsts.h"
#include <boost/test/unit_test.hpp>
#include <cmath>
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

BOOST_AUTO_TEST_CASE(OnByDefaultWithTheNewInterfaceOnly)
{
    BOOST_TEST(reg::entry(reg::Key::ui_menu_chronicle).defaultValue == 1);
    BOOST_TEST(reg::entry(reg::Key::ui_menu_chronicle_fx).defaultValue == 1);
    BOOST_TEST(reg::entry(reg::Key::ui_menu_chronicle_full).defaultValue == 1);
    // The chronicle at its default is shown with the new interface, without it the title page stays the original
    reg::set(reg::Key::ui_menu_chronicle, reg::entry(reg::Key::ui_menu_chronicle).defaultValue);
    reg::set(reg::Key::ui_theme, 0);
    BOOST_TEST(!menu::isShown());
    reg::set(reg::Key::ui_theme, 1);
    BOOST_TEST(menu::isShown());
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

BOOST_AUTO_TEST_CASE(SmallRoomShowsALegiblePartThatFollowsTheSites)
{
    // A wide chronicle: a border 60 nodes across, sites placed from the left to the right over its course
    graphicsMod::chronicle::Chronicle c;
    c.endGf = 10000;
    c.hq = MapPoint(10, 30);
    graphicsMod::chronicle::Sample sample;
    for(unsigned x = 5; x <= 65; ++x)
    {
        sample.points.push_back(MapPoint(x, 20));
        sample.points.push_back(MapPoint(x, 40));
    }
    c.borders.push_back(sample);
    for(unsigned i = 0; i < 20; ++i)
    {
        graphicsMod::chronicle::Building b{};
        b.type = BuildingType::Woodcutter;
        b.pos = MapPoint(10 + (i * 3), 30);
        b.siteGf = i * 500;
        b.doneGf = graphicsMod::chronicle::NEVER;
        b.goneGf = graphicsMod::chronicle::NEVER;
        c.buildings.push_back(b);
    }
    // A wide and low room shows it all as before
    const RectF wide(0.f, 0.f, 4000.f, 800.f);
    const RectF all = menu::getShownWorld(c, 5000.f, wide, false, 1.f);
    BOOST_TEST(all.getWidth() == wide.getWidth() / menu::getZoom(c, 5000.f, wide, false),
               boost::test_tools::tolerance(1e-3f));
    // A large room draws a node at least a twentieth of its height wide and shows a part of the wide chronicle
    const RectF large(0.f, 0.f, 4000.f, 2000.f);
    const RectF largePart = menu::getShownWorld(c, 5000.f, large, false, 1.f);
    BOOST_TEST(large.getWidth() / (largePart.getWidth() / TR_W) == large.getHeight() / 20.f,
               boost::test_tools::tolerance(1e-3f));
    BOOST_TEST(largePart.getWidth() < all.getWidth());
    // A small room: 20 screen pixels per node at least, at GUI scale 1 and 2
    const RectF small(760.f, 240.f, 1195.f, 420.f);
    for(const float scale : {1.f, 2.f})
    {
        const RectF part = menu::getShownWorld(c, 5000.f, small, false, scale);
        BOOST_TEST(small.getWidth() * scale / (part.getWidth() / TR_W) == 20.f, boost::test_tools::tolerance(1e-3f));
    }
    // The part moves with the sites from left to right, smoothly, and stays on the drawing
    float previous = menu::getShownWorld(c, 0.f, small, false, 1.f).left;
    const float first = previous;
    for(unsigned gf = 50; gf <= 10000; gf += 50)
    {
        const RectF part = menu::getShownWorld(c, static_cast<float>(gf), small, false, 1.f);
        BOOST_TEST(std::abs(part.left - previous) < 0.5f * TR_W);
        BOOST_TEST(part.left >= all.left - 1.f);
        previous = part.left;
    }
    BOOST_TEST(previous > first + (10.f * TR_W));
}

BOOST_AUTO_TEST_CASE(LightOfAFinishedBuildingLastsAndShinesAsInTheRegister)
{
    // Shorter and fainter than the full light by default, which stays reachable
    const menu::Light light = menu::getLight();
    BOOST_TEST(light.seconds == 1.5f);
    BOOST_TEST(light.strength == 0.5f);
    BOOST_TEST(reg::entry(reg::Key::ui_menu_chronicle_light_ms).maxValue >= 2700);
    BOOST_TEST(reg::entry(reg::Key::ui_menu_chronicle_light_percent).maxValue == 100);

    reg::set(reg::Key::ui_menu_chronicle_light_ms, 2700);
    reg::set(reg::Key::ui_menu_chronicle_light_percent, 100);
    BOOST_TEST(menu::getLight().seconds == 2.7f, boost::test_tools::tolerance(0.0001f));
    BOOST_TEST(menu::getLight().strength == 1.f);
    reg::set(reg::Key::ui_menu_chronicle_light_ms, 0);
    BOOST_TEST(menu::getLight().seconds == 0.f);

    for(const reg::Key key : {reg::Key::ui_menu_chronicle_light_ms, reg::Key::ui_menu_chronicle_light_percent})
        reg::set(key, reg::entry(key).defaultValue);
}

BOOST_AUTO_TEST_SUITE_END()
