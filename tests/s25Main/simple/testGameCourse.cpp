// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PointOutput.h"
#include "graphicsMod/course/CourseLand.h"
#include "graphicsMod/course/CourseStatistics.h"
#include "graphicsMod/course/CourseWindow.h"
#include "graphicsMod/course/GameCourse.h"
#include "rttr/test/TmpFolder.hpp"
#include "s25util/Serializer.h"
#include <boost/filesystem/operations.hpp>
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <cstdlib>
#include <stdexcept>

using namespace graphicsMod::gameCourse;
using graphicsMod::uiTokens::Rgba;

namespace {
/// Two players on a map of 4 x 2 nodes: the second one takes the land of the first
Course makeCourse()
{
    Course course;
    course.mapSize = MapExtent(4, 2);
    course.counts.resize(2);
    course.counts[0].built = 3;
    course.counts[1].recruited = 70000;
    course.counts[1].goods[10] = 12;
    course.steps.push_back({100, {{0, 1}, {1, 1}, {3, 2}, {4, 1}}, {{0, 1}, {3, 2}}});
    course.steps.push_back({250, {{1, 2}, {2, 2}}, {{1, 1}}});
    course.steps.push_back({400, {{0, 2}, {4, 0}}, {{0, 0}, {1, 2}}});
    course.endGF = 500;
    return course;
}

constexpr Rgba GROUND(0, 0, 0, 0xff);
constexpr Rgba RED(0xff, 0, 0, 0xff);
constexpr Rgba BLUE(0, 0, 0xff, 0xff);
/// Without the light of land just taken the colours of two times are the same
constexpr unsigned NO_FLASH = 0;

LandFade makeFade(const Course& course)
{
    return LandFade(course.mapSize, std::vector<Rgba>(course.getNumNodes(), GROUND), {RED, BLUE});
}

int getDifference(const Rgba a, const Rgba b)
{
    return std::max({std::abs(a.r - b.r), std::abs(a.g - b.g), std::abs(a.b - b.b)});
}

/// The largest change of a node between two images
int getDifference(const std::vector<Rgba>& a, const std::vector<Rgba>& b)
{
    int difference = 0;
    for(size_t i = 0; i < a.size(); ++i)
        difference = std::max(difference, getDifference(a[i], b[i]));
    return difference;
}

/// The borders as they are, without any that fades
void testBordersOf(const LandFade& fade, const Playback& playback, const MapExtent& mapSize)
{
    const std::vector<BorderPiece> pieces = getBorderPieces(playback.getLand(), mapSize);
    BOOST_TEST_REQUIRE(fade.getBorders().size() == pieces.size());
    for(size_t i = 0; i < pieces.size(); ++i)
    {
        const LandFade::Border& border = fade.getBorders()[i];
        BOOST_TEST(border.strength == 1.f);
        BOOST_TEST(!border.isGone);
        BOOST_TEST(border.piece.place == pieces[i].place);
        BOOST_TEST(border.piece.ownerA == pieces[i].ownerA);
        BOOST_TEST(border.piece.ownerB == pieces[i].ownerB);
    }
}
} // namespace

BOOST_AUTO_TEST_SUITE(GameCourse)

BOOST_AUTO_TEST_CASE(PlaybackShowsEachTimeForwardsAndBackwards)
{
    const Course course = makeCourse();
    Playback playback(course);
    BOOST_TEST(playback.getGF() == 100u);
    playback.seek(249);
    BOOST_TEST(playback.getLandSizes() == (std::vector<unsigned>{3, 1}), boost::test_tools::per_element());
    playback.seek(500);
    BOOST_TEST(playback.getLandSizes() == (std::vector<unsigned>{0, 4}), boost::test_tools::per_element());
    BOOST_TEST(playback.getNumBuildings() == (std::vector<unsigned>{0, 2}), boost::test_tools::per_element());
    BOOST_TEST(playback.getChangeTimes()[0] == 400u);
    playback.seek(250);
    BOOST_TEST(playback.getLandSizes() == (std::vector<unsigned>{2, 3}), boost::test_tools::per_element());
    // Not before the start
    playback.seek(0);
    BOOST_TEST(playback.getGF() == 100u);
}

BOOST_AUTO_TEST_CASE(FileKeepsTheCourse)
{
    const rttr::test::TmpFolder dir;
    const auto path = getFilePath(dir.get() / "my game.sav");
    BOOST_TEST(path == dir.get() / "my game.course");
    Course loaded;
    BOOST_TEST(!loadFile(loaded, path));
    BOOST_TEST_REQUIRE(saveFile(makeCourse(), path));
    BOOST_TEST_REQUIRE(loadFile(loaded, path));
    const Course course = makeCourse();
    BOOST_TEST(loaded.endGF == course.endGF);
    BOOST_TEST((loaded.counts == course.counts));
    BOOST_TEST_REQUIRE(loaded.steps.size() == course.steps.size());
    for(size_t i = 0; i < course.steps.size(); ++i)
    {
        BOOST_TEST(loaded.steps[i].gf == course.steps[i].gf);
        BOOST_TEST((loaded.steps[i].land == course.steps[i].land));
        BOOST_TEST((loaded.steps[i].buildings == course.steps[i].buildings));
    }
}

BOOST_AUTO_TEST_CASE(DamagedFilesAreRefused)
{
    const rttr::test::TmpFolder dir;
    const auto path = dir.get() / "x.course";
    BOOST_TEST_REQUIRE(saveFile(makeCourse(), path));
    const auto size = boost::filesystem::file_size(path);
    Course course;
    course.endGF = 42;
    for(const auto shorter : {size - 1, size / 2, decltype(size)(3), decltype(size)(0)})
    {
        boost::filesystem::resize_file(path, shorter);
        BOOST_TEST(!loadFile(course, path));
    }
    BOOST_TEST(course.endGF == 42u);
    Course outside = makeCourse();
    outside.steps.back().land.push_back({8, 1});
    Serializer ser;
    serialize(outside, ser);
    BOOST_CHECK_THROW(deserialize(ser), std::runtime_error);
}

BOOST_AUTO_TEST_CASE(CurvePeaksAndFalls)
{
    const Course course = makeCourse();
    const LandCurve curve = getLandCurve(course, 5);
    BOOST_TEST_REQUIRE(curve.points.size() == 5u);
    BOOST_TEST(curve.points.back().gf == 500u);
    const auto peaks = getLargestLands(course);
    BOOST_TEST(peaks[0].size == 3u);
    BOOST_TEST(peaks[1].gf == 400u);
    const auto falls = getFallTimes(course);
    BOOST_TEST((falls[0] == std::optional<unsigned>(400u)));
    BOOST_TEST(!falls[1].has_value());
}

BOOST_AUTO_TEST_CASE(BordersRunThroughTheMiddleBetweenNodes)
{
    const MapExtent size(4, 4);
    std::vector<uint8_t> land(16, 1);
    BOOST_TEST(getBorderPieces(land, size).empty());
    // One node inside of the map: one piece in each of the six triangles round it
    land[1 * 4 + 1] = 2;
    BOOST_TEST(getBorderPieces(land, size).size() == 6u);
}

BOOST_AUTO_TEST_CASE(PlacesOfTheBordersAscend)
{
    const MapExtent size(6, 6);
    std::vector<uint8_t> land(36);
    for(size_t i = 0; i < land.size(); ++i)
        land[i] = static_cast<uint8_t>(i * 7 % 4);
    const std::vector<BorderPiece> pieces = getBorderPieces(land, size);
    BOOST_TEST_REQUIRE(pieces.size() > 1u);
    for(size_t i = 1; i < pieces.size(); ++i)
        BOOST_TEST(pieces[i - 1].place < pieces[i].place);
}

BOOST_AUTO_TEST_CASE(LandFadesOverToItsNewOwner)
{
    const Course course = makeCourse();
    Playback playback(course);
    LandFade fade = makeFade(course);
    fade.update(playback, NO_FLASH, 0.f);
    // The beginning does not fade in
    BOOST_TEST(!fade.isFading());
    testBordersOf(fade, playback, course.mapSize);
    const std::vector<Rgba> before = fade.getNodeColors();
    playback.seek(250);
    LandFade other = makeFade(course);
    other.update(playback, NO_FLASH, 1.f);
    const std::vector<Rgba> after = other.getNodeColors();
    const int whole = getDifference(before, after);
    BOOST_TEST_REQUIRE(whole > 50);

    constexpr unsigned NUM_IMAGES = 20;
    std::vector<Rgba> last = before;
    for(unsigned i = 0; i < NUM_IMAGES; ++i)
    {
        BOOST_TEST(fade.update(playback, NO_FLASH, 1.f / NUM_IMAGES));
        // No image is far from the one before it, and none further from the end
        BOOST_TEST(getDifference(last, fade.getNodeColors()) < whole / 5);
        BOOST_TEST(getDifference(fade.getNodeColors(), after) <= getDifference(last, after));
        last = fade.getNodeColors();
    }
    // (the sum of the steps may end just below 1)
    fade.update(playback, NO_FLASH, 0.01f);
    BOOST_TEST(getDifference(fade.getNodeColors(), after) == 0);
    BOOST_TEST(!fade.isFading());
    testBordersOf(fade, playback, course.mapSize);
    BOOST_TEST(!fade.update(playback, NO_FLASH, 0.5f));
}

// Over a picture of the ground: the same as on a ground of one colour, and nothing where nobody owns the land
BOOST_AUTO_TEST_CASE(LandAloneIsALayerOverTheGround)
{
    const Course course = makeCourse();
    Playback playback(course);
    LandFade fade = makeFade(course);
    LandFade layer(course.mapSize, {}, {RED, BLUE});
    for(const unsigned gf : {100u, 250u, 400u})
    {
        playback.seek(gf);
        fade.update(playback, NO_FLASH, 0.5f);
        layer.update(playback, NO_FLASH, 0.5f);
        BOOST_TEST_REQUIRE(layer.getNodeColors().size() == course.getNumNodes());
        // (the ground of the other one is black, rounding twice may differ by one)
        BOOST_TEST(getDifference(fade.getNodeColors(), layer.getNodeColors()) <= 1);
    }
    layer.update(playback, NO_FLASH, 1.f);
    for(unsigned i = 0; i < course.getNumNodes(); ++i)
        BOOST_TEST((layer.getNodeColors()[i].a == 0u) == (playback.getLand()[i] == 0u));
}

BOOST_AUTO_TEST_CASE(LandTakenAgainWhileItFadesDoesNotJump)
{
    const Course course = makeCourse();
    Playback playback(course);
    LandFade fade = makeFade(course);
    fade.update(playback, NO_FLASH, 1.f);
    playback.seek(250);
    fade.update(playback, NO_FLASH, 0.5f);
    const std::vector<Rgba> last = fade.getNodeColors();
    playback.seek(400);
    fade.update(playback, NO_FLASH, 0.f);
    BOOST_TEST(getDifference(last, fade.getNodeColors()) == 0);
    fade.update(playback, NO_FLASH, 1.f);
    testBordersOf(fade, playback, course.mapSize);
}

BOOST_AUTO_TEST_CASE(LandLostAndTakenBackBetweenTwoImagesDoesNotFlashAtOnce)
{
    constexpr unsigned FLASH_LENGTH = 100;
    Course course = makeCourse();
    course.steps.resize(1);
    course.steps.push_back({200, {{0, 2}}, {}});
    course.steps.push_back({210, {{0, 1}}, {}});
    Playback playback(course);
    playback.seek(190);
    LandFade fade = makeFade(course);
    fade.update(playback, FLASH_LENGTH, 1.f);
    const std::vector<Rgba> before = fade.getNodeColors();
    playback.seek(220);
    LandFade other = makeFade(course);
    other.update(playback, FLASH_LENGTH, 1.f);
    const std::vector<Rgba> after = other.getNodeColors();
    const int whole = getDifference(before, after);
    BOOST_TEST_REQUIRE(whole > 50);

    fade.update(playback, FLASH_LENGTH, 0.05f);
    BOOST_TEST(getDifference(before, fade.getNodeColors()) < whole / 5);
    BOOST_TEST(fade.isFading());
    fade.update(playback, FLASH_LENGTH, 1.f);
    BOOST_TEST(getDifference(fade.getNodeColors(), after) == 0);
    BOOST_TEST(!fade.isFading());
}

BOOST_AUTO_TEST_CASE(BuildingsFadeWithTheLand)
{
    const Course course = makeCourse();
    Playback playback(course);
    LandFade fade = makeFade(course);
    fade.update(playback, NO_FLASH, 0.f);
    BOOST_TEST_REQUIRE(fade.getBuildings().size() == 2u);
    for(const LandFade::Building& building : fade.getBuildings())
        BOOST_TEST(building.strength == 1.f);
    // One is gone at node 0, a new one stands at node 1
    playback.seek(400);
    fade.update(playback, NO_FLASH, 0.25f);
    BOOST_TEST_REQUIRE(fade.getBuildings().size() == 3u);
    const LandFade::Building &gone = fade.getBuildings()[0], &built = fade.getBuildings()[1],
                             &kept = fade.getBuildings()[2];
    BOOST_TEST(gone.piece.node == 0u);
    BOOST_TEST(gone.isGone);
    BOOST_TEST(gone.strength == 0.75f);
    BOOST_TEST(built.piece.node == 1u);
    BOOST_TEST(built.piece.owner == 2u);
    BOOST_TEST(built.strength == 0.25f);
    BOOST_TEST(kept.piece.node == 3u);
    BOOST_TEST(kept.strength == 1.f);
    fade.update(playback, NO_FLASH, 1.f);
    BOOST_TEST(fade.getBuildings().size() == 2u);
    BOOST_TEST(!fade.isFading());
}

BOOST_AUTO_TEST_CASE(ATimeChosenIsShownAtOnce)
{
    const Course course = makeCourse();
    Playback playback(course);
    LandFade fade = makeFade(course);
    fade.update(playback, NO_FLASH, 1.f);
    const std::vector<Rgba> start = fade.getNodeColors();
    // Forwards in the middle of a fade
    playback.seek(250);
    fade.update(playback, NO_FLASH, 0.3f);
    BOOST_TEST(fade.isFading());
    fade.update(playback, NO_FLASH, 1.f);
    BOOST_TEST(!fade.isFading());
    testBordersOf(fade, playback, course.mapSize);
    // Backwards, also while the course runs on from there
    playback.seek(100);
    fade.update(playback, NO_FLASH, 0.1f);
    BOOST_TEST(!fade.isFading());
    BOOST_TEST(getDifference(fade.getNodeColors(), start) == 0);
    testBordersOf(fade, playback, course.mapSize);
}

BOOST_AUTO_TEST_CASE(PortraitsKeepTheirProportions)
{
    BOOST_TEST(getPortraitSize(47) == Extent(34, 47));
    BOOST_TEST(getPortraitSize(100) == Extent(34, 47));
    BOOST_TEST(getPortraitSize(16) == Extent(11, 16));
    // A row without any room
    BOOST_TEST(getPortraitSize(-3) == Extent(1, 1));
}

BOOST_AUTO_TEST_CASE(NumbersInGroups)
{
    BOOST_TEST(formatNumber(999) == "999");
    BOOST_TEST(formatNumber(1234567) == "1 234 567");
}

BOOST_AUTO_TEST_CASE(WindowFitsTheScreen)
{
    for(const Extent screen : {Extent(640, 480), Extent(800, 600), Extent(1280, 800), Extent(1536, 864)})
    {
        const Rect content(Position(100, 50), getContentSize(screen));
        BOOST_TEST(content.getSize().y < screen.y);
        for(const float aspect : {1.f, 2.f, 4.f})
        {
            const Layout layout = getLayout(content, aspect);
            BOOST_TEST(layout.map.right <= layout.side.left);
            BOOST_TEST(layout.map.bottom < layout.chart.top);
            BOOST_TEST(layout.chart.bottom <= layout.body.bottom);
            BOOST_TEST(layout.foot.bottom <= content.bottom);
        }
    }
}

BOOST_AUTO_TEST_SUITE_END()
