// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/EffectBatch.h"
#include <boost/test/unit_test.hpp>
#include <vector>

namespace eb = graphicsMod::effectBatch;

namespace {
eb::Box box(float x0, float y0, float x1, float y1)
{
    return eb::Box{x0, y0, x1, y1};
}
} // namespace

BOOST_AUTO_TEST_SUITE(GraphicsModEffectBatch)

BOOST_AUTO_TEST_CASE(QuadAsTheEffectsDrawIt)
{
    // (local x, h) left top, left bottom, right bottom, right top; h up is y down in the world
    const eb::Quad q = eb::makeQuad(100, 50, -4.5f, 7.f, -3.f, 20.f);
    const std::vector<float> vertices(q.vertices.begin(), q.vertices.end());
    const std::vector<float> coords(q.coords.begin(), q.coords.end());
    BOOST_TEST(vertices == (std::vector<float>{95.5f, 30.f, 95.5f, 53.f, 107.f, 53.f, 107.f, 30.f}),
               boost::test_tools::per_element());
    BOOST_TEST(coords == (std::vector<float>{-4.5f, 20.f, -4.5f, -3.f, 7.f, -3.f, 7.f, 20.f}),
               boost::test_tools::per_element());
    const eb::Box b = eb::boxOf(q.vertices.data(), 4);
    BOOST_TEST(b.x0 == 95.5f);
    BOOST_TEST(b.y0 == 30.f);
    BOOST_TEST(b.x1 == 107.f);
    BOOST_TEST(b.y1 == 53.f);
}

BOOST_AUTO_TEST_CASE(OverlapIsConservative)
{
    BOOST_TEST(eb::overlaps(box(0, 0, 10, 10), box(5, 5, 20, 20)));
    // a shared edge and a gap below a pixel count, a gap of a pixel does not
    BOOST_TEST(eb::overlaps(box(0, 0, 10, 10), box(10, 0, 20, 10)));
    BOOST_TEST(eb::overlaps(box(0, 0, 10, 10), box(10.5f, 0, 20, 10)));
    BOOST_TEST(!eb::overlaps(box(0, 0, 10, 10), box(11, 0, 20, 10)));
    BOOST_TEST(!eb::overlaps(box(0, 0, 10, 10), box(0, 12, 10, 20)));
}

BOOST_AUTO_TEST_CASE(RunsKeepTheOrderWhereQuadsOverlap)
{
    // Plumes (kind 0) and fires (kind 1, plume then flames) apart from each other: one run per kind
    {
        const std::vector<unsigned> kinds = {0, 0, 1, 0, 1};
        const std::vector<eb::Box> boxes = {box(0, 0, 10, 10), box(100, 0, 110, 10), box(200, 0, 210, 10),
                                            box(300, 0, 310, 10), box(400, 0, 410, 10)};
        BOOST_TEST(eb::makeRuns(kinds, boxes) == (std::vector<unsigned>{0, 0, 1, 0, 1}),
                   boost::test_tools::per_element());
    }
    // The plume of a fire under its flames (overlapping): the next plume may not move before those flames, the next
    // flames apart from them join the first run of flames
    {
        const std::vector<unsigned> kinds = {0, 1, 0, 1};
        const std::vector<eb::Box> boxes = {box(0, 0, 10, 10), box(0, 5, 10, 15), box(5, 12, 15, 20),
                                            box(100, 0, 110, 10)};
        BOOST_TEST(eb::makeRuns(kinds, boxes) == (std::vector<unsigned>{0, 1, 2, 1}), boost::test_tools::per_element());
    }
    // An effect overlapping one of its own run only stays in that run (drawn after it, as before)
    {
        const std::vector<unsigned> kinds = {0, 1, 0};
        const std::vector<eb::Box> boxes = {box(0, 0, 10, 10), box(100, 0, 110, 10), box(5, 5, 15, 15)};
        BOOST_TEST(eb::makeRuns(kinds, boxes) == (std::vector<unsigned>{0, 1, 0}), boost::test_tools::per_element());
    }
    // Joins the last run of its kind, not an earlier one
    {
        const std::vector<unsigned> kinds = {0, 1, 0, 1, 0};
        const std::vector<eb::Box> boxes = {box(0, 0, 10, 10), box(0, 0, 10, 10), box(0, 0, 10, 10),
                                            box(200, 0, 210, 10), box(400, 0, 410, 10)};
        BOOST_TEST(eb::makeRuns(kinds, boxes) == (std::vector<unsigned>{0, 1, 2, 1, 2}),
                   boost::test_tools::per_element());
    }
    BOOST_TEST(eb::makeRuns({}, {}).empty());
}

BOOST_AUTO_TEST_SUITE_END()
