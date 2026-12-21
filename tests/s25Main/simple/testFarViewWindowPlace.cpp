// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PointOutput.h"
#include "graphicsMod/farview/FarViewWindowPlace.h"
#include <boost/test/unit_test.hpp>
#include <ostream>

static std::ostream& operator<<(std::ostream& out, const Rect& rect)
{
    return out << rect.getOrigin() << "+" << rect.getSize();
}

BOOST_TEST_DONT_PRINT_LOG_VALUE(graphicsMod::farView::Grip)

using graphicsMod::farView::Grip;
using graphicsMod::farView::WindowPlace;

namespace {
const Extent SCREEN(1280, 800);
/// A window where nothing moved it, with a heading of 22 under a margin of 10 as the windows of the views have
const Rect STANDARD(Position(300, 200), Extent(300, 400));
const Rect HEADING(Position(332, 210), Extent(258, 22));

Rect getTitleBar(const Rect& frame)
{
    return graphicsMod::farView::getTitleBar(frame, HEADING);
}
} // namespace

BOOST_AUTO_TEST_SUITE(FarViewWindowPlaceSuite)

BOOST_AUTO_TEST_CASE(AWindowMovesByItsTitleBarOnly)
{
    WindowPlace place;
    BOOST_TEST(place.getFrame(SCREEN, STANDARD) == STANDARD);
    const Rect titleBar = getTitleBar(STANDARD);
    BOOST_TEST(titleBar.top == STANDARD.top);
    BOOST_TEST(titleBar.bottom == HEADING.bottom);
    BOOST_TEST(titleBar.getSize().x == STANDARD.getSize().x);

    // Under the title bar the press is for the content of the window
    BOOST_TEST(place.getGrip(STANDARD, titleBar, Position(400, 300)) == Grip::None);
    BOOST_TEST(!place.startDrag(STANDARD, titleBar, Position(400, 300)));
    BOOST_TEST(!place.drag(Position(500, 300), SCREEN));
    BOOST_TEST(place.getFrame(SCREEN, STANDARD) == STANDARD);
    // Off the window nothing at all
    BOOST_TEST(place.getGrip(STANDARD, titleBar, Position(100, 205)) == Grip::None);

    BOOST_TEST(place.startDrag(STANDARD, titleBar, Position(400, 215)));
    BOOST_TEST(place.isDragging());
    BOOST_TEST(place.drag(Position(450, 245), SCREEN));
    const Rect moved(Position(350, 230), STANDARD.getSize());
    BOOST_TEST(place.getFrame(SCREEN, STANDARD) == moved);
    BOOST_TEST(place.stopDrag());
    BOOST_TEST(!place.isDragging());
    BOOST_TEST(!place.stopDrag());
    // It stays where it was let go, also where the window would stand elsewhere without the player
    BOOST_TEST(place.getFrame(SCREEN, Rect(Position(28, 100), STANDARD.getSize())) == moved);

    place.reset();
    BOOST_TEST(place.getFrame(SCREEN, STANDARD) == STANDARD);
}

BOOST_AUTO_TEST_CASE(AWindowStaysOnTheScreenWhenMovedAndWhenTheScreenGetsSmaller)
{
    WindowPlace place;
    BOOST_TEST(place.startDrag(STANDARD, getTitleBar(STANDARD), Position(400, 215)));
    // Far beyond the right and the bottom edge: the window stops at them
    place.drag(Position(5000, 5000), SCREEN);
    BOOST_TEST(place.getFrame(SCREEN, STANDARD) == Rect(Position(980, 400), STANDARD.getSize()));
    // Beyond the top left corner
    place.drag(Position(-5000, -5000), SCREEN);
    BOOST_TEST(place.getFrame(SCREEN, STANDARD) == Rect(Position(0, 0), STANDARD.getSize()));
    place.drag(Position(1300, 715), SCREEN);
    place.stopDrag();
    const Rect atRightBottom(Position(980, 400), STANDARD.getSize());
    BOOST_TEST(place.getFrame(SCREEN, STANDARD) == atRightBottom);

    // A smaller screen pushes it back inside, the larger one again gives the place it was left at
    const Extent small(800, 600);
    BOOST_TEST(place.getFrame(small, STANDARD) == Rect(Position(500, 200), STANDARD.getSize()));
    BOOST_TEST(place.getFrame(SCREEN, STANDARD) == atRightBottom);
    // A window larger than the screen keeps its top left corner on it
    BOOST_TEST(place.getFrame(Extent(200, 300), STANDARD).getOrigin() == Position(0, 0));
}

BOOST_AUTO_TEST_CASE(AResizableWindowDrawsLargerAtItsEdgesAndCornersUpToTheScreenLessTheMargin)
{
    using graphicsMod::farView::getMaximizedFrame;
    WindowPlace place(WindowPlace::Sizing::Resizable);
    const Rect titleBar = getTitleBar(STANDARD);
    const Extent minSize = STANDARD.getSize();
    // The bands along the edges and the squares in the corners grip, inside them the title bar moves
    BOOST_TEST(place.getGrip(STANDARD, titleBar, Position(STANDARD.right - 1, STANDARD.bottom - 1))
               == Grip::BottomRight);
    BOOST_TEST(place.getGrip(STANDARD, titleBar, Position(STANDARD.right - 10, STANDARD.bottom - 10))
               == Grip::BottomRight);
    BOOST_TEST(place.getGrip(STANDARD, titleBar, Position(STANDARD.left + 1, STANDARD.bottom - 2)) == Grip::BottomLeft);
    BOOST_TEST(place.getGrip(STANDARD, titleBar, Position(STANDARD.left + 2, STANDARD.top + 1)) == Grip::TopLeft);
    BOOST_TEST(place.getGrip(STANDARD, titleBar, Position(STANDARD.right - 2, STANDARD.top + 1)) == Grip::TopRight);
    BOOST_TEST(place.getGrip(STANDARD, titleBar, Position(STANDARD.left + 1, 400)) == Grip::Left);
    BOOST_TEST(place.getGrip(STANDARD, titleBar, Position(STANDARD.right - 1, 400)) == Grip::Right);
    BOOST_TEST(place.getGrip(STANDARD, titleBar, Position(400, STANDARD.top + 1)) == Grip::Top);
    BOOST_TEST(place.getGrip(STANDARD, titleBar, Position(400, STANDARD.bottom - 1)) == Grip::Bottom);
    BOOST_TEST(place.getGrip(STANDARD, titleBar, Position(400, STANDARD.top + 15)) == Grip::Move);
    BOOST_TEST(place.getGrip(STANDARD, titleBar, Position(400, 400)) == Grip::None);
    // A fixed window has no grips at its edges
    BOOST_TEST(WindowPlace().getGrip(STANDARD, titleBar, Position(STANDARD.right - 1, STANDARD.bottom - 1))
               == Grip::None);

    // The bottom right corner draws it larger, the top left one stays
    BOOST_TEST(place.startDrag(STANDARD, titleBar, Position(STANDARD.right - 2, STANDARD.bottom - 2), minSize));
    place.drag(Position(STANDARD.right + 98, STANDARD.bottom + 48), SCREEN);
    place.stopDrag();
    const Rect larger(STANDARD.getOrigin(), Extent(400, 450));
    BOOST_TEST(place.getFrame(SCREEN, STANDARD) == larger);
    // Not smaller than the standard size: the left edge dragged to the right stops there
    BOOST_TEST(place.startDrag(larger, titleBar, Position(larger.left + 1, 400), minSize));
    place.drag(Position(larger.left + 500, 400), SCREEN);
    place.stopDrag();
    BOOST_TEST(place.getFrame(SCREEN, STANDARD) == Rect(Position(400, 200), Extent(300, 450)));
    // Not larger than the screen less the margin: the top edge dragged far up stops at the screen
    const Rect atRight = place.getFrame(SCREEN, STANDARD);
    BOOST_TEST(place.startDrag(atRight, titleBar, Position(500, atRight.top + 1), minSize));
    place.drag(Position(500, -5000), SCREEN);
    place.stopDrag();
    BOOST_TEST(place.getFrame(SCREEN, STANDARD) == Rect(Position(400, 0), Extent(300, 650)));
    BOOST_TEST(place.startDrag(Rect(Position(400, 0), Extent(300, 650)), titleBar, Position(401, 300), minSize));
    place.drag(Position(-5000, 300), SCREEN);
    place.stopDrag();
    const Rect atLeft(Position(0, 0), Extent(700, 650));
    BOOST_TEST(place.getFrame(SCREEN, STANDARD) == atLeft);
    BOOST_TEST(place.startDrag(atLeft, titleBar, Position(atLeft.right - 1, 300), minSize));
    place.drag(Position(5000, 300), SCREEN);
    place.stopDrag();
    const unsigned maxWidth = getMaximizedFrame(SCREEN, minSize).getSize().x;
    BOOST_TEST(place.getFrame(SCREEN, STANDARD) == Rect(Position(0, 0), Extent(maxWidth, 650)));

    // A smaller screen makes it smaller, but not below the standard size
    const Extent small(800, 600);
    const Rect onSmall = place.getFrame(small, STANDARD);
    BOOST_TEST(onSmall.getSize() == getMaximizedFrame(small, minSize).getSize());
    BOOST_TEST(onSmall.right <= 800);
    BOOST_TEST(place.getFrame(Extent(200, 300), STANDARD).getSize() == minSize);
}

BOOST_AUTO_TEST_CASE(AMaximizedWindowLeavesAMarginRoundItInTheMiddleOfTheScreen)
{
    using graphicsMod::farView::getMaximizedFrame;
    // 8 % of the width and of the height of the screen free at each edge
    BOOST_TEST(getMaximizedFrame(SCREEN, Extent(0, 0)) == Rect(Position(102, 64), Extent(1076, 672)));
    BOOST_TEST(getMaximizedFrame(Extent(1920, 1080), Extent(0, 0)) == Rect(Position(153, 86), Extent(1614, 908)));
    // At least the smallest size of the window, still in the middle
    BOOST_TEST(getMaximizedFrame(Extent(800, 600), Extent(700, 300)) == Rect(Position(50, 48), Extent(700, 504)));
}

BOOST_AUTO_TEST_CASE(AMaximizedWindowFillsTheScreenLessTheMarginAndSwitchesBackToItsSize)
{
    using graphicsMod::farView::getMaximizedFrame;
    WindowPlace place(WindowPlace::Sizing::Resizable);
    const Rect titleBar = getTitleBar(STANDARD);
    BOOST_TEST(place.startDrag(STANDARD, titleBar, Position(400, 215)));
    place.drag(Position(450, 215), SCREEN);
    place.stopDrag();
    const Rect moved(Position(350, 200), STANDARD.getSize());
    BOOST_TEST(place.getFrame(SCREEN, STANDARD) == moved);

    place.setMaximized(true);
    BOOST_TEST(place.isMaximized());
    const Rect maximized = getMaximizedFrame(SCREEN, STANDARD.getSize());
    BOOST_TEST(place.getFrame(SCREEN, STANDARD) == maximized);
    // It follows the screen
    BOOST_TEST(place.getFrame(Extent(800, 600), STANDARD) == getMaximizedFrame(Extent(800, 600), STANDARD.getSize()));
    // A press on the title bar without a move keeps it maximized (the first click of a double click)
    BOOST_TEST(place.startDrag(maximized, getTitleBar(maximized), Position(400, maximized.top + 5)));
    place.stopDrag();
    BOOST_TEST(place.isMaximized());
    place.setMaximized(false);
    BOOST_TEST(place.getFrame(SCREEN, STANDARD) == moved);

    // Dragging the maximized window goes on from its maximized frame
    place.setMaximized(true);
    BOOST_TEST(
      place.startDrag(maximized, titleBar, Position(maximized.right - 2, maximized.bottom - 2), STANDARD.getSize()));
    place.drag(Position(maximized.right - 102, maximized.bottom - 52), SCREEN);
    place.stopDrag();
    BOOST_TEST(!place.isMaximized());
    BOOST_TEST(place.getFrame(SCREEN, STANDARD) == Rect(maximized.getOrigin(), maximized.getSize() - Extent(100, 50)));

    // A fixed window does not maximize
    WindowPlace fixed;
    fixed.setMaximized(true);
    BOOST_TEST(!fixed.isMaximized());
    BOOST_TEST(fixed.getFrame(SCREEN, STANDARD) == STANDARD);
}

BOOST_AUTO_TEST_SUITE_END()
