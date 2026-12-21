// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/Register.h"
#include "graphicsMod/ui/UiLoadingScreen.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <array>
#include <string>

namespace reg = graphicsMod::reg;
namespace screen = graphicsMod::uiLoadingScreen;
using graphicsMod::uiPainter::RectF;

namespace {
/// The pictures of the loading screens of RttR are 640 x 480
constexpr float PICTURE_ASPECT = 4.f / 3.f;
constexpr float TOLERANCE = 0.01f;

/// Room beside the column of the tree (on the canvas 1680 to 3760 wide, 560 to 1800 high, the right edge kept off a
/// narrower screen) and the left edge of the column at 660 of the canvas: units of 4K with a GUI scale of 210 %,
/// 1080p at 150 %, the Steam Deck at 100 % and the smallest desktop of RttR
struct Display
{
    float width, height;
};
constexpr std::array<Display, 4> DISPLAYS{
  {{3840.f / 2.1f, 2160.f / 2.1f}, {1280.f, 720.f}, {1280.f, 800.f}, {800.f, 600.f}}};
constexpr float CANVAS_HEIGHT = 2160.f;
constexpr float CANVAS_WIDTH = 3840.f;

RectF getRoom(const Display& s, float scale)
{
    const float right = std::min(3760.f * scale, s.width - (CANVAS_WIDTH - 3760.f) * scale);
    return RectF(1680.f * scale, 560.f * scale, right, 1800.f * scale);
}

bool isInside(const RectF& r, const RectF& outer)
{
    return r.left >= outer.left - TOLERANCE && r.right <= outer.right + TOLERANCE && r.top >= outer.top - TOLERANCE
           && r.bottom <= outer.bottom + TOLERANCE;
}

struct Defaults
{
    ~Defaults() { reg::set(reg::Key::ui_loading_screen, reg::entry(reg::Key::ui_loading_screen).defaultValue); }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(UiLoadingScreen, Defaults)

BOOST_AUTO_TEST_CASE(AcceptedAndOnByDefault)
{
    // Shown only with the tree of the new interface and the picture in HD (UiLoadingScreenFallbackSuite)
    const reg::Entry& entry = reg::entry(reg::Key::ui_loading_screen);
    BOOST_TEST(entry.defaultValue == 1);
    BOOST_TEST((entry.status == reg::Status::Accepted));
    BOOST_TEST(std::string(entry.dependsOn) == "ui_menu_tree");
}

BOOST_AUTO_TEST_CASE(ThePercentStaysBelowAHundredUntilTheEnd)
{
    namespace progress = graphicsMod::loadProgress;
    progress::Durations last;
    last.ms = {100.f, 0.f, 0.f, 0.f};
    const progress::Clock::time_point start{};
    progress::Tracker tracker(last, start);
    BOOST_TEST(screen::getPercent(tracker) == 0);
    // All that was expected is done, the world is not yet put together
    tracker.enter(progress::Part::World, start);
    BOOST_TEST(tracker.getFraction() == 1.f);
    BOOST_TEST(screen::getPercent(tracker) == 99);
    tracker.finish(start);
    BOOST_TEST(screen::getPercent(tracker) == 100);
}

BOOST_AUTO_TEST_CASE(ThePercentNeverGoesBack)
{
    namespace progress = graphicsMod::loadProgress;
    const progress::Clock::time_point start{};
    progress::Tracker tracker(progress::getDefaultDurations(), start);
    int last = screen::getPercent(tracker);
    const auto check = [&tracker, &last]() {
        BOOST_TEST(screen::getPercent(tracker) >= last);
        last = screen::getPercent(tracker);
    };
    tracker.enter(progress::Part::Archives, start);
    check();
    tracker.enter(progress::Part::HdTextures, start);
    check();
    // Far more work on HD textures than in the last loading: the share of the part grows, the bar waits
    for(unsigned done = 0; done <= 500000; done += 25000)
    {
        tracker.count(done, 500000);
        check();
    }
    tracker.enter(progress::Part::Packing, start);
    check();
    tracker.enter(progress::Part::World, start);
    check();
    BOOST_TEST(last <= 99);
    tracker.finish(start);
    check();
    BOOST_TEST(last == 100);
}

BOOST_AUTO_TEST_CASE(PictureKeepsItsAspectInTheRoomAndTheBarRunsBelowFromTheColumn)
{
    for(const Display& s : DISPLAYS)
    {
        const float scale = s.height / CANVAS_HEIGHT;
        const RectF room = getRoom(s, scale);
        const float columnLeft = 660.f * scale;
        const screen::Layout layout = screen::getLayout(room, columnLeft, scale, PICTURE_ASPECT);
        BOOST_TEST(layout.picture.getWidth() / layout.picture.getHeight() == PICTURE_ASPECT,
                   boost::test_tools::tolerance(TOLERANCE));
        BOOST_TEST(isInside(layout.picture, room));
        // Large enough to be seen: at least half of the height of the room
        BOOST_TEST(layout.picture.getHeight() >= room.getHeight() / 2.f);
        // The picture stands in the middle of the room
        BOOST_TEST(layout.picture.left - room.left == room.right - layout.picture.right,
                   boost::test_tools::tolerance(TOLERANCE * s.width));
        BOOST_TEST(layout.bar.left == columnLeft);
        BOOST_TEST(layout.bar.right == layout.picture.right);
        BOOST_TEST(layout.bar.bottom == room.bottom);
        BOOST_TEST(layout.bar.top > layout.picture.bottom);
        BOOST_TEST(layout.bar.getHeight() > 0.f);
    }
}

BOOST_AUTO_TEST_CASE(AWidePictureFillsTheWidthOfTheRoom)
{
    const Display& s = DISPLAYS[3];
    const float scale = s.height / CANVAS_HEIGHT;
    const RectF room = getRoom(s, scale);
    const screen::Layout layout = screen::getLayout(room, 0.f, scale, 4.f);
    BOOST_TEST(layout.picture.getWidth() / layout.picture.getHeight() == 4.f, boost::test_tools::tolerance(TOLERANCE));
    BOOST_TEST(isInside(layout.picture, room));
    BOOST_TEST(layout.picture.getWidth() > room.getWidth() * 0.9f);
}

BOOST_AUTO_TEST_CASE(TheLinesOfTheStepsTellThePartOfTheLoading)
{
    using Part = graphicsMod::loadProgress::Part;
    // The name of the map, the map loaded and the chiefs assembled come before the textures
    BOOST_TEST(!screen::getRunningPart(0).has_value());
    BOOST_TEST(!screen::getRunningPart(1).has_value());
    BOOST_TEST((screen::getRunningPart(2) == Part::Archives));
    BOOST_TEST((screen::getRunningPart(3) == Part::World));
    BOOST_TEST(!screen::getRunningPart(4).has_value());
    BOOST_TEST(!screen::isLoaded(3));
    BOOST_TEST(screen::isLoaded(4));
    BOOST_TEST(screen::isLoaded(5));
}

BOOST_AUTO_TEST_SUITE_END()
