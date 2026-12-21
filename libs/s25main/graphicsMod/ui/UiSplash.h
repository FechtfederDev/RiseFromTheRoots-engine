// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "UiPainter.h"
#include <optional>

/// The tributes on the splash screen of the interface theme (register ui_splash_tributes): the logo of Return to the
/// Roots, on which the mod builds, and a paw print with a name in memory of a dog. Both are pictures from the data
/// folder of RTTR; a picture that cannot be read is left out.
namespace graphicsMod::uiSplash {

/// Where the tributes stand on the splash screen
enum class Layout
{
    /// Neither is shown
    None,
    /// The logo in the middle above the line of origin at the foot, the paw in the lower right corner
    Foot,
    /// The logo in the middle below the subtitle, the paw in the lower right corner
    BelowTitle,
    /// The logo in the lower left corner and the paw in the lower right one, the line of origin between them
    Corners
};

/// Layout chosen in the register
Layout getLayout();

/// What the splash screen shows besides the tributes (units of the interface)
struct Room
{
    uiPainter::RectF desktop;
    /// Bottom of the subtitle below the name of the mod
    float subtitleBottom;
    /// Top and bottom of the line of origin at the foot
    float originTop, originBottom;
};

/// Places of the tributes on the desktop (units of the interface)
struct Places
{
    std::optional<uiPainter::RectF> logo, paw;
    /// Middle and bottom of the name below the paw
    PointF name{0.f, 0.f};
};

/// Where the tributes of the layout stand in the room; the pictures keep their aspect (width to height)
Places getPlaces(const Room& room, Layout layout, float logoAspect, float pawAspect);

/// Draws the tributes of the layout in the register on the splash screen
void draw(const Room& room);

} // namespace graphicsMod::uiSplash
