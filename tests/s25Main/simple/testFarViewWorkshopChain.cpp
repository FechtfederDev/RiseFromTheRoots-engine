// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewWorkshopChain.h"
#include "helpers/containerUtils.h"
#include <boost/test/unit_test.hpp>
#include <vector>

namespace chain = graphicsMod::farView::workshopChain;

BOOST_AUTO_TEST_SUITE(FarViewWorkshopChainSuite)

BOOST_AUTO_TEST_CASE(ASawmillNeedsWoodAndMakesBoards)
{
    BOOST_TEST((chain::getInputs(BuildingType::Sawmill) == std::vector<GoodType>{GoodType::Wood}));
    BOOST_TEST((chain::getOutputs(BuildingType::Sawmill) == std::vector<GoodType>{GoodType::Boards}));
}

BOOST_AUTO_TEST_CASE(AWoodcutterNeedsNothing)
{
    BOOST_TEST(chain::getInputs(BuildingType::Woodcutter).empty());
    BOOST_TEST((chain::getOutputs(BuildingType::Woodcutter) == std::vector<GoodType>{GoodType::Wood}));
}

BOOST_AUTO_TEST_CASE(TheWoodcutterSuppliesTheSawmill)
{
    BOOST_TEST(helpers::contains(chain::getProducers(GoodType::Wood), BuildingType::Woodcutter));
    BOOST_TEST(helpers::contains(chain::getConsumers(GoodType::Wood), BuildingType::Sawmill));
    BOOST_TEST(!helpers::contains(chain::getConsumers(GoodType::Wood), BuildingType::Woodcutter));
}

BOOST_AUTO_TEST_CASE(AMineNeedsFood)
{
    const std::vector<GoodType> inputs = chain::getInputs(BuildingType::CoalMine);
    for(const GoodType food : {GoodType::Fish, GoodType::Meat, GoodType::Bread})
        BOOST_TEST(helpers::contains(inputs, food));
}

BOOST_AUTO_TEST_SUITE_END()
