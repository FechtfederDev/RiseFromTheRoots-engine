// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CollisionDetection.h"
#include "IngameMinimap.h"
#include "Loader.h"
#include "PointOutput.h"
#include "Settings.h"
#include "WindowManager.h"
#include "controls/ctrlIngameMinimap.h"
#include "desktops/dskGameInterface.h"
#include "driver/KeyEvent.h"
#include "driver/MouseCoords.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/NewLook.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/overview/OverviewFrame.h"
#include "graphicsMod/overview/OverviewMap.h"
#include "graphicsMod/overview/OverviewWindow.h"
#include "ingameWindows/iwMinimap.h"
#include "uiHelper/glFunctions.hpp"
#include "uiHelper/uiHelpers.hpp"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/WorldFixture.h"
#include "world/GameWorldView.h"
#include "world/GameWorldViewer.h"
#include "gameData/const_gui_ids.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <cstdlib>
#include <memory>
#include <utility>
#include <vector>

namespace overview = graphicsMod::overview;
namespace reg = graphicsMod::reg;
using overview::Grip;
using overview::Measures;

namespace {
constexpr unsigned MIN_EDGE = 170;
constexpr unsigned SIZE_BUTTON = 4;
constexpr auto PICTURE = static_cast<unsigned>(overview::WindowCtrl::Picture);
constexpr auto FRAME = static_cast<unsigned>(overview::WindowCtrl::Frame);
/// A control of the window behind those of the game
constexpr unsigned WITNESS = FRAME + 1;

/// A wide and a tall map in the borders of a window
const Measures WIDE{2.f, Extent(20, 30), 52};
const Measures TALL{0.5f, Extent(20, 30), 52};

/// The size of the window for the edge of the square, without the least width its buttons need
Extent sizeOf(const Measures& measures, const unsigned edge)
{
    const float roomX = static_cast<float>(edge - measures.border.x);
    const float roomY = static_cast<float>(edge - measures.border.y);
    const float room = std::min(roomX, roomY * measures.aspect);
    return Extent(static_cast<unsigned>(room) + measures.border.x,
                  static_cast<unsigned>(room / measures.aspect) + measures.border.y + measures.belowPx);
}

/// The window of the outline map of a map of this size, with the new look of the interface
template<unsigned T_width, unsigned T_height>
struct WindowFixture : uiHelper::Fixture
{
    const uiHelper::PainterFunctions functions;
    WorldFixture<CreateEmptyWorld, 1, T_width, T_height> game;
    GameWorldViewer viewer;
    GameWorldView view;
    IngameMinimap minimap;
    std::shared_ptr<overview::OverviewMap> detailedMap;

    WindowFixture() : viewer(0, game.world), view(viewer, Position(0, 0), VIDEODRIVER.getRenderSize()), minimap(viewer)
    {
        // The mark of the place shown is an image of the map files
        LOADER.loadDummyMapFiles();
        reg::resetToDefaults();
        reg::set(reg::Key::ui_theme, 1);
        graphicsMod::newLook::setOn(true);
        SETTINGS.ingame.minimapExtended = false;
    }
    ~WindowFixture()
    {
        WINDOWMANAGER.cleanUp();
        VIDEODRIVER.setGuiScalePercent(100);
        graphicsMod::newLook::setOn(true);
        // Else the desktops of other tests open it again
        SETTINGS.windows.persistentSettings[CGI_MINIMAP].isOpen = false;
        SETTINGS.getGraphicsMod().set(reg::Key::ui_minimap_edge_px, 0);
        SETTINGS.ingame.minimapExtended = false;
        reg::resetToDefaults();
    }

    IngameWindow& open()
    {
        IngameWindow& window = WINDOWMANAGER.show(std::make_unique<iwMinimap>(minimap, view));
        sync();
        return window;
    }
    /// As the desktop of the game does before each frame
    void sync() { overview::syncWindow(detailedMap, minimap, view); }
    static void drag(IngameWindow& window, const Position& from, const Position& to)
    {
        MouseCoords mc(from);
        mc.ldown = true;
        window.relayMouseMessage(&Window::msgLeftDown, mc);
        // In two steps, as the mouse passes the places between
        for(const Position& pos : {(from + to) / 2, to})
        {
            mc.pos = pos;
            WINDOWMANAGER.msgMouseMove(mc);
        }
        mc.ldown = false;
        WINDOWMANAGER.msgLeftUp(mc);
    }
    /// The size of the original window after a click on its button that leads to the small or the big one: it drops the
    /// space round the map then, other than as it opens
    Extent getOriginalSize(const bool isBig)
    {
        SETTINGS.ingame.minimapExtended = !isBig;
        reg::set(reg::Key::ui_minimap_resize, 0);
        iwMinimap window(minimap, view);
        static_cast<Window&>(window).msgButtonClick(SIZE_BUTTON);
        reg::set(reg::Key::ui_minimap_resize, 1);
        SETTINGS.ingame.minimapExtended = false;
        return window.getSize();
    }
    static unsigned getSavedSize() { return static_cast<unsigned>(reg::value(reg::Key::ui_minimap_edge_px)); }

    /// The picture is drawn after the buttons of the window, so it must never reach them
    void checkMapBesideTheButtons()
    {
        constexpr unsigned AS_LARGE_AS_THE_SCREEN = 2160;
        for(const unsigned percent : {100u, 150u, 200u})
        {
            VIDEODRIVER.setGuiScalePercent(percent);
            for(const unsigned edge : {0u, 171u, 300u, 555u, AS_LARGE_AS_THE_SCREEN})
            {
                for(const bool isBig : {false, true})
                {
                    SETTINGS.ingame.minimapExtended = isBig;
                    reg::set(reg::Key::ui_minimap_edge_px, static_cast<int>(edge));
                    IngameWindow& window = open();
                    BOOST_TEST_CONTEXT("map " << T_width << "x" << T_height << ", " << percent << " %, edge " << edge
                                              << ", big " << isBig)
                    {
                        const Rect map = window.getCtrl<ctrlIngameMinimap>(0)->getMapDrawArea();
                        BOOST_TEST(map.getSize().x > 0u);
                        BOOST_TEST(map.getSize().y > 0u);
                        for(unsigned id = 1; id <= SIZE_BUTTON; ++id)
                            BOOST_TEST(!doRectsIntersect(map, window.getCtrl<Window>(id)->getDrawRect()));
                    }
                    window.close();
                    WINDOWMANAGER.draw();
                }
            }
        }
    }
};
using MinimapWindowFixture = WindowFixture<64, 48>;

/// The desktop of the game without its world, which needs the textures of the ground
struct DesktopMock : dskGameInterface
{
    explicit DesktopMock(std::shared_ptr<Game> game)
        : dskGameInterface(std::move(game), std::shared_ptr<NWFInfo>(), 0, false)
    {}
    void msgPaintBefore() override { overview::syncWindow(detailedMap, minimap, gwv); }
    void msgPaintAfter() override {}
    using dskGameInterface::msgKeyDown;
};

/// Notes at each frame of the window whether the picture and the frame belong to it
struct Witness : Window
{
    Witness(Window& window, std::vector<bool>& frames) : Window(&window, WITNESS, DrawPoint(0, 0)), frames_(frames) {}

protected:
    void drawImpl() override
    {
        frames_.push_back(getParent()->getCtrl<overview::PictureLayer>(PICTURE)
                          && getParent()->getCtrl<overview::Frame>(FRAME));
    }

private:
    std::vector<bool>& frames_;
};
} // namespace

BOOST_AUTO_TEST_SUITE(MinimapWindowSuite)

BOOST_AUTO_TEST_CASE(TheFrameIsGrabbedAtTheSidesAndBelowButNotInTheMap)
{
    const Rect window(100, 50, 200, 250);
    const Extent frame(10, 12);
    const auto is = [&](const Position& pos, const bool left, const bool right, const bool bottom) {
        const Grip grip = overview::getGrip(window, frame, pos);
        return grip.isLeft == left && grip.isRight == right && grip.isBottom == bottom;
    };
    BOOST_TEST(is(Position(200, 150), false, false, false));
    BOOST_TEST(is(Position(99, 150), false, false, false));
    BOOST_TEST(is(Position(105, 150), true, false, false));
    BOOST_TEST(is(Position(295, 150), false, true, false));
    BOOST_TEST(is(Position(200, 295), false, false, true));
    // Both edges near a corner, along either of them
    BOOST_TEST(is(Position(299, 299), false, true, true));
    BOOST_TEST(is(Position(299, 280), false, true, true));
    BOOST_TEST(is(Position(280, 299), false, true, true));
    BOOST_TEST(is(Position(100, 299), true, false, true));
}

BOOST_AUTO_TEST_CASE(TheWindowFollowsTheEdgeDrawn)
{
    const Extent screen(3000, 3000);
    for(const Measures& measures : {WIDE, TALL})
    {
        for(const unsigned px : {400u, 555u, 900u})
        {
            const unsigned byWidth = overview::getEdge(measures, Grip{false, true, false}, Extent(px, 1), screen, 0);
            BOOST_TEST(std::abs(static_cast<int>(sizeOf(measures, byWidth).x) - static_cast<int>(px)) <= 2);
            const unsigned byHeight = overview::getEdge(measures, Grip{false, false, true}, Extent(1, px), screen, 0);
            BOOST_TEST(std::abs(static_cast<int>(sizeOf(measures, byHeight).y) - static_cast<int>(px)) <= 2);
        }
    }
}

BOOST_AUTO_TEST_CASE(TheWindowIsNeverLargerThanTheScreenNorTooSmall)
{
    const Extent screen(1280, 800);
    for(const Measures& measures : {WIDE, TALL})
    {
        const unsigned edge = overview::limitEdge(measures, 5000, screen, MIN_EDGE);
        const Extent size = sizeOf(measures, edge);
        BOOST_TEST(size.x <= screen.x);
        BOOST_TEST(size.y <= screen.y);
        // It fills the screen in one direction
        BOOST_TEST((size.x + 3 >= screen.x || size.y + 3 >= screen.y));
        BOOST_TEST(overview::limitEdge(measures, 10, screen, MIN_EDGE) == MIN_EDGE);
    }
}

BOOST_FIXTURE_TEST_CASE(TheOriginalWindowWithoutTheSwitch, MinimapWindowFixture)
{
    reg::set(reg::Key::ui_minimap_resize, 0);
    reg::set(reg::Key::ui_minimap_edge_px, 300);
    const Extent original = iwMinimap(minimap, view).getSize();
    IngameWindow& window = open();
    BOOST_TEST(window.getSize() == original);
    BOOST_TEST(!window.getCtrl<overview::Frame>(FRAME));
    const Rect rect = window.getDrawRect();
    drag(window, Position(rect.right - 2, rect.top + 60), Position(rect.right + 100, rect.top + 60));
    BOOST_TEST(window.getSize() == original);
}

BOOST_FIXTURE_TEST_CASE(TheNewLookSwitchedOffGivesTheOriginalWindow, MinimapWindowFixture)
{
    constexpr int KEPT_EDGE = 300;
    const Extent original = iwMinimap(minimap, view).getSize();
    reg::set(reg::Key::ui_minimap_edge_px, KEPT_EDGE);
    IngameWindow& window = open();
    const Extent drawn = window.getSize();
    BOOST_TEST(drawn.x > original.x);
    BOOST_TEST(window.getCtrl<overview::Frame>(FRAME));

    graphicsMod::newLook::setOn(false);
    sync();
    BOOST_TEST(!window.getCtrl<overview::Frame>(FRAME));
    BOOST_TEST(window.getSize() == getOriginalSize(false));
    const Rect rect = window.getDrawRect();
    drag(window, Position(rect.right - 2, rect.top + 60), Position(rect.right + 100, rect.top + 60));
    BOOST_TEST(window.getSize() == rect.getSize());
    BOOST_TEST(reg::value(reg::Key::ui_minimap_edge_px) == KEPT_EDGE);

    // The size drawn comes back with it
    graphicsMod::newLook::setOn(true);
    sync();
    BOOST_TEST(window.getCtrl<overview::Frame>(FRAME));
    BOOST_TEST(window.getSize() == drawn);
}

BOOST_AUTO_TEST_CASE(TheMapNeverReachesTheButtons)
{
    WindowFixture<64, 48>().checkMapBesideTheButtons();
    WindowFixture<32, 128>().checkMapBesideTheButtons();
    WindowFixture<128, 32>().checkMapBesideTheButtons();
}

// Not the original map first and the picture a frame later
BOOST_FIXTURE_TEST_CASE(ThePictureIsInTheWindowFromItsFirstFrame, MinimapWindowFixture)
{
    auto* desktop = static_cast<DesktopMock*>(WINDOWMANAGER.switchTo(std::make_unique<DesktopMock>(game.game)));
    WINDOWMANAGER.draw();
    const KeyEvent mapKey('l');
    for(unsigned i = 0; i < 2; ++i)
    {
        desktop->msgKeyDown(mapKey);
        auto* window = WINDOWMANAGER.findNonModalWindow(CGI_MINIMAP);
        BOOST_TEST_REQUIRE(window);
        std::vector<bool> frames;
        window->addCtrl(std::make_unique<Witness>(*window, frames));
        WINDOWMANAGER.draw();
        BOOST_TEST_REQUIRE(!frames.empty());
        BOOST_TEST(frames.front());
        desktop->msgKeyDown(mapKey);
        WINDOWMANAGER.draw();
        BOOST_TEST(!WINDOWMANAGER.findNonModalWindow(CGI_MINIMAP));
    }
}

BOOST_FIXTURE_TEST_CASE(TheSizeDrawnIsKeptForTheNextWindow, MinimapWindowFixture)
{
    IngameWindow& window = open();
    window.setPos(DrawPoint(50, 40));
    const Rect before = window.getDrawRect();
    constexpr int WIDER_PX = 130;
    drag(window, Position(before.right - 2, before.top + 60), Position(before.right - 2 + WIDER_PX, before.top + 60));
    const Rect after = window.getDrawRect();
    BOOST_TEST(after.getOrigin() == before.getOrigin());
    BOOST_TEST(std::abs(after.right - before.right - WIDER_PX) <= 2);
    BOOST_TEST(after.bottom > before.bottom);
    BOOST_TEST(getSavedSize() > MIN_EDGE);
    // For the next start of the game as well
    BOOST_TEST(SETTINGS.getGraphicsMod().get(reg::Key::ui_minimap_edge_px) == static_cast<int>(getSavedSize()));

    // The mouse has let go
    WINDOWMANAGER.msgMouseMove(MouseCoords(Position(before.right + 300, before.top + 60)));
    BOOST_TEST(window.getSize() == after.getSize());
    window.close();
    WINDOWMANAGER.draw();
    BOOST_TEST(open().getSize() == after.getSize());
}

BOOST_FIXTURE_TEST_CASE(TheRightEdgeStaysWhileTheLeftOneIsDrawn, MinimapWindowFixture)
{
    IngameWindow& window = open();
    window.setPos(DrawPoint(400, 40));
    const Rect before = window.getDrawRect();
    drag(window, Position(before.left + 1, before.top + 60), Position(before.left - 99, before.top + 60));
    const Rect after = window.getDrawRect();
    BOOST_TEST(after.right == before.right);
    BOOST_TEST(after.top == before.top);
    BOOST_TEST(std::abs(before.left - after.left - 100) <= 2);
}

BOOST_FIXTURE_TEST_CASE(AWindowOnTheLowerEdgeGrowsUpwards, MinimapWindowFixture)
{
    const Extent screen = VIDEODRIVER.getRenderSize();
    IngameWindow& window = open();
    window.setPos(DrawPoint(50, static_cast<int>(screen.y)));
    const Rect before = window.getDrawRect();
    drag(window, Position(before.right - 2, before.top + 60), Position(before.right + 98, before.top + 60));
    const Rect after = window.getDrawRect();
    BOOST_TEST(after.bottom == before.bottom);
    BOOST_TEST(after.left == before.left);
    BOOST_TEST(after.top < before.top);
}

BOOST_FIXTURE_TEST_CASE(TheWindowDrawnOutStaysOnTheScreen, MinimapWindowFixture)
{
    const Extent screen = VIDEODRIVER.getRenderSize();
    IngameWindow& window = open();
    window.setPos(DrawPoint(0, 0));
    const Rect before = window.getDrawRect();
    drag(window, Position(before.right - 1, before.bottom - 1), Position(5000, 5000));
    BOOST_TEST(window.getSize().x <= screen.x);
    BOOST_TEST(window.getSize().y <= screen.y);
    BOOST_TEST(window.getDrawRect().top == 0);
    const Rect large = window.getDrawRect();
    drag(window, Position(large.right - 1, large.bottom - 1), Position(0, 0));
    BOOST_TEST(getSavedSize() == MIN_EDGE);
    BOOST_TEST(window.getSize() == getOriginalSize(false));
}

BOOST_FIXTURE_TEST_CASE(TheButtonGoesBackToTheSizesOfTheOriginal, MinimapWindowFixture)
{
    const Extent small = getOriginalSize(false);
    const Extent big = getOriginalSize(true);
    BOOST_TEST_REQUIRE(small.x < big.x);

    IngameWindow& window = open();
    const auto press = [&window] {
        static_cast<Window&>(window).msgButtonClick(SIZE_BUTTON);
        WINDOWMANAGER.draw();
    };
    window.setPos(DrawPoint(0, 0));
    press();
    BOOST_TEST(window.getSize() == big);
    Rect rect = window.getDrawRect();
    drag(window, Position(rect.right - 2, rect.top + 60), Position(rect.right + 60, rect.top + 60));
    BOOST_TEST(getSavedSize() > 0u);
    press();
    BOOST_TEST(window.getSize() == small);
    BOOST_TEST(getSavedSize() == 0u);
    rect = window.getDrawRect();
    drag(window, Position(rect.right - 2, rect.top + 60), Position(rect.right + 20, rect.top + 60));
    press();
    BOOST_TEST(window.getSize() == big);
}

BOOST_FIXTURE_TEST_CASE(AClickOnTheMapGoesToThePlaceAtEverySize, MinimapWindowFixture)
{
    IngameWindow& window = open();
    window.setPos(DrawPoint(0, 0));
    for(const int wider : {0, 77, 200})
    {
        const Rect rect = window.getDrawRect();
        if(wider > 0)
            drag(window, Position(rect.right - 2, rect.top + 60), Position(rect.right - 2 + wider, rect.top + 60));
        const Rect map = window.getCtrl<ctrlIngameMinimap>(0)->getMapDrawArea();
        const unsigned saved = getSavedSize();
        MouseCoords mc(map.getOrigin() + Position(map.getSize()) / 4);
        mc.ldown = true;
        WINDOWMANAGER.msgLeftDown(mc);
        mc.ldown = false;
        WINDOWMANAGER.msgLeftUp(mc);
        BOOST_TEST(getSavedSize() == saved);

        const DrawPoint afterClick = view.getOffset();
        view.moveToMapPt(MapPoint(game.world.getWidth() / 4, game.world.getHeight() / 4));
        const DrawPoint expected = view.getOffset();
        // (a node beside for the rounding of the pixel)
        BOOST_TEST(std::abs(afterClick.x - expected.x) <= 64);
        BOOST_TEST(std::abs(afterClick.y - expected.y) <= 32);
        view.moveToMapPt(MapPoint(0, 0));
    }
}

BOOST_AUTO_TEST_SUITE_END()
