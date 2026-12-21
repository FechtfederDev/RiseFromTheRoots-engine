// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "figures/nofFarmhand.h"
#include "graphicsMod/farview/FarViewWorkshops.h"
#include "helpers/EnumRange.h"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/WorldFixture.h"
#include "nodeObjs/noGrainfield.h"
#include "nodeObjs/noGranite.h"
#include "nodeObjs/noTree.h"
#include "gameTypes/GO_Type.h"
#include "gameData/GameConsts.h"
#include "gameData/JobConsts.h"
#include <boost/test/unit_test.hpp>
#include <vector>

namespace workshops = graphicsMod::farView::workshops;
using WorkResource = workshops::Resource;

namespace {
/// Two players far enough apart for the work areas round each headquarters
using AreasFixture = WorldFixture<CreateEmptyWorld, 2, 40, 40>;

constexpr unsigned char OAK = 0;
constexpr unsigned char PINEAPPLE = 5;
constexpr unsigned char GROWN = 3;
constexpr unsigned char YOUNG = 1;
constexpr unsigned VIEWER = 0;

template<class T>
T& place(GameWorld& world, const MapPoint pt, T* object)
{
    world.destroyNO(pt, false);
    world.setNO(pt, object);
    return *object;
}
} // namespace

BOOST_AUTO_TEST_SUITE(FarViewWorkshopsAreasSuite)

BOOST_AUTO_TEST_CASE(TheWorkshopsWorkingOutsideUseTheirResources)
{
    BOOST_TEST((workshops::getResource(BuildingType::Woodcutter) == WorkResource::Trees));
    BOOST_TEST((workshops::getResource(BuildingType::Forester) == WorkResource::YoungTrees));
    BOOST_TEST((workshops::getResource(BuildingType::Quarry) == WorkResource::Granite));
    BOOST_TEST((workshops::getResource(BuildingType::Fishery) == WorkResource::Water));
    BOOST_TEST((workshops::getResource(BuildingType::Hunter) == WorkResource::Game));
    BOOST_TEST((workshops::getResource(BuildingType::Farm) == WorkResource::Grain));
    BOOST_TEST((workshops::getResource(BuildingType::Vineyard) == WorkResource::Grapes));
    // Those working in their building, the mines included, have no work area
    for(const BuildingType type : {BuildingType::Sawmill, BuildingType::Mill, BuildingType::Bakery,
                                   BuildingType::GoldMine, BuildingType::Well, BuildingType::Barracks})
        BOOST_TEST(!workshops::getResource(type));
}

BOOST_FIXTURE_TEST_CASE(TheAreasHaveTheRadiiOfTheWorkersOfTheGame, AreasFixture)
{
    const GlobalGameSettings& ggs = world.getGGS();
    BOOST_TEST(workshops::getWorkRadius(ggs, BuildingType::Woodcutter)
               == nofFarmhand::getWorkRadius(ggs, Job::Woodcutter));
    BOOST_TEST(workshops::getWorkRadius(ggs, BuildingType::Quarry) == nofFarmhand::getWorkRadius(ggs, Job::Stonemason));
    BOOST_TEST(workshops::getWorkRadius(ggs, BuildingType::Fishery) == nofFarmhand::getWorkRadius(ggs, Job::Fisher));
    BOOST_TEST(workshops::getWorkRadius(ggs, BuildingType::Farm) == nofFarmhand::getWorkRadius(ggs, Job::Farmer));
    BOOST_TEST(workshops::getWorkRadius(ggs, BuildingType::Hunter) == ANIMAL_RADIUS);
    for(const BuildingType type : helpers::enumRange<BuildingType>())
    {
        if(workshops::getResource(type))
            BOOST_TEST(workshops::getWorkRadius(ggs, type) > 0u);
    }
}

BOOST_FIXTURE_TEST_CASE(OnlyTheResourcesOfAnAreaOnTheOwnLandAreLit, AreasFixture)
{
    const MapPoint hq = world.getPlayer(VIEWER).getHQPos();
    const MapPoint woodcutter = world.makeMapPoint(hq + Position(4, 0));
    const unsigned radius = workshops::getWorkRadius(world.getGGS(), BuildingType::Woodcutter);
    const std::vector<workshops::WorkArea> areas = {{woodcutter, radius, WorkResource::Trees}};

    const MapPoint near = world.makeMapPoint(woodcutter + Position(1, 1));
    BOOST_TEST_REQUIRE(world.getNode(near).owner == VIEWER + 1u);
    const noTree& oak = place(world, near, new noTree(near, OAK, GROWN));
    BOOST_TEST(workshops::isLitIn(world, VIEWER, areas, near, oak));
    // A tree still growing is the forester's, a pineapple gives no wood
    const noTree& young = place(world, near, new noTree(near, OAK, YOUNG));
    BOOST_TEST(!workshops::isLitIn(world, VIEWER, areas, near, young));
    BOOST_TEST(workshops::isLitIn(world, VIEWER, {{woodcutter, radius, WorkResource::YoungTrees}}, near, young));
    const noTree& pineapple = place(world, near, new noTree(near, PINEAPPLE, GROWN));
    BOOST_TEST(!workshops::isLitIn(world, VIEWER, areas, near, pineapple));
    // Granite and fields only in the areas of their kinds
    const noGranite& granite = place(world, near, new noGranite(GraniteType::One, 5));
    BOOST_TEST(!workshops::isLitIn(world, VIEWER, areas, near, granite));
    BOOST_TEST(workshops::isLitIn(world, VIEWER, {{woodcutter, radius, WorkResource::Granite}}, near, granite));
    const noGrainfield& field = place(world, near, new noGrainfield(near));
    BOOST_TEST(workshops::isLitIn(world, VIEWER, {{woodcutter, 2, WorkResource::Grain}}, near, field));

    // Beyond the radius nothing
    MapPoint far = woodcutter;
    for(unsigned i = 0; i <= radius; i++)
        far = world.getNeighbour(far, Direction::East);
    BOOST_TEST_REQUIRE(world.calcDistance(far, woodcutter) == radius + 1);
    const noTree& beyond = place(world, far, new noTree(far, OAK, GROWN));
    BOOST_TEST(!workshops::isLitIn(world, VIEWER, areas, far, beyond));

    // Nothing on the land of others, even in an own area, and nothing for another viewer
    const MapPoint other = world.makeMapPoint(world.getPlayer(1).getHQPos() + Position(1, 1));
    BOOST_TEST_REQUIRE(world.getNode(other).owner == 2u);
    const noTree& foreign = place(world, other, new noTree(other, OAK, GROWN));
    BOOST_TEST(!workshops::isLitIn(world, VIEWER, {{other, radius, WorkResource::Trees}}, other, foreign));
    BOOST_TEST(!workshops::isLitIn(world, 1, areas, near, field));
    // No areas, nothing lit
    BOOST_TEST(!workshops::isLitIn(world, VIEWER, {}, near, field));
}

BOOST_AUTO_TEST_SUITE_END()
