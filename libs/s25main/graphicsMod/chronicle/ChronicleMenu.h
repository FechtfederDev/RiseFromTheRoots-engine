// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/chronicle/Chronicle.h"
#include "graphicsMod/ui/UiPainter.h"
#include <vector>

/// The title page of the main menu as a chronicle (switch ui_menu_chronicle): the settlement of a recorded game grows
/// in a minute, drawn like a plan (buildings as outlines, roads, the border dotted, carriers as points), fades and the
/// next chronicle follows, one after the other through all files of the chronicles folder.
/// While it is shown, the column of buttons of the main menu stands at the left edge. The chronicle takes the room
/// right of it, the whole chronicle fitted into it (ui_menu_chronicle_full 0) or with the HQ at a fixed place (1; 2:
/// the camera follows the growth of the border and only zooms out).
namespace graphicsMod::chronicleMenu {

/// Left edge of the column of buttons while the chronicle is shown, in the units of the layout of RttR (800 x 600):
/// that of the title, which stands in the place of the logo of RttR
constexpr int BUTTON_COLUMN_LEFT = 20;

/// The chronicle is chosen, the theme of the interface is shown and there is a chronicle to draw
bool isShown();
/// Left edge of the column of buttons of the main menu: BUTTON_COLUMN_LEFT while the chronicle is shown, otherwise
/// the original one
int getButtonColumnLeft(int originalLeft);
/// Room of the chronicle on the desktop: right of the column of buttons at the left edge
uiPainter::RectF getRoom(const uiPainter::RectF& desktop);

/// Length of one cycle: the chronicle drawn and held, then faded
float getCycleSeconds();

/// The light on a building finished in the chronicle (registers ui_menu_chronicle_light_ms and _percent): how long it
/// lasts in seconds of the cycle, and its size and opacity to those of the full light (0..1)
struct Light
{
    float seconds, strength;
};
Light getLight();

/// What one cycle shows at a time in it (seconds since its start)
struct Phase
{
    /// Game frame of the chronicle (as a part 0..1 of its course) and its opacity
    float chronicleProgress = 0.f, chronicleAlpha = 0.f;
};
Phase getPhase(float seconds);

/// The lines of the chronicle at a game frame, fitted into the room (screen coordinates)
std::vector<uiPainter::Segment> getSegments(const chronicle::Chronicle& chronicle, float gf,
                                            const uiPainter::RectF& room, float alpha, float scale);

/// Scale (screen pixels per pixel of the world) of the chronicle at a game frame: the same all the time, or following
/// the growth of the border
float getZoom(const chronicle::Chronicle& chronicle, float gf, const uiPainter::RectF& room, bool isGrowing);

/// Part of the world (pixels of the world) in the room as drawn at the scale of the screen: the whole chronicle, or in
/// a room too small for that a part of it at a legible size that follows the newest sites
uiPainter::RectF getShownWorld(const chronicle::Chronicle& chronicle, float gf, const uiPainter::RectF& room,
                               bool isGrowing, float scale);

/// Draws the title page as a chronicle into the room (getRoom of the desktop or another one); false if it is not shown
/// (the plan is drawn as before)
bool draw(const uiPainter::RectF& room, float alpha);

} // namespace graphicsMod::chronicleMenu
