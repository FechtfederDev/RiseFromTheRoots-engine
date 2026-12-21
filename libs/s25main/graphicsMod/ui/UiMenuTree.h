// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "UiPainter.h"
#include "UiTokens.h"
#include <string>

/// The main menu as a tree (switch ui_menu_tree): a bronze engraving of a tree at the left edge of the desktop, its
/// branch below the title and its roots winding along the bottom to the right edge, the column of buttons beside the
/// trunk with a symbol left of each text and the chronicle right of it. The pictures come from the folder
/// <RTTR>/menutree: a description (menutree.txt) and for some screen heights a picture of each layer, made from the
/// design of the main menu (canvas of 3840 x 2160 pixels). The layout scales the canvas to the height of the visible
/// desktop, so the left edge, the top and the bottom match on every screen; a narrower screen cuts the roots at the
/// right.
namespace graphicsMod::uiMenuTree {

/// The switch of the new menus (ui_menu_tree) is on
bool isEnabled();
/// The switch is on, the theme of the interface is shown and the pictures of the tree are installed
bool isShown();

/// Rectangle of a button of the column in units of the desktop. originalTop is its top in the layout of the main menu
/// of RttR (800 x 600): the column keeps the gaps of RttR, scaled like the canvas.
uiPainter::RectF getButtonRect(const uiPainter::RectF& visible, int originalTop);

/// Room of the chronicle beside the column, in units of the desktop
uiPainter::RectF getChronicleRoom(const uiPainter::RectF& visible);

/// Draws the tree with its roots and the subtitle onto the visible part of the desktop with the opacity alpha, false if
/// it is not shown
bool draw(const uiPainter::RectF& visible, float alpha);

/// Symbols of the buttons of the main menu and its sub menus, in the order of the picture of the symbols
enum class Symbol
{
    Sprout,
    People,
    Gear,
    Tree,
    Play,
    Book,
    Star,
    Door,
    /// Open book with a bookmark: resume the last game
    OpenBook,
    /// Scroll: load a game
    Scroll,
    /// Folded map with a route and a flag: campaigns
    Map,
    /// Lemniscate: unlimited play
    Infinity,
    /// Clock with an arrow turning back: play a replay
    Rewind,
    /// Arrow turning back
    Back,
    /// Globe: internet lobby
    Globe,
    /// Three linked nodes: local network
    Nodes,
    /// Two points with an arrow between them: direct IP
    Link,
    /// Piece of a puzzle: addons
    Puzzle,
    /// Sliders: common settings
    Sliders,
    /// Eye: graphics settings
    Eye,
    /// Notes: sound and music
    Note,
    /// Keyboard: keyboard layout
    Keyboard,
    /// Magnifier: asset viewer
    Magnifier,
    /// Stacked tiles of the terrain: texture packs
    Tiles
};
/// Width of the symbol and the gap before the text, in units of the desktop
float getSymbolWidth(const uiPainter::RectF& visible);
float getSymbolGap(const uiPainter::RectF& visible);
/// Draws the symbol centred at (x, y) in the colour, nothing if the picture of the symbols lacks it
void drawSymbol(Symbol symbol, const uiPainter::RectF& visible, float x, float y, uiTokens::Rgba color);

/// Forgets the description and the pictures: the next use reads them again from the folder (after it changed)
void reload();

} // namespace graphicsMod::uiMenuTree
