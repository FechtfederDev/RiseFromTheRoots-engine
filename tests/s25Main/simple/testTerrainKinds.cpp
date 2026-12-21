// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/terrain/TerrainKinds.h"
#include <boost/test/unit_test.hpp>
#include <set>

using graphicsMod::MapEdgeType;
using graphicsMod::MapIdx;
using graphicsMod::MapTerrain;
using graphicsMod::MapView;
using graphicsMod::terrainKinds::getEdgeLook;

namespace {
using Terrain = MapIdx<MapTerrain>;
using Edge = MapIdx<MapEdgeType>;

/// Terrains with these edge types, in this order
MapView makeView(const std::vector<uint8_t>& edgeTypes)
{
    MapView view;
    for(const uint8_t edge : edgeTypes)
    {
        MapTerrain terrain;
        terrain.edgeType = Edge(edge);
        view.terrains.push_back(terrain);
    }
    return view;
}

auto isIn(const std::set<uint8_t>& terrains)
{
    return [terrains](Terrain t) { return terrains.count(t.value) > 0; };
}
} // namespace

BOOST_AUTO_TEST_SUITE(TerrainKindsSuite)

/// The edges of an edge type take the first drawn terrain of it, its HD ground only when every drawn terrain of the
/// edge type has one; terrains not drawn count for neither
BOOST_AUTO_TEST_CASE(EdgesTakeTheHdGroundOnlyWhenAllTheirTerrainsHaveIt)
{
    const MapView view = makeView({0, 1, 0, 0});
    const auto all = isIn({0, 1, 2, 3});

    const auto withHd = getEdgeLook(view, Edge(0), isIn({0, 1, 2}), isIn({0, 2}));
    BOOST_TEST_REQUIRE(withHd.has_value());
    BOOST_TEST(withHd->terrain.value == 0u);
    BOOST_TEST(withHd->isHd);

    const auto oneWithout = getEdgeLook(view, Edge(0), all, isIn({0, 2}));
    BOOST_TEST_REQUIRE(oneWithout.has_value());
    BOOST_TEST(oneWithout->terrain.value == 0u);
    BOOST_TEST(!oneWithout->isHd);

    const auto firstNotDrawn = getEdgeLook(view, Edge(0), isIn({2, 3}), isIn({2, 3}));
    BOOST_TEST_REQUIRE(firstNotDrawn.has_value());
    BOOST_TEST(firstNotDrawn->terrain.value == 2u);
    BOOST_TEST(firstNotDrawn->isHd);

    BOOST_TEST(!getEdgeLook(view, Edge(2), all, all).has_value());
    BOOST_TEST(!getEdgeLook(view, Edge(1), isIn({0, 2}), all).has_value());
}

BOOST_AUTO_TEST_SUITE_END()
