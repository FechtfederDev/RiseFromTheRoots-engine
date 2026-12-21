// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/chronicle/Chronicle.h"
#include "graphicsMod/chronicle/ChronicleMenu.h"
#include "graphicsMod/chronicle/ChronicleOutline.h"
#include "gameData/MapConsts.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <cmath>
#include <sstream>
#include <string>

namespace chr = graphicsMod::chronicle;
namespace menu = graphicsMod::chronicleMenu;

namespace {
const char* const SMALL = "rttr-chronicle 1\n"
                          "map 16 12\n"
                          "player 0 Romans 0079db 4 6\n"
                          "end 100\n"
                          "b 0 4 6 0 d\n"
                          "f 0 5 7 +\n"
                          "border 0 2 4 7 4 7 8 2 8\n"
                          "carriers 0 5 7\n"
                          "b 20 8 6 17 s\n"
                          "f 20 9 7 +\n"
                          "r 20 + 0 5 7 6 7 7 7 8 7 9 7\n"
                          "carriers 40 8 7\n"
                          "b 50 8 6 17 d\n"
                          "border 60 1 4 8 4 8 8 1 8\n"
                          "r 70 - 0\n"
                          "f 70 9 7 -\n"
                          "b 80 8 6 17 g\n";

chr::Chronicle parseSmall()
{
    std::istringstream in(SMALL);
    std::optional<chr::Chronicle> c = chr::parse(in);
    BOOST_TEST_REQUIRE(c.has_value());
    return *c;
}
} // namespace

BOOST_AUTO_TEST_SUITE(ChronicleSuite)

BOOST_AUTO_TEST_CASE(ParseReadsTheHeadAndTheRecords)
{
    const chr::Chronicle c = parseSmall();
    BOOST_TEST((c.mapSize == MapExtent(16, 12)));
    BOOST_TEST((c.nation == Nation::Romans));
    BOOST_TEST(c.color == 0x0079dbu);
    BOOST_TEST((c.hq == MapPoint(4, 6)));
    BOOST_TEST(c.endGf == 100u);
    BOOST_TEST(c.borders.size() == 2u);
    BOOST_TEST(c.carriers.size() == 2u);
    BOOST_TEST_REQUIRE(c.roads.size() == 1u);
    BOOST_TEST(c.roads[0].points.size() == 5u);
    BOOST_TEST(c.roads[0].builtGf == 20u);
    BOOST_TEST(c.roads[0].goneGf == 70u);
    // A building is one record from its site to its end
    const auto wood = std::find_if(c.buildings.begin(), c.buildings.end(),
                                   [](const chr::Building& b) { return b.type == BuildingType::Woodcutter; });
    BOOST_TEST_REQUIRE((wood != c.buildings.end()));
    BOOST_TEST(wood->siteGf == 20u);
    BOOST_TEST(wood->doneGf == 50u);
    BOOST_TEST(wood->goneGf == 80u);
    const auto hq = std::find_if(c.buildings.begin(), c.buildings.end(),
                                 [](const chr::Building& b) { return b.type == BuildingType::Headquarters; });
    BOOST_TEST_REQUIRE((hq != c.buildings.end()));
    BOOST_TEST(hq->goneGf == chr::NEVER);
}

BOOST_AUTO_TEST_CASE(ParseRejectsOtherFiles)
{
    for(const char* text : {"", "rttr-chronicle 2\nmap 16 12\n", "something else\n",
                            "rttr-chronicle 1\nmap 16 12\nf 0 20 1 +\n", "rttr-chronicle 1\nmap 16 12\nb 0 4 6 99 d\n"})
    {
        std::istringstream in(text);
        BOOST_TEST(!chr::parse(in).has_value(), text);
    }
}

BOOST_AUTO_TEST_CASE(ParseSkipsRecordsOfOtherKinds)
{
    std::istringstream in(std::string(SMALL) + "water 2 10 14\nnotes 7 x\n");
    const std::optional<chr::Chronicle> c = chr::parse(in);
    BOOST_TEST_REQUIRE(c.has_value());
    const chr::Chronicle small = parseSmall();
    BOOST_TEST(c->buildings.size() == small.buildings.size());
    BOOST_TEST(c->roads.size() == small.roads.size());
    BOOST_TEST(c->borders.size() == small.borders.size());
}

BOOST_AUTO_TEST_CASE(SamplesHoldUntilTheNext)
{
    const chr::Chronicle c = parseSmall();
    BOOST_TEST(chr::findSample(c.borders, 0)->gf == 0u);
    BOOST_TEST(chr::findSample(c.borders, 59)->gf == 0u);
    BOOST_TEST(chr::findSample(c.borders, 60)->gf == 60u);
    BOOST_TEST(chr::findSample(c.borders, 1000)->gf == 60u);
    BOOST_TEST(!chr::findSample({}, 10));
}

BOOST_AUTO_TEST_CASE(CarriersMoveBetweenSamples)
{
    const chr::Chronicle c = parseSmall();
    const PointF start = chr::getWorldPos(MapPoint(5, 7)), end = chr::getWorldPos(MapPoint(8, 7));
    const std::vector<PointF> half = chr::getCarriers(c, 20.f);
    BOOST_TEST_REQUIRE(half.size() == 1u);
    BOOST_TEST(half[0].x > start.x);
    BOOST_TEST(half[0].x < end.x);
    BOOST_TEST(half[0].y == start.y);
    const std::vector<PointF> last = chr::getCarriers(c, 40.f);
    BOOST_TEST_REQUIRE(last.size() == 1u);
    BOOST_TEST(last[0].x == end.x);
}

BOOST_AUTO_TEST_CASE(WorldPositionsShiftOddRows)
{
    BOOST_TEST(chr::getWorldPos(MapPoint(2, 4)).x == 2.f * TR_W);
    BOOST_TEST(chr::getWorldPos(MapPoint(2, 5)).x == 2.f * TR_W + TR_W / 2.f);
    BOOST_TEST(chr::getWorldPos(MapPoint(2, 5)).y == 5.f * TR_H);
}

// A house of a wall and a roof becomes a polygon of few corners around its largest area, small specks are left out
BOOST_AUTO_TEST_CASE(OutlineOfAHouse)
{
    chr::Mask mask;
    mask.width = 20;
    mask.height = 20;
    mask.pixels.assign(mask.width * mask.height, false);
    const auto set = [&](int x, int y) { mask.pixels[y * mask.width + x] = true; };
    for(int y = 10; y < 18; ++y)
        for(int x = 4; x < 16; ++x)
            set(x, y);
    for(int y = 4; y < 10; ++y)
        for(int x = 10 - (y - 4); x < 10 + (y - 4); ++x)
            set(x, y);
    set(0, 0);
    const std::vector<PointF> outline = chr::traceOutline(mask, 1.5f);
    BOOST_TEST(outline.size() >= 5u);
    BOOST_TEST(outline.size() <= 10u);
    for(const PointF& pt : outline)
    {
        BOOST_TEST(pt.x >= 3.f);
        BOOST_TEST(pt.x <= 16.f);
        BOOST_TEST(pt.y >= 3.f);
        BOOST_TEST(pt.y <= 18.f);
    }
    BOOST_TEST(chr::traceOutline(chr::Mask{}, 1.5f).empty());
}

BOOST_AUTO_TEST_CASE(CycleShowsTheChronicleAlone)
{
    const menu::Phase start = menu::getPhase(0.f);
    BOOST_TEST(start.chronicleProgress == 0.f);
    BOOST_TEST(start.chronicleAlpha == 0.f);
    const menu::Phase middle = menu::getPhase(30.f);
    BOOST_TEST(middle.chronicleProgress > 0.4f);
    BOOST_TEST(middle.chronicleProgress < 0.6f);
    BOOST_TEST(middle.chronicleAlpha == 1.f);
    const menu::Phase end = menu::getPhase(menu::getCycleSeconds() - 0.01f);
    BOOST_TEST(end.chronicleProgress == 1.f);
    BOOST_TEST(end.chronicleAlpha < 0.05f);
    // and again
    BOOST_TEST(menu::getPhase(menu::getCycleSeconds()).chronicleProgress == 0.f);
}

BOOST_AUTO_TEST_CASE(SegmentsGrowAndStayInTheRoom)
{
    const chr::Chronicle c = parseSmall();
    const graphicsMod::uiPainter::RectF room(100.f, 50.f, 400.f, 250.f);
    const auto early = menu::getSegments(c, 10.f, room, 1.f, 1.f);
    const auto later = menu::getSegments(c, 60.f, room, 1.f, 1.f);
    BOOST_TEST(!early.empty());
    BOOST_TEST(later.size() > early.size());
    for(const auto& s : later)
    {
        BOOST_TEST(s.a.x >= room.left - 1.f);
        // The full screen layouts may cut off the right edge, the HQ stays at two thirds of the room
        BOOST_TEST(s.a.x <= room.right + 150.f);
        BOOST_TEST(s.b.y >= room.top - 20.f);
        BOOST_TEST(s.b.y <= room.bottom + 1.f);
    }
    BOOST_TEST(menu::getSegments(c, 60.f, room, 0.f, 1.f).empty());
}

BOOST_AUTO_TEST_CASE(HqStaysAtTwoThirdsWhileTheCameraZoomsOut)
{
    const chr::Chronicle c = parseSmall();
    const graphicsMod::uiPainter::RectF room(100.f, 50.f, 400.f, 250.f);
    const float x = room.left + (0.68f * room.getWidth());
    for(const float gf : {10.f, 60.f})
    {
        const auto segments = menu::getSegments(c, gf, room, 1.f, 1.f);
        BOOST_TEST_REQUIRE(!segments.empty());
        // Something drawn at the HQ lies on both sides of the line
        bool isLeft = false, isRight = false;
        for(const auto& s : segments)
        {
            isLeft = isLeft || s.a.x < x;
            isRight = isRight || s.a.x > x;
        }
        BOOST_TEST(isLeft);
        BOOST_TEST(isRight);
    }
}

BOOST_AUTO_TEST_SUITE_END()
