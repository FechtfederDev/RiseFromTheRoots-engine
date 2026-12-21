// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewEconomy.h"
#include "helpers/EnumRange.h"
#include "ingameWindows/iwBuildingProductivities.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <cmath>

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

BOOST_AUTO_TEST_CASE(EveryLookTellsBadFromGood)
{
    const auto channel = [](unsigned color, unsigned shift) { return static_cast<int>((color >> shift) & 0xFF); };
    const auto brightness = [&channel](unsigned color) {
        return (2126 * channel(color, 16)) + (7152 * channel(color, 8)) + (722 * channel(color, 0));
    };
    // Without a look the colours are those of the first prototype
    BOOST_TEST(farView::getProductivityColor(30) == farView::getProductivityColor(30, farView::EconomyLook::Traffic));
    for(unsigned i = 0; i < farView::NUM_ECONOMY_LOOKS; i++)
    {
        const auto look = static_cast<farView::EconomyLook>(i);
        const unsigned bad = farView::getProductivityColor(0, look);
        const unsigned good = farView::getProductivityColor(100, look);
        // Bad is redder than good in every look, more counts as full
        BOOST_TEST(channel(bad, 16) - channel(bad, 8) > channel(good, 16) - channel(good, 8), i);
        BOOST_TEST(farView::getProductivityColor(250, look) == good, i);
        BOOST_TEST((bad >> 24) == 0xFFu, i);
    }
    // The copper glow grows brighter as the building works better, and so does its spot
    const farView::EconomyRenderer glow(3.f, 0.7f, farView::EconomyLook::CopperGlow);
    float lastStrength = 0.f;
    int lastBrightness = -1;
    for(unsigned productivity = 0; productivity <= 100; productivity += 10)
    {
        farView::BuildingFacts facts;
        facts.kind = farView::BuildingFacts::Kind::Production;
        facts.productivity = productivity;
        const auto spots = glow.getSpots(facts);
        BOOST_TEST_REQUIRE(spots.size() == 1u);
        BOOST_TEST(spots[0].strength > lastStrength);
        BOOST_TEST(brightness(spots[0].color) > lastBrightness);
        lastStrength = spots[0].strength;
        lastBrightness = brightness(spots[0].color);
    }
    BOOST_TEST(lastStrength == 0.7f);
}

BOOST_AUTO_TEST_CASE(ThePlinthLiesUnderTheBuildingWithItsProductivity)
{
    const farView::PlinthParams plinth{90.f, farView::PlinthOrnament::Gears};
    const farView::EconomyRenderer renderer(3.f, 0.7f, farView::EconomyLook::Plinth, plinth);
    farView::BuildingFacts farm;
    farm.kind = farView::BuildingFacts::Kind::Production;
    farm.x = 100.f;
    farm.y = 200.f;
    float lastShare = -1.f;
    for(unsigned productivity = 0; productivity <= 100; productivity += 20)
    {
        farm.productivity = productivity;
        const auto spots = renderer.getSpots(farm);
        BOOST_TEST_REQUIRE(spots.size() == 1u);
        BOOST_TEST((spots[0].kind == farView::SpotKind::PlinthGears));
        // At the foot of the building, as wide as asked, in the colours of its look
        BOOST_TEST(spots[0].x == 100.f);
        BOOST_TEST(spots[0].y == 200.f);
        BOOST_TEST(std::floor(spots[0].radius) == plinth.radiusPx);
        BOOST_TEST(spots[0].strength == 0.7f);
        BOOST_TEST(spots[0].color == farView::getProductivityColor(productivity, farView::EconomyLook::Plinth));
        // The fraction of the radius carries the productivity for the gauge round the plate
        const float share = spots[0].radius - std::floor(spots[0].radius);
        BOOST_TEST(share > lastShare);
        lastShare = share;
    }
    BOOST_TEST(lastShare > 0.99f);
    const farView::EconomyRenderer ears(3.f, 0.7f, farView::EconomyLook::Plinth,
                                        farView::PlinthParams{plinth.radiusPx, farView::PlinthOrnament::Ears});
    BOOST_TEST((ears.getSpots(farm).at(0).kind == farView::SpotKind::PlinthEars));
}

BOOST_AUTO_TEST_CASE(ThePlinthIsTheLookOfTheRegister)
{
    namespace reg = graphicsMod::reg;
    reg::resetToDefaults();
    // The plate is the look by default with the ears of corn, its ornament and width from the register
    BOOST_TEST((farView::getEconomyLook() == farView::EconomyLook::Plinth));
    BOOST_TEST((farView::getPlinthParams().ornament == farView::PlinthOrnament::Ears));
    BOOST_TEST(farView::getPlinthParams().radiusPx == farView::DEFAULT_PLINTH_RADIUS_PX);
    BOOST_TEST(reg::entry(reg::Key::far_view_workshop_plinth_px).defaultValue == farView::DEFAULT_PLINTH_RADIUS_PX);
    reg::set(reg::Key::far_view_workshop_plinth_ornament, 0);
    reg::set(reg::Key::far_view_workshop_plinth_px, 70);
    BOOST_TEST((farView::getPlinthParams().ornament == farView::PlinthOrnament::Gears));
    BOOST_TEST(farView::getPlinthParams().radiusPx == 70.f);
    reg::resetToDefaults();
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
