// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "Rect.h"
#include <cstdint>
#include <optional>
#include <vector>

class GamePlayer;

/// The second window of the goods and roads view as a plan, floating at the right of the window of the goods
/// (FarViewGoodsPanel, both placed by FarViewPanels). Its tabs show the settings of the economy that go
/// with the view: the transport order (FarViewTransportOrder) and the distribution of the goods (FarViewDistribution).
/// It folds: a button of the window of the goods opens it, the cross in its corner closes it. Other views may add
/// their own tabs to it.
namespace graphicsMod::farView::sidePanel {

/// The tabs of the window
enum class Tab : uint8_t
{
    Transport,
    Distribution
};
constexpr unsigned NUM_TABS = 2;

/// A tab with its name at the top of the window
struct TabBox
{
    Rect rect;
    Tab tab;
};
/// Where the parts of the window stand on the screen, in pixels of the interface
struct Layout
{
    Rect frame;
    std::vector<TabBox> tabs;
    /// The room for the content of the chosen tab
    Rect content;
    /// The button under the content that sets the standard values of the chosen tab, as in the windows of the game
    Rect standardButton;
    /// The cross in the top left corner that closes the window, as in the windows of the game
    Rect closeButton;
};
/// The window with room for content of this height for a screen of this size, floating a little off its right edge
/// and centred in its height
Layout getLayout(const Extent& screenSize, unsigned contentHeight);
/// The tab whose name is at pos, if any
std::optional<Tab> getTabAt(const Layout& layout, const Position& pos);

/// The tab shown now: shown state of the interface, nothing of the game
Tab getTab();
/// Shows the tab and lets go of what the tab shown before dragged
void setTab(Tab tab);

/// The window is open: shown state of the interface for the session, nothing of the game; closed at first
bool isOpen();
/// Opens or closes the window and lets go of what its tabs dragged
void setOpen(bool open);
/// True while the window is shown: while it is open, together with the window of the goods
bool isShown();
/// The settings can change for the own player outside a replay, as in the windows of the game
bool canChange(const GamePlayer& player);
/// Draws the window for player, if it is shown
void draw(const GamePlayer& player);
/// Closes the window (its cross), chooses the tab, sets the standard values of the chosen tab (the button under it) or
/// hands the press to the chosen tab; true if it is inside the window (the press is used up)
bool onLeftDown(const Position& pos, const GamePlayer& player);
/// Hands the move to the chosen tab; true while it drags something
bool onMouseMove(const Position& pos, const GamePlayer& player);
/// Hands the release to the chosen tab; true if it dragged something
bool onLeftUp(const Position& pos, const GamePlayer& player);

} // namespace graphicsMod::farView::sidePanel
