// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/OverlayFont.h"
#include "graphicsMod/Register.h"
#include <boost/test/unit_test.hpp>

namespace reg = graphicsMod::reg;
namespace font = graphicsMod::overlayFont;

namespace {
/// Render heights of the Steam Deck and of 4K
constexpr unsigned DECK_ROWS = 800;
constexpr unsigned UHD_ROWS = 2160;

struct Defaults
{
    ~Defaults()
    {
        reg::set(reg::Key::overlay_font_min_zoom_percent,
                 reg::entry(reg::Key::overlay_font_min_zoom_percent).defaultValue);
    }
};
} // namespace

BOOST_FIXTURE_TEST_SUITE(OverlayFontZoom, Defaults)

BOOST_AUTO_TEST_CASE(TextKeepsItsSizeZoomedOutAndGrowsZoomedIn)
{
    for(const unsigned rows : {DECK_ROWS, UHD_ROWS})
    {
        const double atOne = font::getTextPixels(rows, 1.0);
        BOOST_TEST(font::getTextPixels(rows, 0.5) == atOne);
        BOOST_TEST(font::getTextPixels(rows, 0.75) == atOne);
        BOOST_TEST(font::getTextPixels(rows, 2.0) > atOne);
        // Less than the sprites
        BOOST_TEST(font::getTextPixels(rows, 2.0) < 2.0 * atOne);
    }
    BOOST_TEST(font::getTextPixels(UHD_ROWS, 1.0) > font::getTextPixels(DECK_ROWS, 1.0));
}

BOOST_AUTO_TEST_CASE(SmallestZoomComesFromTheRegister)
{
    reg::set(reg::Key::overlay_font_min_zoom_percent, 75);
    const double atThreeQuarters = font::getTextPixels(DECK_ROWS, 0.75);
    BOOST_TEST(font::getTextPixels(DECK_ROWS, 0.5) == atThreeQuarters);
    BOOST_TEST(font::getTextPixels(DECK_ROWS, 1.0) > atThreeQuarters);
    // 0: the text follows every zoom
    reg::set(reg::Key::overlay_font_min_zoom_percent, 0);
    BOOST_TEST(font::getTextPixels(DECK_ROWS, 0.5) < font::getTextPixels(DECK_ROWS, 0.75));
}

BOOST_AUTO_TEST_SUITE_END()
