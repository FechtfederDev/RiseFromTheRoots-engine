// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/chronicle/Chronicle.h"
#include "graphicsMod/ui/UiPainter.h"
#include <vector>

/// The title page of the main menu as a chronicle (switch ui_menu_chronicle): after the plan of the temple has been
/// traced, the settlement of a recorded game grows in its place in a minute, drawn like the plan (buildings as
/// outlines, roads, the border dotted, carriers as points), fades and the cycle begins anew.
namespace graphicsMod::chronicleMenu {

/// Length of one cycle: the temple traced and held, the chronicle drawn and held, both faded
float getCycleSeconds();

/// What one cycle shows at a time in it (seconds since its start)
struct Phase
{
    /// Part of the temple traced (0..1) and its opacity
    float templeProgress = 0.f, templeAlpha = 0.f;
    /// Game frame of the chronicle (as a part 0..1 of its course) and its opacity
    float chronicleProgress = 0.f, chronicleAlpha = 0.f;
};
Phase getPhase(float seconds);

/// The lines of the chronicle at a game frame, fitted into the room (screen coordinates)
std::vector<uiPainter::Segment> getSegments(const chronicle::Chronicle& chronicle, float gf,
                                            const uiPainter::RectF& room, float alpha, float scale);

/// Draws the title page as a chronicle into the room of the plan of the desktop; false if the switch is off or there is
/// no chronicle (the plan is drawn as before)
bool draw(const uiPainter::RectF& desktop, float alpha);

} // namespace graphicsMod::chronicleMenu
