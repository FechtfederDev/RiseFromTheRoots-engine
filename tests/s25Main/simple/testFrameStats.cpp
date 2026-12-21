// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/FrameStats.h"
#include <boost/test/unit_test.hpp>
#include <string>

namespace frameStats = graphicsMod::frameStats;

namespace {
/// Ten frames of 10, 20, ... 100 ms in 6 s, the world drawn in half of each
frameStats::Report makeReport(float zoomMin, float zoomMax)
{
    frameStats::Report report;
    report.seconds = 6.;
    report.zoomMin = zoomMin;
    report.zoomMax = zoomMax;
    report.newLook = true;
    // (in another order than sorted: the percentiles sort)
    for(const float ms : {30.f, 100.f, 10.f, 70.f, 50.f, 20.f, 90.f, 40.f, 80.f, 60.f})
    {
        report.frameMs.push_back(ms);
        report.worldMs.push_back(ms / 2.f);
    }
    return report;
}
} // namespace

BOOST_AUTO_TEST_SUITE(FrameStats)

BOOST_AUTO_TEST_CASE(LineWithPercentilesAndZoom)
{
    BOOST_TEST(
      frameStats::formatReport(makeReport(1.f, 1.f))
      == "Frame times at zoom 1.00, new look on, over 6 s (10 frames): 1.7 fps, frame median 50.0 ms, 95% 100.0 "
         "ms, max 100.0 ms; drawing the world median 25.0 ms, 95% 50.0 ms");
}

BOOST_AUTO_TEST_CASE(ZoomRange)
{
    const std::string line = frameStats::formatReport(makeReport(0.5f, 1.f));
    BOOST_TEST(line.substr(0, 30) == "Frame times at zoom 0.50-1.00,");
}

BOOST_AUTO_TEST_CASE(NoFramesNoLine)
{
    BOOST_TEST(frameStats::formatReport(frameStats::Report()).empty());
}

BOOST_AUTO_TEST_SUITE_END()
