// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Rect.h"
#include <cstdint>
#include <optional>

/// The place of a window of the views that opens on demand (statistics, distribution, transport order): the player
/// moves it by its title bar as the windows of the game. It keeps where he left it for the session (shown state of the
/// interface, nothing of the game, not saved) and stays inside the screen, also when the screen gets smaller.
namespace graphicsMod::farView {

/// What a press of the mouse on a window drags
enum class Grip : uint8_t
{
    None,
    /// The window, by its title bar
    Move
};

/// Where a window stands, if the player moved it
class WindowPlace
{
public:
    WindowPlace() noexcept = default;

    /// The frame of the window on a screen of this size. standard is the frame of the window where nothing was moved,
    /// its place until the player moves the window; no window leaves the screen.
    Rect getFrame(const Extent& screenSize, const Rect& standard) const;
    /// What a press at pos drags on the window at frame: the window if pos is in its title bar
    Grip getGrip(const Rect& frame, const Rect& titleBar, const Position& pos) const;

    /// Begins to drag what the press at pos grips on the window at frame; true if it grips anything
    bool startDrag(const Rect& frame, const Rect& titleBar, const Position& pos);
    /// Moves the window with the mouse at pos on a screen of this size; true while dragging
    bool drag(const Position& pos, const Extent& screenSize);
    /// Ends the drag; true if something was dragged
    bool stopDrag();
    bool isDragging() const { return grip_ != Grip::None; }

    /// Back to the standard place
    void reset();

private:
    std::optional<Position> origin_;
    Grip grip_ = Grip::None;
    /// The mouse and the frame where the drag began
    Position dragStart_;
    Rect dragFrame_;
};

/// The title bar of a window: from its top to the bottom of its heading, across its width
Rect getTitleBar(const Rect& frame, const Rect& heading);
/// Moves a dragged window with the mouse at pos while it is shown and the left button held; lets go of it else (the
/// button may have been let go over a window of the game, where the views do not hear it). True while it is dragged.
bool followMouse(WindowPlace& place, const Position& pos, bool isShown);

} // namespace graphicsMod::farView
