// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewWindowPlace.h"
#include "CollisionDetection.h"
#include "RTTR_Assert.h"
#include "drivers/VideoDriverWrapper.h"
#include <algorithm>

namespace graphicsMod::farView {

namespace {
    /// The place of a window of the size moved as far as needed to stand inside the screen, at its top left corner if
    /// the window is larger than the screen
    Position keepOnScreen(const Position& origin, const Extent& size, const Extent& screenSize)
    {
        const int maxX = std::max(0, static_cast<int>(screenSize.x) - static_cast<int>(size.x));
        const int maxY = std::max(0, static_cast<int>(screenSize.y) - static_cast<int>(size.y));
        return Position(std::clamp(origin.x, 0, maxX), std::clamp(origin.y, 0, maxY));
    }
} // namespace

Rect WindowPlace::getFrame(const Extent& screenSize, const Rect& standard) const
{
    const Extent size = standard.getSize();
    return Rect(keepOnScreen(origin_.value_or(standard.getOrigin()), size, screenSize), size);
}

Grip WindowPlace::getGrip(const Rect& frame, const Rect& titleBar, const Position& pos) const
{
    if(!isPointInRect(pos, frame))
        return Grip::None;
    return isPointInRect(pos, titleBar) ? Grip::Move : Grip::None;
}

bool WindowPlace::startDrag(const Rect& frame, const Rect& titleBar, const Position& pos)
{
    grip_ = getGrip(frame, titleBar, pos);
    dragStart_ = pos;
    dragFrame_ = frame;
    return isDragging();
}

bool WindowPlace::drag(const Position& pos, const Extent& screenSize)
{
    if(!isDragging())
        return false;
    origin_ = keepOnScreen(dragFrame_.getOrigin() + (pos - dragStart_), dragFrame_.getSize(), screenSize);
    return true;
}

bool WindowPlace::stopDrag()
{
    const bool wasDragging = isDragging();
    grip_ = Grip::None;
    return wasDragging;
}

void WindowPlace::reset()
{
    *this = WindowPlace();
}

Rect getTitleBar(const Rect& frame, const Rect& heading)
{
    RTTR_Assert(heading.bottom >= frame.top);
    return Rect(frame.getOrigin(), Extent(frame.getSize().x, heading.bottom - frame.top));
}

bool followMouse(WindowPlace& place, const Position& pos, const bool isShown)
{
    if(!place.isDragging())
        return false;
    if(!isShown || !VIDEODRIVER.isLeftDown())
    {
        place.stopDrag();
        return false;
    }
    return place.drag(pos, VIDEODRIVER.getRenderSize());
}

} // namespace graphicsMod::farView
