// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "driver/PointerHold.h"
#include "RTTR_Assert.h"
#include "driver/GuiScale.h"
#include <algorithm>
#include <cstdlib>
#include <utility>

namespace {
/// A motion this close to the target of a warp is the echo of the warp, possibly off by rounding of the scale
constexpr int echoTolerance = 2;
/// Motions without landing after which a warp is retried
constexpr unsigned numMotionsToRetry = 16;
/// Motions after landing during which motion relative to the position before the warp is still expected
constexpr unsigned numMotionsWithLateMotion = 64;
/// The held system pointer is warped back when it is farther from the center than the window size divided by this,
/// to the same distance on the other side of the center. So it stays far from the edge, where its motion would end
/// if the warp lands late, while the positions before and after the warp stay a quarter of the window size apart to
/// tell motion before and after it apart
constexpr int centerDistanceDivisor = 8;

int getDistance(const Position a, const Position b)
{
    return std::max(std::abs(a.x - b.x), std::abs(a.y - b.y));
}
} // namespace

void PointerHold::beginMotion(const Position screenPos, const bool isDragging)
{
    if(!isHeld_)
        screenPos_ = screenPos;
    isInDragMotion_ = isDragging;
}

bool PointerHold::warp(const Position viewPos)
{
    if(!isHeld_ && !isInDragMotion_)
        return false;
    if(!isHeld_)
    {
        isHeld_ = true;
        remainder_ = PointF(0, 0);
    }
    pos_ = viewPos;
    return true;
}

Position PointerHold::getMotionStart(const Position screenPos)
{
    if(recenter_)
    {
        Recenter& rc = *recenter_;
        if(!rc.hasLanded)
        {
            const int distanceToTarget = getDistance(screenPos, rc.target);
            if(distanceToTarget < getDistance(screenPos, screenPos_))
            {
                rc.hasLanded = true;
                rc.oldScreenPos = std::exchange(screenPos_, screenPos);
                rc.numMotions = 0;
                // The echo of the warp is no motion. Without an echo the motion starts at the target
                return distanceToTarget <= echoTolerance ? screenPos : rc.target;
            }
            ++rc.numMotions;
        } else if(getDistance(screenPos_, rc.oldScreenPos) <= getDistance(screenPos_, rc.target))
        {
            // The system pointer moved back towards the old position, which can no longer be told apart
            recenter_.reset();
        } else if(getDistance(screenPos, rc.oldScreenPos) < getDistance(screenPos, screenPos_))
        {
            // Reported late, relative to the position before the warp
            return std::exchange(rc.oldScreenPos, screenPos);
        } else if(++rc.numMotions >= numMotionsWithLateMotion)
            recenter_.reset();
    }
    return std::exchange(screenPos_, screenPos);
}

Position PointerHold::move(const Position screenPos, const GuiScale& guiScale, const Extent viewSize)
{
    RTTR_Assert(isHeld_);
    const Position motionStart = getMotionStart(screenPos);
    const PointF delta = guiScale.screenToView<PointF>(screenPos - motionStart) + remainder_;
    // Truncating towards zero keeps the remainder below one pixel in either direction
    const Position wholeDelta(Position::Truncate, delta);
    remainder_ = delta - PointF(wholeDelta);
    pos_ += wholeDelta;
    if(viewSize.x > 0u && viewSize.y > 0u)
        pos_ = elMin(elMax(pos_, Position(0, 0)), Position(viewSize) - Position(1, 1));
    return pos_;
}

std::optional<Position> PointerHold::recenter(const Extent windowSize)
{
    if(!isHeld_ || windowSize.x == 0u || windowSize.y == 0u)
        return std::nullopt;
    const Position center = Position(windowSize) / 2;
    const Position maxDistance = Position(windowSize) / centerDistanceDivisor;
    const Position offset = screenPos_ - center;
    const bool isOutsideX = std::abs(offset.x) > maxDistance.x;
    const bool isOutsideY = std::abs(offset.y) > maxDistance.y;
    if(!isOutsideX && !isOutsideY)
        return std::nullopt;
    if(recenter_ && !recenter_->hasLanded)
    {
        // Retry a warp that did not land, the motion is still taken relative to the system pointer
        if(recenter_->numMotions < numMotionsToRetry)
            return std::nullopt;
        recenter_->numMotions = 0;
        return recenter_->target;
    }
    recenter_ = Recenter();
    // Mirror the coordinates too far from the center to the other side, so the hand moves the pointer across the
    // center before the next warp. Never exactly the center: SDL 3 emulates repeated warps there by relative mode.
    // Inside the range by twice the tolerance of the echo, so an echo off by rounding does not warp again
    const Position targetDistance = elMax(maxDistance - Position(2 * echoTolerance, 2 * echoTolerance), Position(1, 1));
    recenter_->target = screenPos_;
    if(isOutsideX)
        recenter_->target.x = center.x + (offset.x > 0 ? -targetDistance.x : targetDistance.x);
    if(isOutsideY)
        recenter_->target.y = center.y + (offset.y > 0 ? -targetDistance.y : targetDistance.y);
    return recenter_->target;
}

Position PointerHold::release()
{
    isHeld_ = false;
    recenter_.reset();
    return pos_;
}
