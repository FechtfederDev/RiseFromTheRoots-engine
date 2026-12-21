// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cmath>
#include <cstdint>

/// Design tokens of the interface theme "Roman plan": a plan on slate with bronze lines, terracotta for the main
/// actions, inscription capitals for titles. Lengths are in units of the interface (pixels of the 800x600 layout
/// scaled by the GUI scale), so the theme grows with the GUI scale like the original. Another look of the interface
/// (e.g. per people) only swaps this table.
namespace graphicsMod::uiTokens {

struct Rgba
{
    constexpr Rgba(uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha) : r(red), g(green), b(blue), a(alpha) {}
    uint8_t r, g, b, a;
};

/// A colour of RttR (0xAARRGGBB) and back
constexpr Rgba fromArgb(uint32_t argb)
{
    return Rgba(static_cast<uint8_t>(argb >> 16u), static_cast<uint8_t>(argb >> 8u), static_cast<uint8_t>(argb),
                static_cast<uint8_t>(argb >> 24u));
}
constexpr uint32_t toArgb(Rgba c)
{
    return (static_cast<uint32_t>(c.a) << 24u) | (static_cast<uint32_t>(c.r) << 16u)
           | (static_cast<uint32_t>(c.g) << 8u) | static_cast<uint32_t>(c.b);
}

/// The colour with its opacity scaled by alpha (0..1)
inline Rgba withAlpha(Rgba c, float alpha)
{
    return Rgba(c.r, c.g, c.b, static_cast<uint8_t>(std::lround(static_cast<float>(c.a) * alpha)));
}

/// The colour a share of the way from one colour to another
inline Rgba mix(Rgba from, Rgba to, float share)
{
    const auto channel = [share](uint8_t a, uint8_t b) {
        return static_cast<uint8_t>(std::lround(static_cast<float>(a) + (static_cast<float>(b - a) * share)));
    };
    return Rgba(channel(from.r, to.r), channel(from.g, to.g), channel(from.b, to.b), channel(from.a, to.a));
}

// Surfaces from dark to light: the desktop, bars and sunken fields, windows, raised controls
constexpr Rgba GROUND(0x22, 0x27, 0x2b, 0xff);
constexpr Rgba BAR(0x1d, 0x21, 0x24, 0xff);
constexpr Rgba SURFACE(0x2a, 0x30, 0x34, 0xff);
constexpr Rgba SURFACE_RAISED(0x31, 0x38, 0x3d, 0xff);
/// A raised control under the mouse
constexpr Rgba SURFACE_HOVER(0x3a, 0x42, 0x47, 0xff);

// Lines: the bronze of the plan, faint for separators and strong for frames
constexpr Rgba LINE(0xc4, 0xa0, 0x6a, 0x4d);
constexpr Rgba ORNAMENT(0xb8, 0x93, 0x5b, 0xff);
constexpr Rgba ORNAMENT_FAINT(0xb8, 0x93, 0x5b, 0x59);
/// Grid of the plan on the desktop: fine lines and every fifth line stronger
constexpr Rgba GRID_FINE(0xc4, 0xa0, 0x6a, 0x0b);
constexpr Rgba GRID_MAJOR(0xc4, 0xa0, 0x6a, 0x17);

// Texts
constexpr Rgba TEXT{0xef, 0xe7, 0xd8, 0xff}; // braces: windows.h defines the function-like macro TEXT(quote)
constexpr Rgba TEXT_QUIET(0xb3, 0xa8, 0x94, 0xff);
/// Titles and headings
constexpr Rgba TEXT_TITLE(0xd9, 0xc9, 0xa8, 0xff);
constexpr Rgba GOOD(0x9c, 0xc5, 0x8c, 0xff);
constexpr Rgba WARN(0xe2, 0xb4, 0x5e, 0xff);
constexpr Rgba BAD(0xe5, 0x86, 0x6c, 0xff);
/// Text of a chosen option (a pressed or checked button): the terracotta of the accent, lightened for text on the
/// sunken field
constexpr Rgba TEXT_SELECTED(0xe0, 0x8a, 0x62, 0xff);
/// Dark ink for texts on light grounds (boxes in light player colours)
constexpr Rgba INK(0x1d, 0x21, 0x24, 0xff);

// Gauges over the buildings on the map: a dark capsule with a thin golden rim, filled from the left in a strong red
// (weak) over olive (half full) to a calm green (full), the per cent in gold on it, in a light red where it is weak
constexpr Rgba GAUGE_GROUND(0x27, 0x29, 0x26, 0xff);
constexpr Rgba GAUGE_RIM(0x97, 0x83, 0x13, 0xff);
constexpr Rgba GAUGE_TEXT(0xe2, 0xcc, 0x5c, 0xff);
constexpr Rgba GAUGE_TEXT_WEAK(0xff, 0x62, 0x50, 0xff);
constexpr Rgba GAUGE_LOW(0xc8, 0x28, 0x1e, 0xff);
constexpr Rgba GAUGE_HALF(0x76, 0x70, 0x24, 0xff);
constexpr Rgba GAUGE_FULL(0x26, 0x76, 0x24, 0xff);

// Charts of the statistics: a sunken sheet of the plan with a faint grid, the axes in bronze
constexpr Rgba CHART_SHEET(0x1d, 0x21, 0x24, 0xff);
constexpr Rgba CHART_GRID(0xc4, 0xa0, 0x6a, 0x26);
constexpr Rgba CHART_AXIS(0xc4, 0xa0, 0x6a, 0x8c);
/// Halo around a curve: dark around light colours, light around dark ones
constexpr Rgba CHART_HALO_DARK(0x1d, 0x21, 0x24, 0xcc);
constexpr Rgba CHART_HALO_LIGHT(0xef, 0xe7, 0xd8, 0x80);
/// Width of the curves (2 units in the original) and of their halo on each side
constexpr float CHART_CURVE_WIDTH = 2.5f;
constexpr float CHART_HALO_WIDTH = 1.f;

// Terracotta of the main actions
constexpr Rgba ACCENT(0xc4, 0x67, 0x3f, 0xff);
constexpr Rgba ACCENT_HOVER(0xd0, 0x6e, 0x43, 0xff);
constexpr Rgba ACCENT_PRESSED(0xa8, 0x55, 0x33, 0xff);
constexpr Rgba ACCENT_SOFT(0xc4, 0x67, 0x3f, 0x33);

/// Shadow of a control (0 1px 0) and of a window (0 6px 18px)
constexpr Rgba SHADOW_SMALL(0, 0, 0, 0x40);
constexpr Rgba SHADOW(0, 0, 0, 0x4d);
constexpr float SHADOW_OFFSET = 6.f;
constexpr float SHADOW_BLUR = 18.f;

/// Corner radii of controls and windows
constexpr float RADIUS_SMALL = 2.f;
constexpr float RADIUS = 3.f;
/// Width of the lines of controls and frames
constexpr float LINE_WIDTH = 1.f;
/// Spacing of the grid of the plan
constexpr float GRID_FINE_STEP = 24.f;
constexpr float GRID_MAJOR_STEP = 120.f;
/// Opacity of a disabled control
constexpr float DISABLED_ALPHA = 0.45f;

/// Letter spacing of the inscription capitals of titles, in units of the font size
constexpr float TITLE_TRACKING = 0.07f;

} // namespace graphicsMod::uiTokens
