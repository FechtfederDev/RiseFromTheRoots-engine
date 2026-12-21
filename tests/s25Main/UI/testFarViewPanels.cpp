// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewPanels.h"
#include "uiHelper/uiHelpers.hpp"
#include <boost/test/unit_test.hpp>
#include <string>
#include <vector>

namespace panels = graphicsMod::farView::panels;

BOOST_FIXTURE_TEST_SUITE(FarViewPanelsSuite, uiHelper::Fixture)

BOOST_AUTO_TEST_CASE(ATextTooWideBreaksBetweenItsWordsAndLosesNone)
{
    const std::string text = "Soldiers of buildings nearby go out to meet attackers";
    const int width = panels::getTextWidth(text, panels::NOTE_TEXT_SIZE);
    BOOST_TEST_REQUIRE(width > 0);
    BOOST_TEST(panels::getLines(text, panels::NOTE_TEXT_SIZE, width) == std::vector<std::string>{text},
               boost::test_tools::per_element());
    const int narrow = width - 1;
    const std::vector<std::string> lines = panels::getLines(text, panels::NOTE_TEXT_SIZE, narrow);
    BOOST_TEST(lines.size() == 2u);
    std::string joined;
    for(const std::string& line : lines)
    {
        BOOST_TEST(panels::getTextWidth(line, panels::NOTE_TEXT_SIZE) <= narrow);
        joined += (joined.empty() ? "" : " ") + line;
    }
    BOOST_TEST(joined == text);
}

BOOST_AUTO_TEST_SUITE_END()
