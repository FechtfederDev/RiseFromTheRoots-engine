// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "UiPainter.h"
#include "UiTokens.h"
#include <array>
#include <chrono>
#include <optional>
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
/// it is not shown. isStill draws the still of the reproducible frames (roots grown, no wave, sap and mist) for screens
/// that are drawn too rarely to move smoothly
bool draw(const uiPainter::RectF& visible, float alpha, bool isStill = false);

/// A tree drawn at lastDrawn is still on the screen at now, so a menu made now continues it instead of fading it in
bool isContinued(std::optional<std::chrono::steady_clock::time_point> lastDrawn,
                 std::chrono::steady_clock::time_point now);
/// The tree was drawn in the last frame before now (see isContinued)
bool wasDrawnJustNow();

/// Places of the two pictures of the roots of the decoration of a page of the menus without the tree, at the bottom of
/// the visible part of the desktop: one at the left edge, one at the right edge on any width, both diving under the
/// line of the frame at frameBottom. None while the tree is not shown or without the pictures of the decoration.
std::optional<std::array<uiPainter::RectF, 2>> getRootDecoration(const uiPainter::RectF& visible, float frameBottom);
/// Place of the roots coming in over the left edge with young branches, at the left bottom corner of a
/// page with its content from contentLeft (units of the desktop)
struct CornerPlace
{
    uiPainter::RectF picture;
    /// The roots along the bottom begin here, right of the corner
    float rootsLeft;
};
/// None while the decoration is not shown or without the picture of the corner
std::optional<CornerPlace> getCornerDecoration(const uiPainter::RectF& visible, float frameBottom, float contentLeft);
/// Draws the roots of the decoration (getRootDecoration). Nothing and false where there are none or where they would
/// reach above contentBottom (a page that fills the screen keeps its bottom). With cornerContentLeft the corner
/// (getCornerDecoration) takes the place of the left part of the roots along the bottom.
bool drawRootDecoration(const uiPainter::RectF& visible, float frameBottom, float contentBottom, float alpha,
                        std::optional<float> cornerContentLeft = std::nullopt);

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
    Tiles,
    /// Flag set on a pole: create a game
    Flag,
    /// Two arrows against each other: swap places
    Swap,
    /// Signs of the nations: laurel wreath, longship, torii, shield with spear, ziggurat
    Romans,
    Vikings,
    Japanese,
    Africans,
    Babylonians,
    /// Quill: own maps
    Quill,
    /// Three waves: maps for seafaring
    Waves,
    /// Three dots: other maps
    Dots,
    /// Die: random map
    Dice,
    /// Arrow to the right: continue
    Forward,
    /// Plus in a circle: more to add
    Plus,
    /// Lines with a dot: show as a table
    List,
    /// Four tiles: show as pictures
    Grid
};
/// Width of the symbol and the gap before the text, in units of the desktop
float getSymbolWidth(const uiPainter::RectF& visible);
float getSymbolGap(const uiPainter::RectF& visible);
/// The picture of the symbols has the symbol (an older picture lacks the later ones)
bool hasSymbol(Symbol symbol, const uiPainter::RectF& visible);
/// Draws the symbol centred at (x, y) in the colour, nothing if the picture of the symbols lacks it. cellSize: side of
/// the square cell of the symbol in units of the desktop, 0 for its size on the canvas of the visible part.
void drawSymbol(Symbol symbol, const uiPainter::RectF& visible, float x, float y, uiTokens::Rgba color,
                float cellSize = 0.f);

/// Side of the cell of a start position on a map in units of the desktop. scale: of the canvas of the page
float getStartMarkSize(float scale, float lineHeight);
/// Marks a start position on a map: the symbol in the colour of its player (0xAARRGGBB) with an edge, so that it
/// stands out from any ground. A dot if the picture of the symbols lacks it.
void drawStartMark(Symbol symbol, const uiPainter::RectF& visible, float x, float y, unsigned playerColor, float alpha,
                   float size);

/// Forgets the description and the pictures: the next use reads them again from the folder (after it changed)
void reload();

} // namespace graphicsMod::uiMenuTree
