// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "graphicsMod/ui/UiPainter.h"

/// Small drawings of the window of the military view in lines and plain shapes of the theme: soldiers standing and
/// fighting, the gate of a building, the symbol of a zone of the country and the slider of a setting. Each figure
/// stands on its foot point and is about FIGURE_HEIGHT units high at scale 1. Display only.
namespace graphicsMod::farView::militaryDrawings {

/// The height of a figure at scale 1, in units of the interface (head to foot, the spear reaches a little higher)
constexpr float FIGURE_HEIGHT = 31.f;

/// The colours of the drawings: the own soldiers in bronze, the own attackers in terracotta, the enemy in red
constexpr uiTokens::Rgba BRONZE = uiTokens::ORNAMENT;
constexpr uiTokens::Rgba BRONZE_LIGHT(0xc4, 0xa0, 0x6a, 0xff);
constexpr uiTokens::Rgba ATTACKER = uiTokens::ACCENT;
constexpr uiTokens::Rgba ENEMY(0xb0, 0x39, 0x2a, 0xff);

/// A soldier standing with his spear: filled where he is, a faint outline where a place is free
void drawSoldier(const PointF& foot, float scale, uiTokens::Rgba color, bool isPresent);
/// A soldier lunging with his sword held out, to the right or to the left
void drawFighter(const PointF& foot, float scale, uiTokens::Rgba color, bool facesRight);
/// The spark where two blades meet
void drawSpark(const PointF& centre, float radius);
/// A piece of wall with a gate and battlements
void drawGate(const PointF& foot, float scale, uiTokens::Rgba color);

/// The zones of the country by their distance to the enemy, as the military settings name them
enum class Zone
{
    Border,
    Centre,
    Interior
};
/// The symbol of a zone in the box: the enemy land as a red wave at the top and three bands under it, the band of the
/// zone lit, the nearer to the wave the nearer the zone is to the enemy
void drawZoneSymbol(const uiPainter::RectF& box, Zone zone);

/// The handle of a slider: as wide as this and as high as the slider
constexpr float HANDLE_WIDTH = 8.f;
/// A slider on the track (its height is that of the handle) with value of scale steps: a rail, lit up to the handle
void drawSlider(const uiPainter::RectF& track, unsigned value, unsigned scale);
/// The x of the handle of a slider on the track with value of scale steps
float getHandleX(const uiPainter::RectF& track, unsigned value, unsigned scale);

/// The symbol of the statistics: three bars rising in the box
void drawChartSymbol(const uiPainter::RectF& box, uiTokens::Rgba color);

} // namespace graphicsMod::farView::militaryDrawings
