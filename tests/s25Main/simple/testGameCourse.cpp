// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PointOutput.h"
#include "graphicsMod/course/CourseMap.h"
#include "graphicsMod/course/CourseStatistics.h"
#include "graphicsMod/course/CourseWindow.h"
#include "graphicsMod/course/GameCourse.h"
#include "rttr/test/TmpFolder.hpp"
#include "s25util/Serializer.h"
#include <boost/filesystem/operations.hpp>
#include <boost/test/unit_test.hpp>
#include <stdexcept>

using namespace graphicsMod::gameCourse;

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
