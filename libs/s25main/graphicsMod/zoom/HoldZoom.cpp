// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/zoom/HoldZoom.h"
#include "RTTR_Assert.h"
#include "driver/KeyEvent.h"
#include "graphicsMod/NewLook.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/DevConfig.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>

namespace graphicsMod::holdZoom {

namespace {
    /// Fast speed per stage: the range of the game from 0.5 to 3 (ln 6 = 1.79 in the logarithm of the zoom) in about
    /// 1.5, 1, 0.7 and 0.5 seconds
    constexpr std::array<double, MAX_SPEED_LEVEL + 1> FAST_SPEEDS = {{1.2, 1.8, 2.6, 3.6}};
    /// Share of the fast speed the steady zoom starts with: slow enough to stop at a chosen zoom
    constexpr double SLOW_SHARE = 0.2;

    using Clock = std::chrono::steady_clock;

    /// The zoom key of the one view of the game and the time of its last frame
    struct State
    {
        ZoomKey key;
        std::optional<Clock::time_point> lastFrame;
    };
    State state;

    /// Direction of a zoom key: true for in, nothing for other keys
    std::optional<bool> getZoomIn(const KeyEvent& ke)
    {
        if(ke.ctrl || ke.alt)
            return std::nullopt;
        if(ke.kt == KeyType::PageUp)
            return true;
        if(ke.kt == KeyType::PageDown)
            return false;
        return std::nullopt;
    }

    float clampZoom(double logZoom, float minZoom, float maxZoom)
    {
        return std::clamp(static_cast<float>(std::exp(logZoom)), minZoom, maxZoom);
    }
} // namespace

static_assert(static_cast<int>(MAX_SPEED_LEVEL) == reg::entry(reg::Key::hold_zoom_speed).maxValue);

Params getParams(unsigned speedLevel)
{
    Params params;
    params.fastSpeed = FAST_SPEEDS[std::min(speedLevel, MAX_SPEED_LEVEL)];
    params.slowSpeed = params.fastSpeed * SLOW_SHARE;
    return params;
}

Params getParams()
{
    return getParams(static_cast<unsigned>(reg::value(reg::Key::hold_zoom_speed)));
}

double getHeldDistance(double heldS, const Params& params)
{
    const double steadyS = heldS - HOLD_DELAY_S;
    if(steadyS <= 0.)
        return 0.;
    // The speed grows from slow to fast as smoothstep over RAMP_S, whose integral is s^3 - s^4 / 2
    const double rampS = std::min(steadyS, RAMP_S);
    const double share = rampS / RAMP_S;
    const double rampWay = RAMP_S * (std::pow(share, 3) - (std::pow(share, 4) / 2.));
    return (params.slowSpeed * steadyS) + ((params.fastSpeed - params.slowSpeed) * (rampWay + (steadyS - rampS)));
}

float ZoomKey::press(float target, bool zoomIn, const smoothZoom::Params& tick, float minZoom, float maxZoom)
{
    RTTR_Assert(target > 0.f && minZoom > 0.f && minZoom <= maxZoom);
    if(heldZoomIn_ == zoomIn)
        return target;
    heldZoomIn_ = zoomIn;
    heldS_ = 0.;
    // A wheel without ticks before: the step of a single tick
    smoothZoom::WheelMomentum singleTick;
    return singleTick.tick(target, zoomIn, 0., tick, minZoom, maxZoom);
}

std::optional<float> ZoomKey::hold(float target, double dtS, const Params& params, float minZoom, float maxZoom)
{
    RTTR_Assert(target > 0.f && dtS >= 0.);
    if(!heldZoomIn_)
        return std::nullopt;
    const double way = getHeldDistance(heldS_ + dtS, params) - getHeldDistance(heldS_, params);
    heldS_ += dtS;
    return clampZoom(std::log(target) + (*heldZoomIn_ ? way : -way), minZoom, maxZoom);
}

void ZoomKey::release(bool zoomIn)
{
    if(heldZoomIn_ == zoomIn)
        reset();
}

void ZoomKey::reset()
{
    heldZoomIn_.reset();
    heldS_ = 0.;
}

bool isActive()
{
    return reg::value(reg::Key::hold_zoom) != 0 && newLook::isOn();
}

std::optional<float> onKeyDown(const KeyEvent& ke, float target, float minZoom, float maxZoom)
{
    const std::optional<bool> zoomIn = getZoomIn(ke);
    if(!zoomIn)
        return std::nullopt;
    if(!isActive())
    {
        state.key.reset();
        return std::nullopt;
    }
    if(!state.key.isHeld())
        state.lastFrame = Clock::now();
    return state.key.press(target, *zoomIn, smoothZoom::getParams(), minZoom, maxZoom);
}

bool onKeyUp(const KeyEvent& ke)
{
    if(ke.kt != KeyType::PageUp && ke.kt != KeyType::PageDown)
        return false;
    state.key.release(ke.kt == KeyType::PageUp);
    return isActive();
}

std::optional<float> getHeldTarget(float target, float minZoom, float maxZoom)
{
    if(!isActive() || !state.key.isHeld())
    {
        state.key.reset();
        state.lastFrame.reset();
        return std::nullopt;
    }
    const Clock::time_point now = Clock::now();
    double dtS = smoothZoom::NOMINAL_FRAME_S;
    if(state.lastFrame && !devConfig::isReproducible())
    {
        const double sinceLast = std::chrono::duration<double>(now - *state.lastFrame).count();
        if(sinceLast > STALE_S)
        {
            state.key.reset();
            state.lastFrame.reset();
            return std::nullopt;
        }
        if(sinceLast <= smoothZoom::MAX_FRAME_S)
            dtS = sinceLast;
    }
    state.lastFrame = now;
    return state.key.hold(target, dtS, getParams(), minZoom, maxZoom);
}

} // namespace graphicsMod::holdZoom
