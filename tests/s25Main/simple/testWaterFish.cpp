// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/WaterFish.h"
#include <boost/test/unit_test.hpp>
#include <cmath>
#include <vector>

using namespace graphicsMod::waterFish;

BOOST_AUTO_TEST_SUITE(WaterFishSuite)

namespace {
/// Share of the samples (nodes and times) that show a fish, and the most fish of one node
std::pair<double, size_t> sample(Water kind, unsigned amount, const PointF* neighbour = nullptr)
{
    unsigned shown = 0, total = 0;
    size_t most = 0;
    std::vector<Fish> fish;
    for(MapCoord x = 0; x < 200; x++)
    {
        for(double t = 0; t < 600; t += 3.7)
        {
            fish.clear();
            getNodeFish(fish, kind, amount, MapPoint(x, 7), PointF(100, 50), neighbour, t);
            shown += fish.empty() ? 0 : 1;
            most = std::max(most, fish.size());
            total++;
        }
    }
    return {static_cast<double>(shown) / total, most};
}
} // namespace

BOOST_AUTO_TEST_CASE(NoFishWithoutFish)
{
    // A node without fish at the shore never shows one, nor land
    BOOST_TEST(sample(Water::Shore, 0).first == 0.);
    BOOST_TEST(sample(Water::None, 4).first == 0.);
}

BOOST_AUTO_TEST_CASE(FewFishMoreWithMoreFish)
{
    const auto one = sample(Water::Shore, 1);
    const auto four = sample(Water::Shore, 4);
    BOOST_TEST(one.first > 0.);
    BOOST_TEST(four.first > one.first);
    // Sparse: mostly no fish on a node, at most a small group
    BOOST_TEST(four.first < 0.35);
    BOOST_TEST(four.second <= 3u);
    BOOST_TEST(one.second <= 2u);
    // Open water: rare, single, whatever the resource
    const auto open = sample(Water::Open, 0);
    BOOST_TEST(open.first > 0.);
    BOOST_TEST(open.first < four.first);
    BOOST_TEST(open.second == 1u);
}

BOOST_AUTO_TEST_CASE(FishStayAtTheirNodeOrSwimToTheNeighbour)
{
    const PointF home(100, 50), neighbour(156, 50);
    std::vector<Fish> fish;
    for(MapCoord x = 0; x < 60; x++)
    {
        for(double t = 0; t < 300; t += 1.3)
        {
            fish.clear();
            getNodeFish(fish, Water::Shore, 4, MapPoint(x, 3), home, &neighbour, t);
            for(const Fish& f : fish)
            {
                BOOST_TEST(f.opacity > 0.f);
                BOOST_TEST(f.opacity <= SHORE_OPACITY);
                // Around the node (loop and group) or on the way to the neighbour, never beyond it
                BOOST_TEST(f.pos.x >= home.x - 13.f);
                BOOST_TEST(f.pos.x <= neighbour.x + 13.f);
                BOOST_TEST(std::abs(f.pos.y - home.y) <= 8.f);
            }
        }
    }
}

BOOST_AUTO_TEST_CASE(SameNodeAndTimeSameFish)
{
    std::vector<Fish> a, b;
    for(double t = 0; t < 400; t += 2.1)
    {
        getNodeFish(a, Water::Shore, 3, MapPoint(5, 9), PointF(0, 0), nullptr, t);
        getNodeFish(b, Water::Shore, 3, MapPoint(5, 9), PointF(0, 0), nullptr, t);
    }
    BOOST_TEST_REQUIRE(a.size() == b.size());
    for(size_t i = 0; i < a.size(); i++)
    {
        BOOST_TEST(a[i].pos.x == b[i].pos.x);
        BOOST_TEST(a[i].pos.y == b[i].pos.y);
        BOOST_TEST(a[i].heading == b[i].heading);
    }
}

BOOST_AUTO_TEST_CASE(Level2MoreOpenFishAndRareWhales)
{
    // Level 1 is unchanged: Deep behaves like Open and shows no whale
    std::vector<Fish> fish;
    unsigned open1 = 0, open2 = 0, whales = 0, monsters = 0, total = 0;
    for(MapCoord x = 0; x < 250; x++)
    {
        for(double t = 0; t < 4000; t += 11.3)
        {
            fish.clear();
            getNodeFish(fish, Water::Open, 0, MapPoint(x, 7), PointF(0, 0), nullptr, t, 1);
            open1 += fish.empty() ? 0 : 1;
            fish.clear();
            getNodeFish(fish, Water::Deep, 0, MapPoint(x, 7), PointF(0, 0), nullptr, t, 1);
            for(const Fish& f : fish)
                BOOST_TEST((f.shape == Shape::Fish));
            fish.clear();
            getNodeFish(fish, Water::Deep, 0, MapPoint(x, 7), PointF(0, 0), nullptr, t, 2);
            for(const Fish& f : fish)
            {
                whales += f.shape == Shape::Whale;
                monsters += f.shape == Shape::Monster;
                open2 += f.shape == Shape::Fish;
            }
            total++;
        }
    }
    BOOST_TEST(open2 > open1 * 1.3);
    BOOST_TEST(open2 < open1 * 1.8);
    BOOST_TEST(whales > 0u);
    BOOST_TEST(whales + monsters < open2 / 8u);
    BOOST_TEST(monsters < whales);
}

BOOST_AUTO_TEST_SUITE_END()
