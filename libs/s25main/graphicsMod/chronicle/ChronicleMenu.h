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
/// While it is shown, the column of buttons of the main menu stands at the left edge and the temple and the chronicle
/// take the room right of it.
namespace graphicsMod::chronicleMenu {

/// Left edge of the column of buttons while the chronicle is shown, in the units of the layout of RttR (800 x 600):
/// that of the title, which stands in the place of the logo of RttR
constexpr int BUTTON_COLUMN_LEFT = 20;

/// The chronicle is chosen, the theme of the interface is shown and there is a chronicle to draw
bool isShown();
/// Left edge of the column of buttons of the main menu: BUTTON_COLUMN_LEFT while the chronicle is shown, otherwise
/// the original one
int getButtonColumnLeft(int originalLeft);
/// Room of the temple and the chronicle on the desktop, right of the column of buttons at the left edge
uiPainter::RectF getRoom(const uiPainter::RectF& desktop);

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

/// Draws the title page as a chronicle into its room on the desktop; false if it is not shown (the plan is drawn as
/// before)
bool draw(const uiPainter::RectF& desktop, float alpha);

} // namespace graphicsMod::chronicleMenu
