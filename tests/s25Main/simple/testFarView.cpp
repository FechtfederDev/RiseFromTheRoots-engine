// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewBlueprint.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "helpers/EnumRange.h"
#include <boost/test/unit_test.hpp>
#include <array>

namespace reg = graphicsMod::reg;
namespace farView = graphicsMod::farView;
namespace blueprint = graphicsMod::farView::blueprint;

BOOST_AUTO_TEST_SUITE(FarViewSuite)

namespace {
/// The views on, the building sites shown, a view chosen
void choose(const farView::View view)
{
    reg::set(reg::Key::far_view_sites, 1);
    reg::set(reg::Key::far_view_mode, static_cast<int>(view));
}

void reset()
{
    reg::set(reg::Key::far_view, reg::entry(reg::Key::far_view).defaultValue);
    reg::set(reg::Key::far_view_sites, reg::entry(reg::Key::far_view_sites).defaultValue);
    reg::set(reg::Key::far_view_mode, reg::entry(reg::Key::far_view_mode).defaultValue);
}
} // namespace

BOOST_AUTO_TEST_CASE(WithoutTheBuildingSitesThereIsNoViewWhateverTheMode)
{
    // No view comes of the zoom, the views belong to the building sites
    reset();
    BOOST_TEST((farView::current() == farView::View::Off));
    BOOST_TEST(!farView::showsView());
    reg::set(reg::Key::far_view_mode, static_cast<int>(farView::View::Military));
    BOOST_TEST((farView::current() == farView::View::Off));
    BOOST_TEST(!farView::showsView());
    choose(farView::View::Military);
    BOOST_TEST((farView::current() == farView::View::Military));
    BOOST_TEST(farView::showsView());
    reset();
}

BOOST_AUTO_TEST_CASE(HidingTheBuildingSitesStartsAgainWithThem)
{
    reset();
    farView::setSitesShown(true);
    BOOST_TEST(farView::sitesShown());
    BOOST_TEST((farView::current() == farView::View::Off));
    farView::next();
    BOOST_TEST((farView::current() == farView::View::Military));
    farView::setSitesShown(false);
    BOOST_TEST(!farView::sitesShown());
    farView::setSitesShown(true);
    BOOST_TEST((farView::current() == farView::View::Off));
    reset();
}

BOOST_AUTO_TEST_CASE(OnlyTheViewOfTheBuildingSitesShowsTheirSymbols)
{
    // The building site button stays on in every view, its symbols would confuse the other views
    reset();
    BOOST_TEST(farView::showsConstructionAid());
    farView::setSitesShown(true);
    BOOST_TEST(farView::showsConstructionAid());
    for(const farView::View view :
        {farView::View::Transport, farView::View::Military, farView::View::Economy, farView::View::Blueprint})
    {
        choose(view);
        BOOST_TEST(!farView::showsConstructionAid());
    }
    reg::set(reg::Key::far_view, 0);
    BOOST_TEST(farView::showsConstructionAid());
    reset();
}

BOOST_AUTO_TEST_CASE(ViewsFollowEachOtherInTheOrderOfTheSwitcher)
{
    // Building sites, military, goods and roads, workshops, blueprint, round
    const std::array<farView::View, 5> order = {farView::View::Off, farView::View::Military, farView::View::Transport,
                                                farView::View::Economy, farView::View::Blueprint};
    BOOST_TEST((farView::ALL_VIEWS == order));
    farView::View view = farView::View::Off;
    for(unsigned i = 0; i < farView::NUM_VIEWS; i++)
    {
        BOOST_TEST((farView::before(farView::after(view)) == view));
        BOOST_TEST((farView::after(view) == order[(i + 1) % order.size()]));
        view = farView::after(view);
    }
    BOOST_TEST((view == farView::View::Off));
}

BOOST_AUTO_TEST_CASE(OnlyTheTransportViewShowsTheRoadLight)
{
    for(const farView::View view : farView::ALL_VIEWS)
    {
        choose(view);
        BOOST_TEST((farView::current() == view));
        BOOST_TEST(farView::showsRoadLight() == (view == farView::View::Transport));
    }
    reset();
}

BOOST_AUTO_TEST_CASE(WithoutTheViewsTheFarMapIsAsBefore)
{
    choose(farView::View::Military);
    reg::set(reg::Key::far_view, 0);
    BOOST_TEST(!farView::isEnabled());
    BOOST_TEST((farView::current() == farView::View::Transport));
    BOOST_TEST(farView::showsRoadLight());
    BOOST_TEST(!farView::showsView());
    reset();
}

BOOST_AUTO_TEST_CASE(OnlyTheOwnLandShowsInformation)
{
    // Nodes: owner is the player number plus one (0 nobody). Others, allies and nobody's land show nothing.
    BOOST_TEST(graphicsMod::farView::isOwnLand(2, 3));
    BOOST_TEST(!graphicsMod::farView::isOwnLand(2, 1));
    BOOST_TEST(!graphicsMod::farView::isOwnLand(2, 0));
    BOOST_TEST(graphicsMod::farView::isOwnLand(0, 1));
    BOOST_TEST(!graphicsMod::farView::isOwnLand(0, 2));
}

BOOST_AUTO_TEST_CASE(OnlyTheBlueprintViewShowsTheBlueprint)
{
    for(const farView::View view : farView::ALL_VIEWS)
    {
        choose(view);
        BOOST_TEST(farView::showsBlueprint() == (view == farView::View::Blueprint));
    }
    // Without the views there is no blueprint either
    choose(farView::View::Blueprint);
    reg::set(reg::Key::far_view, 0);
    BOOST_TEST(!farView::showsBlueprint());
    reset();
}

BOOST_AUTO_TEST_CASE(OnlyOwnBuildingsOfTheGroupAreHighlighted)
{
    // Viewer 2, owners are player numbers: only the own buildings of the group, never those of others or allies
    for(unsigned owner = 0; owner < 4; owner++)
    {
        const bool isOwn = owner == 2;
        BOOST_TEST(blueprint::isHighlighted(2, owner, blueprint::Group::Wood, BuildingType::Woodcutter) == isOwn);
        BOOST_TEST(blueprint::isHighlighted(2, owner, blueprint::Group::Military, BuildingType::Fortress) == isOwn);
        // (another group of the own land is not highlighted either)
        BOOST_TEST(!blueprint::isHighlighted(2, owner, blueprint::Group::Stone, BuildingType::Woodcutter));
    }
}

BOOST_AUTO_TEST_CASE(EveryGroupHasBuildingsAndNoBuildingIsInTwoGroups)
{
    for(unsigned g = 0; g < blueprint::NUM_GROUPS; g++)
    {
        const auto group = static_cast<blueprint::Group>(g);
        unsigned count = 0;
        for(const BuildingType type : helpers::EnumRange<BuildingType>{})
        {
            if(blueprint::isHighlighted(0, 0, group, type))
                count++;
            for(unsigned other = g + 1; other < blueprint::NUM_GROUPS; other++)
            {
                const auto otherGroup = static_cast<blueprint::Group>(other);
                BOOST_TEST(
                  !(blueprint::isHighlighted(0, 0, group, type) && blueprint::isHighlighted(0, 0, otherGroup, type)));
            }
        }
        BOOST_TEST(count > 0u);
    }
}

BOOST_AUTO_TEST_SUITE_END()
