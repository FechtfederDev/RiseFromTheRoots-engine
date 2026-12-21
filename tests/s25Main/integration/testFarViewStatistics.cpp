// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GamePlayer.h"
#include "graphicsMod/farview/FarViewStatistics.h"
#include "helpers/EnumRange.h"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/WorldFixture.h"
#include <boost/test/unit_test.hpp>
#include <optional>
#include <vector>

namespace statistics = graphicsMod::farView::statistics;

namespace {
using StatisticsFixture = WorldFixture<CreateEmptyWorld, 2>;
} // namespace

BOOST_AUTO_TEST_SUITE(FarViewStatisticsWorldSuite)

BOOST_FIXTURE_TEST_CASE(TheChartsReadTheStatisticsOfTheOwnPlayerFromTheOldestToTheNewest, StatisticsFixture)
{
    GamePlayer& own = world.getPlayer(0);
    GamePlayer& other = world.getPlayer(1);
    // Three steps of the statistics with the buildings at 1, 2 and 3 for the own player, 10 for the other one
    for(const unsigned buildings : {1u, 2u, 3u})
    {
        own.setStatisticValue(StatisticType::Buildings, buildings);
        other.setStatisticValue(StatisticType::Buildings, 10);
        own.statisticStep();
        other.statisticStep();
    }
    const std::vector<unsigned> values =
      statistics::getValues(own, StatisticTime::T15Minutes, StatisticType::Buildings);
    BOOST_TEST_REQUIRE(values.size() == NUM_STAT_STEPS);
    BOOST_TEST(values[NUM_STAT_STEPS - 3] == 1u);
    BOOST_TEST(values[NUM_STAT_STEPS - 2] == 2u);
    BOOST_TEST(values.back() == 3u);
    BOOST_TEST((statistics::getScale({values}) == statistics::Scale{0, 3}));
    // The newest value is the value the game holds now, as the window shows it at the heading
    BOOST_TEST(values.back() == own.getStatisticCurrentValue(StatisticType::Buildings));
    // The longer times have no step yet (a step of an hour after four of a quarter)
    BOOST_TEST((statistics::getScale({statistics::getValues(own, StatisticTime::T1Hour, StatisticType::Buildings)})
                == statistics::Scale{0, 1}));
}

BOOST_FIXTURE_TEST_CASE(TheGoodsProducedAreCountedInTheGroupsOfTheMerchandiseStatistics, StatisticsFixture)
{
    GamePlayer& own = world.getPlayer(0);
    // Each good in the group in which the game counts it when it is produced, nothing for the goods it does not count
    for(const GoodType good : helpers::enumRange<GoodType>())
    {
        own.increaseMerchandiseStatistic(good);
        own.statisticStep();
        const std::optional<statistics::MerchandiseGroup> group = statistics::getMerchandiseGroup(good);
        for(unsigned i = 0; i < statistics::NUM_MERCHANDISE_GROUPS; ++i)
        {
            const auto current = static_cast<statistics::MerchandiseGroup>(i);
            const unsigned produced = statistics::getProduced(own, StatisticTime::T15Minutes, current).back();
            BOOST_TEST_CONTEXT("good " << static_cast<unsigned>(good) << " group " << i)
            {
                BOOST_TEST(produced == (group == current ? 1u : 0u));
            }
        }
    }
}

BOOST_AUTO_TEST_SUITE_END()
