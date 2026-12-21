// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewMode.h"
#include <boost/test/unit_test.hpp>

namespace reg = graphicsMod::reg;
namespace farView = graphicsMod::farView;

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
    BOOST_TEST((farView::before(farView::View::Off) == farView::View::Economy));
    BOOST_TEST((farView::after(farView::View::Economy) == farView::View::Off));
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

BOOST_AUTO_TEST_SUITE_END()
