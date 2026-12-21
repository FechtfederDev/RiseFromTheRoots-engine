// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/zoom/ZoomLens.h"
#include "DrawPoint.h"
#include "graphicsMod/ui/UiFont.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTheme.h"
#include "graphicsMod/ui/UiTokens.h"
#include "ogl/FontStyle.h"
#include <cmath>
#include <cstdio>

namespace graphicsMod::zoomLens {

namespace {
    namespace tok = uiTokens;
    constexpr float RADIUS = 16.f;
    constexpr float HANDLE_LENGTH = 10.f;
    constexpr float GAP = 8.f;
    constexpr float DIAGONAL = 0.70710678f;
    constexpr float VALUE_SIZE = 13.f;
    constexpr float VALUE_SIZE_LONG = 11.f;
} // namespace

std::string formatFactor(const float zoom)
{
    char buffer[16];
    const float tenths = std::round(zoom * 10.f);
    if(std::fabs(zoom * 10.f - tenths) < 0.05f)
        std::snprintf(buffer, sizeof(buffer), "%.1f", static_cast<double>(tenths / 10.f));
    else
        std::snprintf(buffer, sizeof(buffer), "%.2f", static_cast<double>(zoom));
    return buffer;
}

bool draw(const float rightEdge, const float zoom, float& width)
{
    if(!uiTheme::hasFonts())
        return false;
    const float reach = RADIUS + (RADIUS + HANDLE_LENGTH) * DIAGONAL;
    const float cx = rightEdge - reach, cy = BAND_Y;
    const uiPainter::RectF disc(cx - RADIUS, cy - RADIUS, cx + RADIUS, cy + RADIUS);

    uiPainter::dropShadow(disc, RADIUS, 2.f, 8.f, tok::SHADOW);
    // The handle first, the glass above it
    const float hx0 = cx + RADIUS * DIAGONAL, hy0 = cy + RADIUS * DIAGONAL;
    const float hx1 = cx + (RADIUS + HANDLE_LENGTH) * DIAGONAL, hy1 = cy + (RADIUS + HANDLE_LENGTH) * DIAGONAL;
    uiPainter::line(hx0, hy0, hx1, hy1, 6.f, tok::BAR);
    uiPainter::line(hx0, hy0, hx1, hy1, 3.5f, tok::ORNAMENT);
    uiPainter::fillRoundRect(disc, RADIUS, tok::withAlpha(tok::BAR, 0.86f));
    uiPainter::strokeRoundRect(disc, RADIUS, 2.f, tok::ORNAMENT);
    uiPainter::strokeRoundRect(disc.grown(-3.5f), RADIUS - 3.5f, tok::LINE_WIDTH, tok::ORNAMENT_FAINT);

    const std::string text = formatFactor(zoom);
    uiTheme::drawLabel(uiFont::Face::Text, text.size() > 3 ? VALUE_SIZE_LONG : VALUE_SIZE,
                       DrawPoint(static_cast<int>(std::lround(cx)), static_cast<int>(std::lround(cy))), text,
                       FontStyle::CENTER | FontStyle::VCENTER, tok::toArgb(tok::TEXT));
    width = reach + RADIUS + GAP;
    return true;
}

} // namespace graphicsMod::zoomLens
