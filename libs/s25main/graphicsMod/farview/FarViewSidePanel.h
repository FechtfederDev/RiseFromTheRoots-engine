// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "Rect.h"
#include "graphicsMod/farview/FarViewWindowPlace.h"

class GamePlayer;

/// The second window of the goods and roads view as a plan, floating at the right of the window of the goods
/// (FarViewGoodsPanel, both placed by FarViewPanels): the transport order (FarViewTransportOrder) under its heading.
/// It folds: a button of the window of the goods opens it, the cross in its corner closes it. The distribution has its
/// own window (FarViewDistribution) with a button beside that one.
namespace graphicsMod::farView::sidePanel {

/// Where the parts of the window stand on the screen, in pixels of the interface
struct Layout
{
    Rect frame;
    /// The heading at the top, right of the cross
    Rect heading;
    /// The room for the transport order
    Rect content;
    /// The button under the content that sets the standard values, as in the window of the game
    Rect standardButton;
    /// The cross in the top left corner that closes the window, as in the windows of the game
    Rect closeButton;
};
/// The window with room for content of this height for a screen of this size, beside the window of the goods unless
/// the player moved it to place
Layout getLayout(const Extent& screenSize, unsigned contentHeight, const WindowPlace& place = WindowPlace());

/// The window is open: shown state of the interface for the session, nothing of the game; closed at first
bool isOpen();
/// Opens or closes the window and lets go of what it dragged; opening it closes the windows of the distribution and of
/// the statistics, which stand at the same place
void setOpen(bool open);
/// True while the window is shown: while it is open, together with the window of the goods
bool isShown();
/// Draws the window for player, if it is shown
void draw(const GamePlayer& player);
/// Closes the window (its cross), begins to move it by its title bar, sets the standard values (the button under the
/// content) or hands the press to the transport order; true if it is inside the window (the press is used up)
bool onLeftDown(const Position& pos, const GamePlayer& player);
/// Moves the window dragged by its title bar or hands the move to the transport order; true while one drags something
bool onMouseMove(const Position& pos, const GamePlayer& player);
/// Lets go of the window or hands the release to the transport order; true if one dragged something
bool onLeftUp(const Position& pos, const GamePlayer& player);

} // namespace graphicsMod::farView::sidePanel
