// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "RttrForeachPt.h"
#include "graphicsMod/ViewVisibility.h"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/WorldFixture.h"
#include "world/GameWorldViewer.h"
#include <boost/test/unit_test.hpp>

BOOST_AUTO_TEST_SUITE(ViewVisibilitySuite)

namespace {
using ViewVisibilityFixture = WorldFixture<CreateEmptyWorld, 2, 64, 64>;
} // namespace

BOOST_FIXTURE_TEST_CASE(SameAsTheViewerWithinAFrame, ViewVisibilityFixture)
{
    namespace vv = graphicsMod::viewVisibility;
    GameWorldViewer viewer(0, world);
    GameWorldViewer other(1, world);
    vv::beginFrame(viewer);
    unsigned numVisible = 0, numInvisible = 0;
    // Twice: asked and from the cache
    for(unsigned round = 0; round < 2; round++)
    {
        RTTR_FOREACH_PT(MapPoint, world.getSize())
        {
            const Visibility vis = viewer.getVisibility(pt, false);
            BOOST_TEST_REQUIRE((vv::get(viewer, pt, false) == vis));
            BOOST_TEST_REQUIRE((vv::get(viewer, pt) == viewer.getVisibility(pt)));
            // Another viewer than that of the frame is asked directly
            BOOST_TEST_REQUIRE((vv::get(other, pt, false) == other.getVisibility(pt, false)));
            if(round == 0)
                (vis == Visibility::Visible ? numVisible : numInvisible)++;
        }
    }
    // (both kinds of nodes are in the test: around the HQ and far away)
    BOOST_TEST(numVisible > 0u);
    BOOST_TEST(numInvisible > 0u);

    // The game changes between frames: the next frame asks again
    MapPoint far(0, 0);
    RTTR_FOREACH_PT(MapPoint, world.getSize())
    {
        if(viewer.getVisibility(pt, false) == Visibility::Invisible)
            far = pt;
    }
    BOOST_TEST_REQUIRE((vv::get(viewer, far, false) == Visibility::Invisible));
    world.makeVisibleAroundPoint(far, 1, 0);
    BOOST_TEST_REQUIRE((viewer.getVisibility(far, false) == Visibility::Visible));
    vv::beginFrame(viewer);
    BOOST_TEST((vv::get(viewer, far, false) == Visibility::Visible));
}

BOOST_AUTO_TEST_SUITE_END()
