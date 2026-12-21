// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "PointOutput.h"
#include "RttrForeachPt.h"
#include "SerializedGameData.h"
#include "buildings/nobMilitary.h"
#include "factories/BuildingFactory.h"
#include "figures/nofPassiveSoldier.h"
#include "graphicsMod/course/CourseRecorder.h"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/WorldFixture.h"
#include "worldFixtures/initGameRNG.hpp"
#include "gameTypes/JobTypes.h"
#include <boost/test/unit_test.hpp>
#include <optional>
#include <vector>

namespace gc = graphicsMod::gameCourse;

namespace {
using CourseWorldFixture = WorldFixture<CreateEmptyWorld, 2>;

/// Barracks of the player beside its headquarters, occupied so that they take land
nobMilitary& buildBarracks(GameWorld& world, const unsigned player)
{
    const MapPoint pt = world.makeMapPoint(world.getPlayer(player).getHQPos() + Position(0, 6));
    auto* building = dynamic_cast<nobMilitary*>(
      BuildingFactory::createBuilding(world, BuildingType::Barracks, pt, player, Nation::Romans));
    BOOST_TEST_REQUIRE(building);
    auto& soldier = world.addFigure(pt, std::make_unique<nofPassiveSoldier>(pt, player, building, building, 0));
    world.getPlayer(player).increaseInventoryJob(soldier.getJobType(), 1);
    soldier.walkToGoal();
    return *building;
}

void checkShowsWorld(const gc::Course& course, const GameWorld& world)
{
    gc::Playback playback(course);
    playback.seek(course.endGF);
    unsigned node = 0;
    RTTR_FOREACH_PT(MapPoint, world.getSize())
    {
        BOOST_TEST_REQUIRE(playback.getLand()[node] == world.getNode(pt).owner);
        const noBase* object = world.getNO(pt);
        const bool isBuilding = object && object->getType() == NodalObjectType::Building;
        BOOST_TEST_REQUIRE((playback.getBuildings()[node] != 0) == isBuilding);
        ++node;
    }
}
} // namespace

BOOST_AUTO_TEST_SUITE(CourseRecorderSuite)

BOOST_FIXTURE_TEST_CASE(FollowsLandAndBuildings, CourseWorldFixture)
{
    gc::Recorder recorder(world);
    checkShowsWorld(recorder.getCourse(), world);
    RTTR_SKIP_GFS(200);
    const MapPoint pos = buildBarracks(world, 0).getPos();
    checkShowsWorld(recorder.getCourse(), world);
    // Occupied by the own soldiers, not captured
    BOOST_TEST(recorder.getCourse().counts[0].captured == 0u);
    RTTR_SKIP_GFS(200);
    world.destroyNO(pos);
    checkShowsWorld(recorder.getCourse(), world);
}

BOOST_FIXTURE_TEST_CASE(CountsSoldiersAndGoods, CourseWorldFixture)
{
    gc::Recorder recorder(world);
    GamePlayer& player = world.getPlayer(0);
    player.increaseInventoryJob(Job::Private, 5);
    recorder.onGameFrame();
    player.decreaseInventoryJob(Job::Private, 2);
    player.increaseMerchandiseStatistic(GoodType::Coins);
    player.statisticStep();
    player.increaseMerchandiseStatistic(GoodType::Sword);
    player.statisticStep();
    const gc::Counts& counts = recorder.getCourse().counts[0];
    BOOST_TEST(counts.recruited == 5u);
    BOOST_TEST(counts.lostSoldiers == 2u);
    BOOST_TEST(counts.goods[10] == 1u);
    BOOST_TEST(counts.goods[12] == 1u);
}

BOOST_FIXTURE_TEST_CASE(GoesOnOnlyWithTheSameState, CourseWorldFixture)
{
    gc::Recorder recorder(world);
    RTTR_SKIP_GFS(200);
    buildBarracks(world, 0);
    const gc::Course older = recorder.getCourse();
    gc::Recorder loaded(world);
    BOOST_TEST_REQUIRE(loaded.resume(older));
    BOOST_TEST(loaded.getCourse().steps.size() == older.steps.size());
    gc::Course other = older;
    ++other.endGF;
    BOOST_TEST(!gc::Recorder(world).resume(other));
    other = older;
    other.steps.pop_back();
    BOOST_TEST(!gc::Recorder(world).resume(other));
    BOOST_TEST(!gc::Recorder(world).resume(gc::Course()));
}

BOOST_AUTO_TEST_CASE(TheGameRunsTheSameWithTheRecorder)
{
    const auto play = [](const bool isRecorded) {
        initGameRNG();
        CourseWorldFixture fixture;
        std::optional<gc::Recorder> recorder;
        if(isRecorded)
            recorder.emplace(fixture.world);
        buildBarracks(fixture.world, 0);
        for(unsigned i = 0; i < 1000; ++i)
        {
            fixture.game->runGF();
            if(recorder)
                recorder->onGameFrame();
            if(recorder && i == 500)
                recorder->getCourse();
        }
        SerializedGameData sgd;
        sgd.makeSnapshot(*fixture.game);
        return std::vector<uint8_t>(sgd.getData(), sgd.getData() + sgd.getLength());
    };
    const std::vector<uint8_t> without = play(false);
    BOOST_TEST((play(true) == without));
}

BOOST_AUTO_TEST_SUITE_END()
