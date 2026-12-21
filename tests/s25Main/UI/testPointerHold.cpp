// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Loader.h"
#include "PointOutput.h"
#include "WindowManager.h"
#include "controls/ctrlButton.h"
#include "desktops/Desktop.h"
#include "driver/GuiScale.h"
#include "driver/MouseCoords.h"
#include "driver/PointerHold.h"
#include "drivers/VideoDriverWrapper.h"
#include "ingameWindows/IngameWindow.h"
#include "uiHelper/uiHelpers.hpp"
#include "gameData/const_gui_ids.h"
#include <boost/test/unit_test.hpp>
#include <cstdlib>
#include <optional>
#include <vector>

BOOST_AUTO_TEST_SUITE(PointerHoldSuite)

namespace {
const GuiScale guiScale(210);
const Extent viewSize(1000, 600);
const Position scrollStart(500, 300);

/// Scroll like the game interface does with the smart cursor: use the offset of the reported position to the start,
/// then warp back to it. Returns the offset of each motion of the system pointer by the given screen deltas.
std::vector<Position> scroll(PointerHold& hold, const std::vector<Position>& screenDeltas)
{
    Position screenPos = guiScale.viewToScreen(scrollStart);
    std::vector<Position> offsets;
    for(const Position& delta : screenDeltas)
    {
        screenPos += delta;
        const Position reported =
          hold.isHeld() ? hold.move(screenPos, guiScale, viewSize) : guiScale.screenToView(screenPos);
        offsets.push_back(reported - scrollStart);
        hold.beginMotion(screenPos, true);
        BOOST_TEST(hold.warp(scrollStart));
        hold.endMotion();
        BOOST_TEST(hold.getPos() == scrollStart);
    }
    return offsets;
}

Position sum(const std::vector<Position>& offsets)
{
    Position result(0, 0);
    for(const Position& offset : offsets)
        result += offset;
    return result;
}
} // namespace

BOOST_AUTO_TEST_CASE(WarpsOutsideADragMoveTheSystemPointer)
{
    PointerHold hold;
    // Smart cursor: a click opens a window and puts the pointer onto its button
    BOOST_TEST(!hold.warp(Position(42, 37)));
    // Motion without a held button
    hold.beginMotion(Position(80, 70), false);
    BOOST_TEST(!hold.warp(Position(10, 20)));
    hold.endMotion();
    BOOST_TEST(!hold.isHeld());
}

BOOST_AUTO_TEST_CASE(DragHoldsThePointerAtTheStartUntilRelease)
{
    PointerHold hold;
    const std::vector<Position> towardsSouthEast(40, Position(3, 2));
    const auto offsets = scroll(hold, towardsSouthEast);
    BOOST_TEST(hold.isHeld());
    for(const Position& offset : offsets)
    {
        BOOST_TEST(offset.x >= 0);
        BOOST_TEST(offset.y >= 0);
    }
    // The first motion is reported as is (1053 x 632 screen pixels are 501 x 301 view pixels), the held 39 add
    // 117 x 78 screen pixels, which are 55.7 x 37.1 view pixels
    BOOST_TEST(sum(offsets) == Position(56, 38));
    // A motion of zero, e.g. the echo of a warp, does not move the reported position
    BOOST_TEST(hold.move(guiScale.viewToScreen(scrollStart) + Position(120, 80), guiScale, viewSize) == scrollStart);
    BOOST_TEST(hold.release() == scrollStart);
    BOOST_TEST(!hold.isHeld());
}

BOOST_AUTO_TEST_CASE(MotionSmallerThanAViewPixelIsKept)
{
    PointerHold hold;
    const std::vector<Position> slowly(23, Position(1, -1));
    BOOST_TEST(sum(scroll(hold, slowly)) == Position(10, -10));
}

BOOST_AUTO_TEST_CASE(MotionIsTheSameInAllDirections)
{
    PointerHold holdSouthEast, holdNorthWest;
    const std::vector<Position> towardsSouthEast(25, Position(2, 3));
    const std::vector<Position> towardsNorthWest(25, Position(-2, -3));
    BOOST_TEST(sum(scroll(holdNorthWest, towardsNorthWest)) == -sum(scroll(holdSouthEast, towardsSouthEast)));
}

BOOST_AUTO_TEST_CASE(WarpWhileHeldMovesTheReleasePosition)
{
    PointerHold hold;
    scroll(hold, {Position(4, 4)});
    // E.g. a window opened by a key puts the pointer onto its button during the drag
    BOOST_TEST(hold.warp(Position(42, 37)));
    BOOST_TEST(hold.release() == Position(42, 37));
}

BOOST_AUTO_TEST_CASE(PositionStaysInsideTheView)
{
    PointerHold hold;
    hold.beginMotion(Position(0, 0), true);
    BOOST_TEST_REQUIRE(hold.warp(scrollStart));
    hold.endMotion();
    BOOST_TEST(hold.move(Position(-5000, 100), guiScale, viewSize) == Position(0, 347));
    BOOST_TEST(hold.move(Position(5000, 5000), guiScale, viewSize) == Position(999, 599));
}

namespace {
/// How the system pointer reacts to a warp of the held pointer back to the center of the window
enum class WarpLanding
{
    WithEcho,         ///< At once, reporting the target
    WithEchoOffByOne, ///< At once, a pixel off the target due to rounding of the scale
    WithLateEcho,     ///< After some motion relative to the old position, then reporting the target
    WithoutEcho,      ///< At once, the next motion is relative to the target
    WithEchoThenLate, ///< Reporting the target at once, then some motion relative to the old position (Wayland)
    Never             ///< The system pointer stays where it is
};

/// The view in screen pixels
const Extent windowSize(2100, 1260);

/// Scroll with the smart cursor like scroll(), the system pointer moved by the hand and kept inside the window,
/// warped back to the center by the pointer hold as given by landing
std::vector<Position> scrollAcrossTheEdge(PointerHold& hold, const Position handStep, const unsigned numSteps,
                                          const WarpLanding landing)
{
    Position screenPos = guiScale.viewToScreen(scrollStart);
    std::optional<Position> landingPos;
    unsigned numLateMotions = 0;
    std::vector<Position> offsets;
    const auto report = [&](const Position pos) {
        const Position reported = hold.isHeld() ? hold.move(pos, guiScale, viewSize) : guiScale.screenToView(pos);
        offsets.push_back(reported - scrollStart);
        hold.beginMotion(pos, true);
        BOOST_TEST(hold.warp(scrollStart));
        hold.endMotion();
        return hold.recenter(windowSize);
    };
    for(unsigned i = 0; i < numSteps; i++)
    {
        screenPos = elMin(elMax(screenPos + handStep, Position(0, 0)), Position(windowSize) - Position(1, 1));
        const auto target = report(screenPos);
        if(numLateMotions > 0u && --numLateMotions == 0u)
        {
            screenPos = *landingPos;
            if(landing == WarpLanding::WithLateEcho)
                BOOST_TEST(!report(screenPos));
        }
        if(!target || landing == WarpLanding::Never)
            continue;
        // Back to at most an eighth of the window size from the center, never exactly onto it (SDL 3 emulates
        // repeated warps to the center by relative mouse mode)
        const Position fromCenter = *target - Position(windowSize / 2u);
        BOOST_TEST(std::abs(fromCenter.x) <= static_cast<int>(windowSize.x / 8u));
        BOOST_TEST(std::abs(fromCenter.y) <= static_cast<int>(windowSize.y / 8u));
        BOOST_TEST(fromCenter != Position(0, 0));
        landingPos = *target;
        switch(landing)
        {
            case WarpLanding::WithEchoOffByOne: landingPos = *target + Position(1, -1); [[fallthrough]];
            case WarpLanding::WithEcho:
                screenPos = *landingPos;
                BOOST_TEST(!report(screenPos));
                break;
            case WarpLanding::WithoutEcho: screenPos = *landingPos; break;
            case WarpLanding::WithEchoThenLate: BOOST_TEST(!report(*landingPos)); [[fallthrough]];
            case WarpLanding::WithLateEcho: numLateMotions = 3; break;
            case WarpLanding::Never: break;
        }
    }
    return offsets;
}

bool isAlong(const Position offset, const Position direction)
{
    return offset.x * direction.x >= 0 && offset.y * direction.y >= 0;
}
} // namespace

BOOST_AUTO_TEST_CASE(DragDoesNotEndAtTheEdgeOfTheWindow)
{
    const std::vector<Position> directions{Position(7, 5), Position(-7, -5), Position(7, -5), Position(-7, 5)};
    const std::vector<WarpLanding> landings{WarpLanding::WithEcho, WarpLanding::WithEchoOffByOne,
                                            WarpLanding::WithLateEcho, WarpLanding::WithoutEcho,
                                            WarpLanding::WithEchoThenLate};
    // 400 steps of the hand move the pointer 2800 x 2000 screen pixels, more than the window of 2100 x 1260 and
    // across its edge several times. That is 1333.3 x 952.4 view pixels.
    constexpr unsigned numSteps = 400;
    for(const Position& direction : directions)
    {
        for(const WarpLanding landing : landings)
        {
            BOOST_TEST_CONTEXT("direction " << direction << ", landing " << static_cast<int>(landing))
            {
                PointerHold hold;
                const auto offsets = scrollAcrossTheEdge(hold, direction, numSteps, landing);
                for(const Position& offset : offsets)
                    BOOST_TEST(isAlong(offset, direction));
                const Position expected = guiScale.screenToView(direction * static_cast<int>(numSteps));
                const Position scrolled = sum(offsets);
                BOOST_TEST(std::abs(scrolled.x - expected.x) <= 1);
                BOOST_TEST(std::abs(scrolled.y - expected.y) <= 1);
                // Releasing puts the cursor back to where the drag started
                BOOST_TEST(hold.release() == scrollStart);
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(FastDragLosesNoMotion)
{
    const std::vector<WarpLanding> landings{WarpLanding::WithEcho, WarpLanding::WithEchoOffByOne,
                                            WarpLanding::WithLateEcho, WarpLanding::WithoutEcho,
                                            WarpLanding::WithEchoThenLate};
    // Up to 150 x 95 screen pixels per motion, a fast swipe with few motions per second. Each swipe moves the hand
    // about 6000 x 3800 screen pixels, so the held pointer is warped back to the center many times
    for(const Position& step : {Position(40, 25), Position(97, 61), Position(150, 95)})
    {
        const auto numSteps = static_cast<unsigned>(6000 / step.x);
        for(const Position& direction : {step, -step, Position(step.x, -step.y), Position(-step.x, step.y)})
        {
            for(const WarpLanding landing : landings)
            {
                BOOST_TEST_CONTEXT("step " << direction << ", landing " << static_cast<int>(landing))
                {
                    PointerHold hold;
                    const auto offsets = scrollAcrossTheEdge(hold, direction, numSteps, landing);
                    for(const Position& offset : offsets)
                        BOOST_TEST(isAlong(offset, direction));
                    const Position expected = guiScale.screenToView(direction * static_cast<int>(numSteps));
                    const Position scrolled = sum(offsets);
                    BOOST_TEST(std::abs(scrolled.x - expected.x) <= 1);
                    BOOST_TEST(std::abs(scrolled.y - expected.y) <= 1);
                    BOOST_TEST(hold.release() == scrollStart);
                }
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(WarpThatDoesNotLandDoesNotJump)
{
    PointerHold hold;
    const auto offsets = scrollAcrossTheEdge(hold, Position(7, 5), 400, WarpLanding::Never);
    for(const Position& offset : offsets)
        BOOST_TEST(isAlong(offset, Position(7, 5)));
    // Scrolling ends at the edge of the window as without the warp: 1049 x 629 screen pixels to it
    const Position expected = guiScale.screenToView(Position(1049, 629));
    BOOST_TEST(std::abs(sum(offsets).x - expected.x) <= 1);
    BOOST_TEST(std::abs(sum(offsets).y - expected.y) <= 1);
}

BOOST_AUTO_TEST_CASE(WarpToTheOtherSideOfTheCenter)
{
    PointerHold hold;
    const Position center(windowSize / 2u);
    hold.beginMotion(center, true);
    BOOST_TEST(!hold.recenter(windowSize));
    BOOST_TEST_REQUIRE(hold.warp(scrollStart));
    hold.endMotion();
    BOOST_TEST(!hold.recenter(windowSize));
    // Up to an eighth of the window size from the center (262 x 157 screen pixels) there is no warp
    hold.move(center + Position(262, -157), guiScale, viewSize);
    BOOST_TEST(!hold.recenter(windowSize));
    // Beyond it the coordinate out of range is mirrored to the other side of the center (4 pixels inside the range,
    // so an echo off by rounding does not warp again), the other one is kept
    hold.move(center + Position(263, -157), guiScale, viewSize);
    auto target = hold.recenter(windowSize);
    BOOST_TEST_REQUIRE(target.has_value());
    BOOST_TEST(*target == center + Position(-258, -157));
    hold.release();
    BOOST_TEST(!hold.recenter(windowSize));
    hold.beginMotion(center, true);
    BOOST_TEST_REQUIRE(hold.warp(scrollStart));
    hold.endMotion();
    hold.move(Position(10, 10), guiScale, viewSize);
    target = hold.recenter(windowSize);
    BOOST_TEST_REQUIRE(target.has_value());
    BOOST_TEST(*target == center + Position(258, 153));
}

namespace {
struct EmptyDesktop : Desktop
{
    EmptyDesktop() : Desktop(nullptr) {}
};

/// Window putting the pointer onto its button when opened, like the smart cursor does
struct WindowWithDefaultButton : IngameWindow
{
    unsigned& numClicks_;
    explicit WindowWithDefaultButton(unsigned& numClicks)
        : IngameWindow(CGI_VICTORY, IngameWindow::posCenter, Extent(240, 140), "Test", nullptr), numClicks_(numClicks)
    {
        const auto* bt = addTextButton(0, DrawPoint(50, 60), Extent(140, 20), TextureColor::Grey, "Ok", NormalFont);
        VIDEODRIVER.setMousePos(bt->getDrawPos() + DrawPoint(bt->getSize() / 2u));
    }
    void msgButtonClick(unsigned /*ctrl_id*/) override { ++numClicks_; }
};
} // namespace

BOOST_FIXTURE_TEST_CASE(ReleaseOfTheClickOpeningAWindowPressesNoButton, uiHelper::Fixture)
{
    WINDOWMANAGER.switchTo(std::make_unique<EmptyDesktop>());
    WINDOWMANAGER.draw();
    MouseCoords mouse(Position(10, 10));
    mouse.ldown = true;
    WINDOWMANAGER.msgLeftDown(mouse);
    unsigned numClicks = 0;
    WINDOWMANAGER.show(std::make_unique<WindowWithDefaultButton>(numClicks), true);
    WINDOWMANAGER.draw();
    // The pointer is on the button, the release of the opening click does not press it
    const Position buttonPos = VIDEODRIVER.getMousePos();
    BOOST_TEST(buttonPos != mouse.pos);
    mouse.pos = buttonPos;
    mouse.ldown = false;
    WINDOWMANAGER.msgLeftUp(mouse);
    BOOST_TEST(numClicks == 0u);
    // A new click does
    mouse.ldown = true;
    WINDOWMANAGER.msgLeftDown(mouse);
    mouse.ldown = false;
    WINDOWMANAGER.msgLeftUp(mouse);
    BOOST_TEST(numClicks == 1u);
}

BOOST_AUTO_TEST_SUITE_END()
