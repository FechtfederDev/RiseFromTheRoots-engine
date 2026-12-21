// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/terrain/GroundOccupancy.h"
#include <boost/test/unit_test.hpp>

using graphicsMod::GroundOccupancy;

BOOST_AUTO_TEST_SUITE(GroundOccupancySuite)

BOOST_AUTO_TEST_CASE(NewNodesAtOnceThenEveryFewFrames)
{
    constexpr unsigned numNodes = 16;
    GroundOccupancy occupancy;
    occupancy.beginFrame(numNodes, false);
    // Unknown nodes are due at once, and at most once in a frame
    for(unsigned node = 0; node < numNodes; node++)
    {
        BOOST_TEST(occupancy.isDue(node));
        occupancy.set(node, node % 3 == 0, false, graphicsMod::tallGrass::Obstacle::None);
        BOOST_TEST(!occupancy.isDue(node));
        BOOST_TEST(occupancy.get(node).known);
        BOOST_TEST(occupancy.get(node).occupied == (node % 3 == 0));
    }
    // Then each node once in REFRESH_FRAMES frames
    std::vector<unsigned> asked(numNodes, 0);
    for(unsigned frame = 0; frame < 4 * GroundOccupancy::REFRESH_FRAMES; frame++)
    {
        occupancy.beginFrame(numNodes, false);
        for(unsigned node = 0; node < numNodes; node++)
        {
            if(!occupancy.isDue(node))
                continue;
            asked[node]++;
            occupancy.set(node, false, false, graphicsMod::tallGrass::Obstacle::None);
            BOOST_TEST(!occupancy.isDue(node));
        }
    }
    for(unsigned node = 0; node < numNodes; node++)
        BOOST_TEST(asked[node] == 4u);
}

BOOST_AUTO_TEST_CASE(CaptureModeAsksEveryNodeInEveryFrame)
{
    GroundOccupancy occupancy;
    for(unsigned frame = 0; frame < 3; frame++)
    {
        occupancy.beginFrame(8, true);
        for(unsigned node = 0; node < 8; node++)
        {
            BOOST_TEST(occupancy.isDue(node));
            occupancy.set(node, true, true, graphicsMod::tallGrass::Obstacle::Tree);
            BOOST_TEST(!occupancy.isDue(node));
        }
    }
    BOOST_TEST(occupancy.get(5).onlyStone);
    BOOST_TEST((occupancy.get(5).obstacle == graphicsMod::tallGrass::Obstacle::Tree));
    // Another size of the map: nothing is known
    occupancy.beginFrame(4, false);
    BOOST_TEST(!occupancy.get(3).known);
    BOOST_TEST(occupancy.isDue(3));
}

BOOST_AUTO_TEST_SUITE_END()
