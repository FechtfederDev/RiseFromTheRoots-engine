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
/// 4K with a GUI scale of 210 %: the interface has 1028 rows, a unit of it covers 2.1 pixels of the screen
constexpr unsigned UHD_GUI_ROWS = 1028;
constexpr double UHD_GUI_SCALE = 2.1;
/// Pixel size of the smallest atlas of the font of the game copy
constexpr double SMALLEST_ATLAS_PIXELS = 11;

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

BOOST_AUTO_TEST_CASE(TextIsSizedForThePixelsOfTheScreenUnderAGuiScale)
{
    BOOST_TEST(font::getScreenTextPixels(DECK_ROWS, 1.0, 0.5) == font::getTextPixels(DECK_ROWS, 0.5));
    BOOST_TEST(font::getScreenTextPixels(UHD_GUI_ROWS, UHD_GUI_SCALE, 1.0)
               == UHD_GUI_SCALE * font::getTextPixels(UHD_GUI_ROWS, 1.0));
    // Zoomed out the held text and the one following the zoom differ on the screen by more than the steps of the
    // atlases, which the size in units of the interface (both below the smallest atlas) did not
    const double held = font::getScreenTextPixels(UHD_GUI_ROWS, UHD_GUI_SCALE, 0.5);
    reg::set(reg::Key::overlay_font_min_zoom_percent, 0);
    const double followed = font::getScreenTextPixels(UHD_GUI_ROWS, UHD_GUI_SCALE, 0.5);
    BOOST_TEST(followed >= SMALLEST_ATLAS_PIXELS);
    BOOST_TEST(held - followed > 4.0);
}

BOOST_AUTO_TEST_SUITE_END()
