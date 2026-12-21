// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "RttrForeachPt.h"
#include "graphicsMod/terrain/MapView.h"
#include "helpers/EnumRange.h"
#include "world/MapGeometry.h"
#include "gameTypes/Direction.h"
#include "gameData/MapConsts.h"
#include <boost/test/unit_test.hpp>

using graphicsMod::MapDir;
using graphicsMod::MapPt;
using graphicsMod::MapView;

namespace {
MapView makeView(unsigned w, unsigned h)
{
    MapView view;
    view.size = MapPt(static_cast<uint16_t>(w), static_cast<uint16_t>(h));
    return view;
}

bool same(const MapPt a, const MapPoint b)
{
    return a.x == b.x && a.y == b.y;
}
} // namespace

BOOST_AUTO_TEST_SUITE(GraphicsModMapViewSuite)

BOOST_AUTO_TEST_CASE(ConstantsAsTheGame)
{
    BOOST_TEST(MapView::TR_W == TR_W);
    BOOST_TEST(MapView::TR_H == TR_H);
    BOOST_TEST(MapView::HEIGHT_FACTOR == HEIGHT_FACTOR);
    BOOST_TEST(static_cast<unsigned>(MapDir::West) == static_cast<unsigned>(Direction::West));
    BOOST_TEST(static_cast<unsigned>(MapDir::SouthWest) == static_cast<unsigned>(Direction::SouthWest));
}

/// The neighbours of the map view are those of the game on every node, wrapped at the borders of the map (even and odd
/// sizes)
BOOST_AUTO_TEST_CASE(NeighboursAsTheGame)
{
    for(const auto& sz : {MapExtent(8, 6), MapExtent(9, 7), MapExtent(2, 2), MapExtent(13, 10)})
    {
        const MapView view = makeView(sz.x, sz.y);
        RTTR_FOREACH_PT(MapPoint, sz)
        {
            const MapPt node(pt.x, pt.y);
            BOOST_TEST(view.vertexIdx(node) == static_cast<unsigned>(pt.y) * sz.x + pt.x);
            BOOST_TEST(same(view.nodeOf(view.vertexIdx(node)), pt));
            for(const Direction dir : helpers::EnumRange<Direction>{})
            {
                const MapPoint expected = makeMapPoint(::getNeighbour(Position(pt), dir), sz);
                BOOST_TEST(same(view.neighbour(node, static_cast<MapDir>(dir)), expected));
            }
            for(unsigned dir = 0; dir < 12; dir++)
            {
                const MapPoint expected = makeMapPoint(::getNeighbour2(Position(pt), dir), sz);
                BOOST_TEST(same(view.neighbour2(node, dir), expected));
            }
            const Position pos = getNodePos(pt);
            BOOST_TEST(MapView::nodePos(node).x == pos.x);
            BOOST_TEST(MapView::nodePos(node).y == pos.y);
        }
    }
    BOOST_CHECK_THROW(makeView(4, 4).neighbour2(MapPt(0, 0), 12), std::logic_error);
}

/// getNeighbour2 0 and 11 (read by two of the layers) are west of west and west of south-west
BOOST_AUTO_TEST_CASE(SecondNeighboursComposed)
{
    const MapView view = makeView(10, 8);
    for(uint16_t y = 0; y < 8; y++)
    {
        for(uint16_t x = 0; x < 10; x++)
        {
            const MapPt pt(x, y);
            const MapPt w = view.neighbour(pt, MapDir::West);
            BOOST_TEST((view.neighbour2(pt, 0) == view.neighbour(w, MapDir::West)));
            BOOST_TEST((view.neighbour2(pt, 11) == view.neighbour(w, MapDir::SouthWest)));
        }
    }
}

/// The wrap of positions is makeMapPoint, also far outside of the map
BOOST_AUTO_TEST_CASE(WrapAsTheGame)
{
    const MapExtent sz(12, 8);
    const MapView view = makeView(sz.x, sz.y);
    for(int y = -17; y < 20; y += 3)
        for(int x = -25; x < 30; x += 4)
            BOOST_TEST(same(view.wrap(graphicsMod::MapPos(x, y)), makeMapPoint(Position(x, y), sz)));
}

BOOST_AUTO_TEST_SUITE_END()
