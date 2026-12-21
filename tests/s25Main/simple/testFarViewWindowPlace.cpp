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

BOOST_AUTO_TEST_SUITE_END()
