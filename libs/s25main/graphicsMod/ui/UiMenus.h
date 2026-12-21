// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "UiPainter.h"
#include <vector>

/// Decorations of the desktops of the menus in the interface theme: the frieze at the bottom, the title page with the
/// inscription and the origin of the game, the plan drawing beside the buttons. Lengths in units of the interface.
namespace graphicsMod::uiMenus {

/// Frame of the plan around a desktop: two bronze hairlines; with a status line (the version texts of RttR on the main
/// menu and its pages) the status line as a bar with a meander frieze above it
void drawDesktopFrame(const uiPainter::RectF& desktop, bool hasStatusLine, float scale);
/// The inner, lower hairline of that frame
float getDesktopFrameBottom(const uiPainter::RectF& desktop, bool hasStatusLine);
/// Ground of the plan over the desktop, slate with its fine and its coarse grid, and the frame (drawDesktopFrame)
/// around the part of it on the screen
void drawDesktopGround(const uiPainter::RectF& desktop, const uiPainter::RectF& onScreen, bool hasStatusLine,
                       float scale);

/// Title of the title page in place of the logo of RttR: the name in inscription capitals, a terracotta stroke and the
/// subtitle (an HD mod for RttR). False without the fonts of the theme.
bool drawTitle(const uiPainter::RectF& logo);

/// Splash screen in place of the picture of RttR while the game loads: the name of the mod and its subtitle in the
/// middle of the desktop, the origin of the game below. False without the fonts of the theme.
bool drawSplash(const uiPainter::RectF& desktop);

/// A line of the plan drawing in coordinates of the drawing (0..PLAN_WIDTH x 0..PLAN_HEIGHT)
struct PlanLine
{
    enum class Kind
    {
        /// Outlines of the building
        Outline,
        /// Dimension and centre lines
        Measure,
        /// Construction circles
        Construction
    };
    PlanLine(float startX, float startY, float endX, float endY, Kind lineKind)
        : x0(startX), y0(startY), x1(endX), y1(endY), kind(lineKind)
    {}
    float x0, y0, x1, y1;
    Kind kind;
};
constexpr float PLAN_WIDTH = 100.f;
constexpr float PLAN_HEIGHT = 92.f;
/// The lines of the drawing (front of a temple with its dimensions) in the order they are drawn
const std::vector<PlanLine>& getPlanLines();

/// Room of the plan drawing on a desktop: beside the buttons of the title page, between the title and the status line
uiPainter::RectF getPlanRoom(const uiPainter::RectF& desktop);
/// Plan drawing as large as it fits into the room, centred, traced up to the progress (0..1), with the opacity alpha
void drawPlan(const uiPainter::RectF& room, float progress, float alpha);

} // namespace graphicsMod::uiMenus
