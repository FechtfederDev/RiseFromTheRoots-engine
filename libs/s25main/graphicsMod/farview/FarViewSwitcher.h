// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "Rect.h"
#include "driver/KeyEvent.h"
#include <array>
#include <optional>
#include <string>
#include <vector>

class GamePlayer;
struct MouseCoords;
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

/// Where the parts stand on the screen, in pixels of the interface
struct Layout
{
    Rect previous, label, next;
};

enum class Hit
{
    None,
    Previous,
    Next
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
/// A window of the views drew its frame (panels::drawFrame): it covers the map there until the windows are drawn anew
void addWindowFrame(const Rect& frame);
/// pos is on a window of the views drawn this frame, so not on the map
bool isOverWindow(const Position& pos);
/// The frames of the windows of the views drawn this frame
const std::vector<Rect>& getWindowFrames();
/// dskGameInterface::msgLeftDown: switches if the click hits an arrow (true if so, the click is used up); viewer is
/// the view of the own player, whose settings a window of a view may change
bool onClick(const Position& pos, GameWorldViewer& viewer);
/// dskGameInterface::msgMouseMove: true if a part of the switcher uses the move (then the map does not scroll)
bool onMouseMove(const Position& pos, const GamePlayer& player);
/// dskGameInterface::msgLeftUp: true if a part of the switcher uses the release of the button
bool onLeftUp(const MouseCoords& mc, const GamePlayer& player);
/// dskGameInterface::msgKeyDown: switches on the key or on Tab (true if so). Does nothing while the switcher is not
/// shown, so the key goes on to the game as without the mod. Tab only while the game screen itself has the keys
/// (isScreenActive: no window, where Tab may move between fields or a chat takes it) and without Alt and Ctrl, which
/// the window manager of the system may use with Tab.
bool onKeyDown(const KeyEvent& ke, bool isScreenActive);
/// dskGameInterface: a game starts without a view and without the goods and the workshops picked in the windows of the
/// last game; the building sites shown or not as the aid of the game stands
void startGame(bool sitesShown);

/// The windows that open beside the window of a view, one at a time: opening one closes the others
enum class SideWindow
{
    Transport,
    Distribution,
    Statistics
};

/// A window shown with the views. The switcher draws the windows in the order of WINDOWS, each over those before it,
/// and passes the mouse to them the topmost first until one uses it. A function a window does not take is null.
struct Window
{
    void (*draw)(const GamePlayer& player) = nullptr;
    /// The views are not shown: what the window keeps only while it is open goes
    void (*close)() = nullptr;
    /// True if the window uses the press of the button (the click is used up)
    bool (*onLeftDown)(const Position& pos, GameWorldViewer& viewer) = nullptr;
    /// True if the window uses the move (then the map does not scroll)
    bool (*onMouseMove)(const Position& pos, const GamePlayer& player) = nullptr;
    /// True if the window uses the release of the button
    bool (*onLeftUp)(const MouseCoords& mc, const GamePlayer& player) = nullptr;
    /// Draws what lies over all windows (a tooltip)
    void (*drawOver)() = nullptr;
    /// A window at the left edge of the screen: its frame while it is shown, the windows beside stand at its right
    std::optional<Rect> (*getLeftFrame)(const Extent& screenSize) = nullptr;
    /// A window beside: which one it is, whether it is open, and opening or closing it
    std::optional<SideWindow> side;
    bool (*isOpen)() = nullptr;
    void (*setOpen)(bool open) = nullptr;
    /// A window beside that covers the windows at the left while it is drawn as large as it gets: they are neither
    /// drawn nor hear the mouse then
    bool (*coversLeftWindows)() = nullptr;
};

constexpr unsigned NUM_WINDOWS = 5;
/// The windows of the views, named in FarViewWindows.cpp: the switcher and the windows reach each other through it
/// without knowing each other
extern const std::array<Window, NUM_WINDOWS> WINDOWS;

} // namespace graphicsMod::farView::switcher
