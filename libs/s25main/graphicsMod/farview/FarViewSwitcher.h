// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "Rect.h"
#include "driver/KeyEvent.h"
#include <string>

class GamePlayer;

namespace graphicsMod::farView::switcher {

/// The way the player switches between the views: two arrows with the name of the view between them at the top of the
/// game screen while the building sites are shown, and a key. It only calls farView::next and farView::previous
/// (FarViewMode) and knows nothing of what a view draws, so the way of switching can change without touching them.

/// The key that switches on to the next view (with Shift: back to the one before)
constexpr char32_t KEY = 'a';
/// The key that chooses the next good of the goods and roads view as a plan (with Shift: the one before)
constexpr char32_t GOODS_KEY = 'w';

/// Where the parts stand on the screen, in pixels of the interface
struct Layout
{
    Rect previous, label, next;
    /// The chooser of the good under it (goods and roads view as a plan)
    Rect goodsPrevious, goodsLabel, goodsNext;
};

enum class Hit
{
    None,
    Previous,
    Next,
    GoodsPrevious,
    GoodsNext
};

/// The parts for a screen of this width, centred at the top
Layout getLayout(unsigned screenWidth);
/// What a click at pos hits (the chooser of the good only if isGoodsShown)
Hit getHit(const Layout& layout, const Position& pos, bool isGoodsShown);

/// Name of the view shown now in the language of the game
std::string getLabel();

/// True while the switcher is shown: while the building sites are shown (FarViewMode::sitesShown), at every zoom
bool isShown();

/// dskGameInterface::msgPaintAfter: draws the switcher if it is shown, for the player of the view
void draw(const GamePlayer& player);
/// dskGameInterface::msgLeftDown: switches if the click hits an arrow (true if so, the click is used up)
bool onClick(const Position& pos);
/// dskGameInterface::msgKeyDown: switches on the key (true if so). Does nothing while the switcher is not shown, so
/// the key goes on to the game as without the mod.
bool onKeyDown(const KeyEvent& ke);

} // namespace graphicsMod::farView::switcher
