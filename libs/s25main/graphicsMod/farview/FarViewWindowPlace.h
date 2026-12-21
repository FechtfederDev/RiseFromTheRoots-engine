// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Rect.h"
#include <cstdint>
#include <optional>

/// The place of a window of the views (the windows at the left of the views, statistics, distribution, transport
/// order): the player moves it by its title bar as the windows of the game and, if it may, draws it larger at its edges
/// and corners up to the screen less a margin all round. It keeps where he left it for the session (shown state of the
/// interface, nothing of the game, not saved) and stays inside the screen, also when the screen gets smaller.
namespace graphicsMod::farView {

/// What a press of the mouse on a window drags
enum class Grip : uint8_t
{
    None,
    /// The window, by its title bar
    Move,
    /// An edge or a corner of a resizable window
    Left,
    Right,
    Top,
    Bottom,
    TopLeft,
    TopRight,
    BottomLeft,
    BottomRight
};

/// Free space round a window drawn as large as it gets, at each edge in percent of the width or the height of the
/// screen: the frame of the game screen and some of the map stay in sight round it
constexpr int MAXIMIZED_MARGIN_PERCENT = 8;
/// The frame of a window drawn as large as it gets on a screen of this size: the screen less MAXIMIZED_MARGIN_PERCENT
/// at each edge, in its middle; at least minSize
Rect getMaximizedFrame(const Extent& screenSize, const Extent& minSize);

/// Where a window stands, if the player moved it, and how large it is, if he drew it larger
class WindowPlace
{
public:
    /// The window draws larger at its edges or keeps the size its content gives it
    enum class Sizing : uint8_t
    {
        Fixed,
        Resizable
    };
    explicit WindowPlace(Sizing sizing = Sizing::Fixed) noexcept : isResizable_(sizing == Sizing::Resizable) {}

    /// The frame of the window on a screen of this size. standard is the frame of the window where nothing was moved:
    /// its place until the player moves the window, its size the smallest the window gets. A resizable window gets at
    /// most the size of getMaximizedFrame (or its standard size if that is larger); no window leaves the screen.
    Rect getFrame(const Extent& screenSize, const Rect& standard) const;
    /// What a press at pos drags on the window at frame: an edge or a corner if the window is resizable, else the
    /// window if pos is in its title bar
    Grip getGrip(const Rect& frame, const Rect& titleBar, const Position& pos) const;

    /// Begins to drag what the press at pos grips on the window at frame, an edge keeping the window at least minSize;
    /// true if it grips anything
    bool startDrag(const Rect& frame, const Rect& titleBar, const Position& pos, const Extent& minSize = Extent(0, 0));
    /// Moves the window or its edge with the mouse at pos on a screen of this size; true while dragging
    bool drag(const Position& pos, const Extent& screenSize);
    /// Ends the drag; true if something was dragged
    bool stopDrag();
    bool isDragging() const { return grip_ != Grip::None; }

    Grip getDragged() const { return grip_; }

    /// The window stands at getMaximizedFrame; switching back gives the place and the size before. Only a resizable
    /// window does so.
    bool isMaximized() const { return isMaximized_; }
    void setMaximized(bool isMaximized);
    /// Back to the standard place and size
    void reset();

private:
    bool isResizable_;
    bool isMaximized_ = false;
    std::optional<Position> origin_;
    std::optional<Extent> size_;
    Grip grip_ = Grip::None;
    /// The mouse, the frame and the smallest size where the drag began
    Position dragStart_;
    Rect dragFrame_;
    Extent dragMinSize_;
};

/// The title bar of a window: from its top to the bottom of its heading, across its width
Rect getTitleBar(const Rect& frame, const Rect& heading);
/// Moves a dragged window with the mouse at pos while it is shown and the left button held; lets go of it else (the
/// button may have been let go over a window of the game, where the views do not hear it). True while it is dragged.
bool followMouse(WindowPlace& place, const Position& pos, bool isShown);
/// The mark in the bottom right corner of a resizable window, lighter while the mouse is on it or it is dragged
void drawResizeGrip(const Rect& frame, bool isActive);
/// The button that draws a resizable window as large as it gets and back: in the frame like the cross, a square, two
/// while it is maximized
void drawMaximizeButton(const Rect& button, bool isMaximized);

} // namespace graphicsMod::farView
