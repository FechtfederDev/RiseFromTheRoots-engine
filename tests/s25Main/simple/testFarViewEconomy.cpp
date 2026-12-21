// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewEconomy.h"
#include "helpers/EnumRange.h"
#include "ingameWindows/iwBuildingProductivities.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>

namespace farView = graphicsMod::farView;

BOOST_AUTO_TEST_SUITE(FarViewEconomySuite)

BOOST_AUTO_TEST_CASE(ProductivityRunsFromRedToGreen)
{
    BOOST_TEST(farView::getProductivityColor(0) == farView::PRODUCTIVITY_BAD_COLOR);
    BOOST_TEST(farView::getProductivityColor(100) == farView::PRODUCTIVITY_GOOD_COLOR);
    // More than the full productivity counts as full
    BOOST_TEST(farView::getProductivityColor(250) == farView::PRODUCTIVITY_GOOD_COLOR);
    // Red falls and green rises from bad to good
    const unsigned half = farView::getProductivityColor(50);
    BOOST_TEST(((half >> 16) & 0xFF) < ((farView::PRODUCTIVITY_BAD_COLOR >> 16) & 0xFF));
    BOOST_TEST(((half >> 8) & 0xFF) > ((farView::PRODUCTIVITY_BAD_COLOR >> 8) & 0xFF));
    BOOST_TEST((half >> 24) == 0xFFu);
}

BOOST_AUTO_TEST_CASE(SpotUnderProductionBuildingsOnly)
{
    const farView::EconomyRenderer renderer(3.f, 0.7f);
    farView::BuildingFacts farm;
    farm.kind = farView::BuildingFacts::Kind::Production;
    farm.productivity = 80;
    const auto spots = renderer.getSpots(farm);
    BOOST_REQUIRE_EQUAL(spots.size(), 1u);
    BOOST_TEST(spots[0].radius == 3.f * farView::NODE_WIDTH);
    BOOST_TEST(spots[0].strength == 0.7f);
    BOOST_TEST(spots[0].color == farView::getProductivityColor(80));
    farView::BuildingFacts barracks;
    barracks.kind = farView::BuildingFacts::Kind::Military;
    BOOST_TEST(renderer.getSpots(barracks).empty());
}

BOOST_AUTO_TEST_CASE(TheWorkshopsAreTheTypesOfTheWindowOfTheProductivities)
{
    const auto& listed = iwBuildingProductivities::allIcons;
    for(const BuildingType type : helpers::enumRange<BuildingType>())
    {
        const bool isListed = std::find(listed.begin(), listed.end(), type) != listed.end();
        BOOST_TEST(farView::isWorkshop(type) == isListed);
    }
    // Neither the catapult nor the lookout tower, the military buildings or the stores
    for(const BuildingType type :
        {BuildingType::Catapult, BuildingType::LookoutTower, BuildingType::Barracks, BuildingType::Fortress,
         BuildingType::Headquarters, BuildingType::Storehouse, BuildingType::HarborBuilding})
        BOOST_TEST(!farView::isWorkshop(type));
}

BOOST_AUTO_TEST_CASE(AChosenWorkshopIsAddedAndChosenAgainTakenOut)
{
    farView::clearChosenWorkshops();
    // None chosen: every workshop is highlighted, nothing else
    BOOST_TEST(!farView::hasChosenWorkshops());
    for(const BuildingType type : helpers::enumRange<BuildingType>())
        BOOST_TEST(farView::isHighlightedWorkshop(type) == farView::isWorkshop(type));

    farView::chooseWorkshop(BuildingType::Woodcutter);
    BOOST_TEST(farView::isHighlightedWorkshop(BuildingType::Woodcutter));
    BOOST_TEST(!farView::isHighlightedWorkshop(BuildingType::Farm));
    // Added, not instead
    farView::chooseWorkshop(BuildingType::Farm);
    BOOST_TEST(farView::isHighlightedWorkshop(BuildingType::Woodcutter));
    BOOST_TEST(farView::isHighlightedWorkshop(BuildingType::Farm));
    BOOST_TEST(!farView::isHighlightedWorkshop(BuildingType::Sawmill));
    BOOST_TEST(farView::getChosenWorkshops().size() == 2u);
    // Chosen again it goes out, the other stays
    farView::chooseWorkshop(BuildingType::Woodcutter);
    BOOST_TEST(!farView::isChosenWorkshop(BuildingType::Woodcutter));
    BOOST_TEST(!farView::isHighlightedWorkshop(BuildingType::Woodcutter));
    BOOST_TEST(farView::isHighlightedWorkshop(BuildingType::Farm));
    // The last one out, all are highlighted again
    farView::chooseWorkshop(BuildingType::Farm);
    BOOST_TEST(!farView::hasChosenWorkshops());
    BOOST_TEST(farView::isHighlightedWorkshop(BuildingType::Woodcutter));

    farView::chooseWorkshop(BuildingType::Mill);
    farView::clearChosenWorkshops();
    BOOST_TEST(!farView::hasChosenWorkshops());
    BOOST_TEST(farView::isHighlightedWorkshop(BuildingType::Woodcutter));
}

BOOST_AUTO_TEST_CASE(TheSpotsOfTheProductivityLieUnderTheChosenWorkshopsOnly)
{
    farView::clearChosenWorkshops();
    // None chosen: under every building as before
    for(const BuildingType type : helpers::enumRange<BuildingType>())
        BOOST_TEST(farView::hasProductivitySpot(type));
    // A sawmill chosen: under the sawmills only, not under the others
    farView::chooseWorkshop(BuildingType::Sawmill);
    for(const BuildingType type : helpers::enumRange<BuildingType>())
        BOOST_TEST(farView::hasProductivitySpot(type) == (type == BuildingType::Sawmill));
    farView::chooseWorkshop(BuildingType::Farm);
    BOOST_TEST(farView::hasProductivitySpot(BuildingType::Farm));
    BOOST_TEST(!farView::hasProductivitySpot(BuildingType::Woodcutter));
    farView::clearChosenWorkshops();
    BOOST_TEST(farView::hasProductivitySpot(BuildingType::Woodcutter));
}

BOOST_AUTO_TEST_SUITE_END()
