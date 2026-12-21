// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "Rect.h"
#include "driver/KeyEvent.h"
#include <string>

class GamePlayer;
class GameWorldViewer;

namespace graphicsMod::farView::switcher {

/// The way the player switches between the views: two arrows with the name of the view between them at the top of the
/// game screen while the building sites are shown, and a key. It only calls farView::next and farView::previous
/// (FarViewMode) and knows nothing of what a view draws, so the way of switching can change without touching them.

/// The key that switches on to the next view (with Shift: back to the one before)
constexpr char32_t KEY = 'a';
/// The key that chooses the next good of the goods and roads view as a plan (with Shift: the one before); the window
/// of the goods (FarViewGoodsPanel) chooses them with the mouse
constexpr char32_t GOODS_KEY = 'w';

/// Where the parts stand on the screen, in pixels of the interface: the arrows round the name and the button of the
/// window of the distribution (FarViewDistribution) at their right, so it is one click away in every view
struct Layout
{
    Rect previous, label, next, distribution;
};

enum class Hit
{
    None,
    Previous,
    Next,
    Distribution
};

/// The parts for a screen of this width, centred at the top
Layout getLayout(unsigned screenWidth);
/// What a click at pos hits
Hit getHit(const Layout& layout, const Position& pos);

/// Name of the view shown now in the language of the game
std::string getLabel();

/// True while the switcher is shown: while the building sites are shown (FarViewMode::sitesShown), at every zoom
bool isShown();

/// dskGameInterface::msgPaintAfter: draws the switcher if it is shown, for the player of the view
void draw(const GamePlayer& player);
/// dskGameInterface::msgLeftDown: switches if the click hits an arrow, opens or closes the window of the distribution
/// if it hits its button (true if so, the click is used up); viewer is
/// the view of the own player, whose settings a window of a view may change
bool onClick(const Position& pos, GameWorldViewer& viewer);
/// dskGameInterface::msgMouseMove: true if a part of the switcher uses the move (then the map does not scroll)
bool onMouseMove(const Position& pos, const GamePlayer& player);
/// dskGameInterface::msgLeftUp: true if a part of the switcher uses the release of the button
bool onLeftUp(const Position& pos, const GamePlayer& player);
/// dskGameInterface::msgKeyDown: switches on the key or on Tab (true if so). Does nothing while the switcher is not
/// shown, so the key goes on to the game as without the mod. Tab only while the game screen itself has the keys
/// (isScreenActive: no window, where Tab may move between fields or a chat takes it) and without Alt and Ctrl, which
/// the window manager of the system may use with Tab.
bool onKeyDown(const KeyEvent& ke, bool isScreenActive);
/// dskGameInterface: a game starts without a view and without the goods and the workshops picked in the windows of the
/// last game; the building sites shown or not as the aid of the game stands
void startGame(bool sitesShown);

} // namespace graphicsMod::farView::switcher
