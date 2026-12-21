// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewBlueprint.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "helpers/EnumRange.h"
#include <boost/test/unit_test.hpp>

namespace reg = graphicsMod::reg;
namespace farView = graphicsMod::farView;
namespace blueprint = graphicsMod::farView::blueprint;

BOOST_AUTO_TEST_SUITE(FarViewSuite)

BOOST_AUTO_TEST_CASE(DefaultIsTheTransportViewAsBefore)
{
    // Without a choice the far view shows the light of the roads, as it did before the views existed
    BOOST_TEST(reg::entry(reg::Key::far_view_mode).defaultValue == static_cast<int>(farView::View::Transport));
    reg::set(reg::Key::far_view_mode, reg::entry(reg::Key::far_view_mode).defaultValue);
    BOOST_TEST((farView::current() == farView::View::Transport));
    BOOST_TEST(farView::showsRoadLight());
}

BOOST_AUTO_TEST_CASE(ViewsFollowEachOtherRound)
{
    farView::View view = farView::View::Off;
    for(unsigned i = 0; i < farView::NUM_VIEWS; i++)
    {
        BOOST_TEST((farView::before(farView::after(view)) == view));
        view = farView::after(view);
    }
    BOOST_TEST((view == farView::View::Off));
    BOOST_TEST((farView::before(farView::View::Off) == farView::View::Blueprint));
    BOOST_TEST((farView::after(farView::View::Blueprint) == farView::View::Off));
    BOOST_TEST((farView::after(farView::View::Economy) == farView::View::Blueprint));
}

BOOST_AUTO_TEST_CASE(OnlyTheTransportViewShowsTheRoadLight)
{
    for(const farView::View view : farView::ALL_VIEWS)
    {
        reg::set(reg::Key::far_view_mode, static_cast<int>(view));
        BOOST_TEST((farView::current() == view));
        BOOST_TEST(farView::showsRoadLight() == (view == farView::View::Transport));
    }
    reg::set(reg::Key::far_view_mode, reg::entry(reg::Key::far_view_mode).defaultValue);
}

BOOST_AUTO_TEST_CASE(WithoutTheViewsTheFarMapIsAsBefore)
{
    reg::set(reg::Key::far_view_mode, static_cast<int>(farView::View::Military));
    reg::set(reg::Key::far_view, 0);
    BOOST_TEST(!farView::isEnabled());
    BOOST_TEST((farView::current() == farView::View::Transport));
    BOOST_TEST(farView::showsRoadLight());
    reg::set(reg::Key::far_view, reg::entry(reg::Key::far_view).defaultValue);
    reg::set(reg::Key::far_view_mode, reg::entry(reg::Key::far_view_mode).defaultValue);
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
        reg::set(reg::Key::far_view_mode, static_cast<int>(view));
        BOOST_TEST(farView::showsBlueprint() == (view == farView::View::Blueprint));
    }
    // Without the views there is no blueprint either
    reg::set(reg::Key::far_view_mode, static_cast<int>(farView::View::Blueprint));
    reg::set(reg::Key::far_view, 0);
    BOOST_TEST(!farView::showsBlueprint());
    reg::set(reg::Key::far_view, reg::entry(reg::Key::far_view).defaultValue);
    reg::set(reg::Key::far_view_mode, reg::entry(reg::Key::far_view_mode).defaultValue);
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
