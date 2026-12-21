// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include <optional>

class GuiScale;

/// Emulates the warps of a drag where warping the system pointer is unreliable (e.g. Wayland, where a warp is
/// applied asynchronously and motion meanwhile is still reported relative to the old pointer position).
/// While dragging, the game warps the pointer back after each motion. Such a warp holds the pointer: the system
/// pointer is not moved, the reported position follows the motion of the system pointer from the warped position.
/// Other warps, e.g. the smart cursor jumping onto a button, are left to the system pointer.
/// When the held system pointer moves away from the center of the window, it is warped once to the other side of the
/// center, so the drag does not end at the edge. Motion is then taken relative to whichever position, before or after
/// that warp, is closer, so neither the warp nor motion reported late relative to the old position moves against the
/// drag.
class PointerHold
{
public:
    bool isHeld() const { return isHeld_; }
    /// Position reported to the game in view space
    Position getPos() const { return pos_; }

    /// Start dispatching a motion of the system pointer to screenPos, isDragging if a mouse button is held
    void beginMotion(Position screenPos, bool isDragging);
    void endMotion() { isInDragMotion_ = false; }
    /// Handle a warp to viewPos. Returns false if the system pointer has to be warped,
    /// true if the warp only sets the reported position (pointer held during a drag)
    bool warp(Position viewPos);
    /// Motion of the held system pointer to screenPos. Returns the reported position, kept inside the view
    Position move(Position screenPos, const GuiScale& guiScale, Extent viewSize);
    /// Call after a motion of the held system pointer. If it moved too far from the center of the window (windowSize
    /// in screen space), returns the screen position the system pointer has to be warped to
    std::optional<Position> recenter(Extent windowSize);
    /// Stop holding. Returns the view position to warp the system pointer to
    Position release();

private:
    /// A warp of the held system pointer back towards the center of the window, not necessarily applied yet
    struct Recenter
    {
        Position target;
        /// Whether motion relative to the target was seen
        bool hasLanded = false;
        /// Last position reported relative to the position before the warp, as long as such motion is expected
        Position oldScreenPos;
        /// Motions since the warp: before landing to retry it, after landing to stop expecting late motion
        unsigned numMotions = 0;
    };

    /// Screen position the motion to screenPos is relative to. Updates the positions of the system pointer
    Position getMotionStart(Position screenPos);

    bool isHeld_ = false;
    bool isInDragMotion_ = false;
    Position pos_ = Position(0, 0);
    /// Last position of the system pointer in screen space
    Position screenPos_ = Position(0, 0);
    /// Motion in view pixels not reported yet because it is less than a pixel
    PointF remainder_ = PointF(0, 0);
    std::optional<Recenter> recenter_;
};
