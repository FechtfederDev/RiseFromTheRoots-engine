// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/Register.h"
#include "graphicsMod/ui/UiRadiusPreview.h"
#include <boost/test/unit_test.hpp>
#include <vector>

namespace rp = graphicsMod::uiRadiusPreview;

BOOST_AUTO_TEST_SUITE(UiRadiusPreviewSuite)

BOOST_AUTO_TEST_CASE(TheRingRunsRoundTheCentreAndIsClosed)
{
    const DrawPoint centre(100, 100);
    // The corners of a hexagon round the centre in a mixed order, as the view lists the nodes at the edge
    const std::vector<DrawPoint> edge = {DrawPoint(140, 100), DrawPoint(80, 130),  DrawPoint(120, 70),
                                         DrawPoint(60, 100),  DrawPoint(120, 130), DrawPoint(80, 70)};
    const std::vector<DrawPoint> ring = rp::getRing(centre, edge);
    BOOST_TEST_REQUIRE(ring.size() == edge.size() + 1u);
    BOOST_TEST((ring.front() == ring.back()));
    // Each step turns the same way round the centre: the line never crosses itself
    for(unsigned i = 1; i + 1 < ring.size(); ++i)
    {
        const DrawPoint a = ring[i] - centre;
        const DrawPoint b = ring[i + 1] - centre;
        BOOST_TEST(a.x * b.y - a.y * b.x > 0);
    }
}

BOOST_AUTO_TEST_CASE(FewerThanThreeNodesGiveNoRing)
{
    BOOST_TEST(rp::getRing(DrawPoint(0, 0), {}).empty());
    BOOST_TEST(rp::getRing(DrawPoint(0, 0), {DrawPoint(1, 0), DrawPoint(-1, 0)}).empty());
}

// The line is accepted and on by default: with the new look the reach under the mouse goes, without it or with the
// setting off the view shows it as the original game does
BOOST_AUTO_TEST_CASE(TheLineIsOnByDefaultWithTheNewLookOnly)
{
    namespace reg = graphicsMod::reg;
    const reg::Entry& e = reg::entry(reg::Key::radius_preview);
    BOOST_TEST((e.status == reg::Status::Accepted));
    BOOST_TEST(!rp::showsOutlineUnderMouse(true, e.defaultValue));
    BOOST_TEST(rp::showsOutlineUnderMouse(false, e.defaultValue));
    BOOST_TEST(rp::showsOutlineUnderMouse(true, 0));
}

BOOST_AUTO_TEST_SUITE_END()
