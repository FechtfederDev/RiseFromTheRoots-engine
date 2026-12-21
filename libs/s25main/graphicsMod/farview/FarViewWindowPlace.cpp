// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewWindowPlace.h"
#include "CollisionDetection.h"
#include "RTTR_Assert.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTokens.h"
#include <algorithm>

namespace graphicsMod::farView {

namespace {
    namespace tok = uiTokens;

    /// The band along the edges of a resizable window that grips an edge: inside the margin of its content (10)
    constexpr int GRIP_WIDTH = 6;
    /// The square in each corner that grips the corner, as large as the mark in the bottom right one
    constexpr int CORNER_SIZE = 16;
    /// The strokes of the mark in the bottom right corner: their distance and the free space to the corner
    constexpr float GRIP_STROKE_STEP = 4.f;
    constexpr float GRIP_INSET = 3.f;
    constexpr int GRIP_STROKES = 3;
    /// The squares of the button that maximizes: half their side, and how far the second one stands off
    constexpr float SQUARE_HALF = 5.f;
    constexpr float SQUARE_OFFSET = 2.f;

    /// The place of a window of the size moved as far as needed to stand inside the screen, at its top left corner if
    /// the window is larger than the screen
    Position keepOnScreen(const Position& origin, const Extent& size, const Extent& screenSize)
    {
        const int maxX = std::max(0, static_cast<int>(screenSize.x) - static_cast<int>(size.x));
        const int maxY = std::max(0, static_cast<int>(screenSize.y) - static_cast<int>(size.y));
        return Position(std::clamp(origin.x, 0, maxX), std::clamp(origin.y, 0, maxY));
    }

    constexpr int PERCENT = 100;

    Extent getMaxSize(const Extent& screenSize, const Extent& minSize)
    {
        return getMaximizedFrame(screenSize, minSize).getSize();
    }

    /// value within low and high; low wins where they cross
    int limit(const int value, const int low, const int high) { return std::max(low, std::min(value, high)); }

    bool movesLeft(const Grip grip) { return grip == Grip::Left || grip == Grip::TopLeft || grip == Grip::BottomLeft; }
    bool movesRight(const Grip grip)
    {
        return grip == Grip::Right || grip == Grip::TopRight || grip == Grip::BottomRight;
    }
    bool movesTop(const Grip grip) { return grip == Grip::Top || grip == Grip::TopLeft || grip == Grip::TopRight; }
    bool movesBottom(const Grip grip)
    {
        return grip == Grip::Bottom || grip == Grip::BottomLeft || grip == Grip::BottomRight;
    }
} // namespace

Rect WindowPlace::getFrame(const Extent& screenSize, const Rect& standard) const
{
    const Extent minSize = standard.getSize();
    if(isMaximized_)
    {
        const Rect maximized = getMaximizedFrame(screenSize, minSize);
        return Rect(keepOnScreen(maximized.getOrigin(), maximized.getSize(), screenSize), maximized.getSize());
    }
    const Extent size =
      isResizable_ && size_ ? elMin(elMax(*size_, minSize), getMaxSize(screenSize, minSize)) : minSize;
    return Rect(keepOnScreen(origin_.value_or(standard.getOrigin()), size, screenSize), size);
}

Grip WindowPlace::getGrip(const Rect& frame, const Rect& titleBar, const Position& pos) const
{
    if(!isPointInRect(pos, frame))
        return Grip::None;
    if(isResizable_)
    {
        const bool nearLeft = pos.x < frame.left + CORNER_SIZE;
        const bool nearRight = pos.x >= frame.right - CORNER_SIZE;
        const bool nearTop = pos.y < frame.top + CORNER_SIZE;
        const bool nearBottom = pos.y >= frame.bottom - CORNER_SIZE;
        const bool atLeft = pos.x < frame.left + GRIP_WIDTH;
        const bool atRight = pos.x >= frame.right - GRIP_WIDTH;
        const bool atTop = pos.y < frame.top + GRIP_WIDTH;
        const bool atBottom = pos.y >= frame.bottom - GRIP_WIDTH;
        // The whole square of the bottom right corner, where the mark is; the other corners along their edges
        if(nearRight && nearBottom)
            return Grip::BottomRight;
        if((atLeft || atBottom) && nearLeft && nearBottom)
            return Grip::BottomLeft;
        if((atRight || atTop) && nearRight && nearTop)
            return Grip::TopRight;
        if((atLeft || atTop) && nearLeft && nearTop)
            return Grip::TopLeft;
        if(atLeft)
            return Grip::Left;
        if(atRight)
            return Grip::Right;
        if(atTop)
            return Grip::Top;
        if(atBottom)
            return Grip::Bottom;
    }
    return isPointInRect(pos, titleBar) ? Grip::Move : Grip::None;
}

bool WindowPlace::startDrag(const Rect& frame, const Rect& titleBar, const Position& pos, const Extent& minSize)
{
    grip_ = getGrip(frame, titleBar, pos);
    dragStart_ = pos;
    dragFrame_ = frame;
    dragMinSize_ = minSize;
    return isDragging();
}

bool WindowPlace::drag(const Position& pos, const Extent& screenSize)
{
    if(!isDragging())
        return false;
    // Dragging a maximized window goes on from its frame now; a press without a move keeps the size before
    if(isMaximized_)
    {
        isMaximized_ = false;
        origin_ = dragFrame_.getOrigin();
        size_ = dragFrame_.getSize();
    }
    const Position delta = pos - dragStart_;
    if(grip_ == Grip::Move)
    {
        origin_ = keepOnScreen(dragFrame_.getOrigin() + delta, dragFrame_.getSize(), screenSize);
        return true;
    }
    const Extent maxSize = getMaxSize(screenSize, dragMinSize_);
    const auto minWidth = static_cast<int>(dragMinSize_.x);
    const auto minHeight = static_cast<int>(dragMinSize_.y);
    const auto maxWidth = static_cast<int>(maxSize.x);
    const auto maxHeight = static_cast<int>(maxSize.y);
    // The edges dragged move with the mouse, the others stay: the size between the smallest and the largest, the
    // edges on the screen
    int left = dragFrame_.left, right = dragFrame_.right, top = dragFrame_.top, bottom = dragFrame_.bottom;
    if(movesLeft(grip_))
        left = limit(left + delta.x, std::max(0, right - maxWidth), right - minWidth);
    if(movesRight(grip_))
        right = limit(right + delta.x, left + minWidth, std::min(static_cast<int>(screenSize.x), left + maxWidth));
    if(movesTop(grip_))
        top = limit(top + delta.y, std::max(0, bottom - maxHeight), bottom - minHeight);
    if(movesBottom(grip_))
        bottom = limit(bottom + delta.y, top + minHeight, std::min(static_cast<int>(screenSize.y), top + maxHeight));
    origin_ = Position(left, top);
    size_ = Extent(static_cast<unsigned>(right - left), static_cast<unsigned>(bottom - top));
    return true;
}

bool WindowPlace::stopDrag()
{
    const bool wasDragging = isDragging();
    grip_ = Grip::None;
    return wasDragging;
}

void WindowPlace::setMaximized(const bool isMaximized)
{
    isMaximized_ = isResizable_ && isMaximized;
    grip_ = Grip::None;
}

void WindowPlace::reset()
{
    *this = WindowPlace(isResizable_ ? Sizing::Resizable : Sizing::Fixed);
}

Rect getMaximizedFrame(const Extent& screenSize, const Extent& minSize)
{
    const auto width = static_cast<int>(screenSize.x);
    const auto height = static_cast<int>(screenSize.y);
    const int marginX = width * MAXIMIZED_MARGIN_PERCENT / PERCENT;
    const int marginY = height * MAXIMIZED_MARGIN_PERCENT / PERCENT;
    const Extent size = elMax(minSize, Extent(static_cast<unsigned>(std::max(0, width - 2 * marginX)),
                                              static_cast<unsigned>(std::max(0, height - 2 * marginY))));
    return Rect(Position((width - static_cast<int>(size.x)) / 2, (height - static_cast<int>(size.y)) / 2), size);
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

void drawResizeGrip(const Rect& frame, const bool isActive)
{
    const tok::Rgba color = isActive ? tok::ORNAMENT : tok::LINE;
    const float right = static_cast<float>(frame.right) - GRIP_INSET;
    const float bottom = static_cast<float>(frame.bottom) - GRIP_INSET;
    for(int stroke = 1; stroke <= GRIP_STROKES; ++stroke)
    {
        const float length = GRIP_STROKE_STEP * static_cast<float>(stroke);
        uiPainter::line(right - length, bottom, right, bottom - length, tok::LINE_WIDTH, color);
    }
}

void drawMaximizeButton(const Rect& button, const bool isMaximized)
{
    const uiPainter::RectF r = uiPainter::toRectF(button);
    const bool isHovered = isPointInRect(VIDEODRIVER.getMousePos(), button);
    if(isHovered)
        uiPainter::fillRoundRect(r, tok::RADIUS, tok::SURFACE_HOVER);
    const tok::Rgba color = isHovered ? tok::TEXT : tok::ORNAMENT;
    const float cx = (r.left + r.right) / 2.f, cy = (r.top + r.bottom) / 2.f;
    const auto drawSquare = [color](const float x, const float y) {
        const uiPainter::RectF square(x - SQUARE_HALF, y - SQUARE_HALF, x + SQUARE_HALF, y + SQUARE_HALF);
        uiPainter::strokeRoundRect(square, 0.f, tok::LINE_WIDTH, color);
    };
    if(isMaximized)
    {
        drawSquare(cx + SQUARE_OFFSET, cy - SQUARE_OFFSET);
        drawSquare(cx - SQUARE_OFFSET, cy + SQUARE_OFFSET);
    } else
        drawSquare(cx, cy);
}

} // namespace graphicsMod::farView
