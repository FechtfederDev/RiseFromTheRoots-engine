// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/zoom/WheelSteps.h"
#include "RTTR_Assert.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/DevConfig.h"
#include <chrono>

namespace graphicsMod::wheelSteps {

namespace {
    constexpr float ON_LEVEL = 1e-3f;

    Ticks ticks;
    /// The last tick had the time of its event, not of the clock (the two do not compare)
    bool hasEventTime = false;

    double getClockSeconds()
    {
        using Clock = std::chrono::steady_clock;
        return std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
    }
} // namespace

float getNextLevel(const float* levels, const std::size_t numLevels, const float target, const bool zoomIn)
{
    RTTR_Assert(levels && numLevels > 0);
    if(zoomIn)
    {
        for(std::size_t i = 0; i < numLevels; i++)
        {
            if(levels[i] > target + ON_LEVEL)
                return levels[i];
        }
        return levels[numLevels - 1];
    }
    for(std::size_t i = numLevels; i-- > 0;)
    {
        if(levels[i] < target - ON_LEVEL)
            return levels[i];
    }
    return levels[0];
}

bool Ticks::accept(const bool zoomIn, const double timeS, const double gapS)
{
    const bool isSame = lastS_ && zoomIn == lastZoomIn_ && timeS >= *lastS_ && timeS - *lastS_ < gapS;
    if(isSame)
        return false;
    lastS_ = timeS;
    lastZoomIn_ = zoomIn;
    return true;
}

void Ticks::reset()
{
    lastS_.reset();
}

std::optional<float> getWheelTarget(const float target, const bool zoomIn, const float* levels,
                                    const std::size_t numLevels, const unsigned eventTimeMs)
{
    if(reg::value(reg::Key::wheel_zoom_steps) == 0)
    {
        ticks.reset();
        return std::nullopt;
    }
    const bool isEventTime = eventTimeMs != 0;
    if(devConfig::isReproducible() || isEventTime != hasEventTime)
        ticks.reset();
    hasEventTime = isEventTime;
    const double gapS = reg::value(reg::Key::wheel_zoom_steps_gap_ms) / 1000.;
    if(!ticks.accept(zoomIn, isEventTime ? eventTimeMs / 1000. : getClockSeconds(), gapS))
        return target;
    return getNextLevel(levels, numLevels, target, zoomIn);
}

} // namespace graphicsMod::wheelSteps
