// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/zoom/SmoothZoom.h"
#include "RTTR_Assert.h"
#include "graphicsMod/NewLook.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/DevConfig.h"
#include "graphicsMod/core/MathHelpers.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>

namespace graphicsMod::smoothZoom {

namespace {
    /// Base step of a single tick per stage: about twice the step of the original wheel (3 %) at the default
    constexpr std::array<float, MAX_STEP_LEVEL + 1> BASE_STEPS = {{0.05f, 0.06f, 0.07f, 0.08f, 0.1f}};
    /// Largest step of quick ticks per stage, 0: no speed-up (the base step stays)
    constexpr std::array<float, MAX_SPEEDUP_LEVEL + 1> MAX_STEPS = {{0.f, 0.15f, 0.22f, 0.3f}};
    /// Half life of the glide per stage (seconds): from a short follow to a slow drift
    constexpr std::array<double, MAX_GLIDE_LEVEL + 1> HALF_LIVES_S = {{0.045, 0.07, 0.1, 0.15}};
    /// Share of the base step at NEAR_ZOOM per stage: the same step everywhere down to a gentle step in the near zoom
    /// (60 %: 3 % at 300 % for a base step of 5 %)
    constexpr std::array<float, MAX_NEAR_LEVEL + 1> NEAR_STEP_SHARES = {{1.f, 0.8f, 0.6f, 0.45f}};
    /// More ticks of a quick run do not change the step any more (it is at its largest long before)
    constexpr unsigned MAX_RUN = 32;
    /// A single tick that lands this part of its step or closer to 100 % lands on it
    constexpr float SNAP_STEP_SHARE = 0.5f;
    /// Rate of the eased glide times its half life: from rest a critically damped glide covers half of its way in
    /// x / rate with (1 + x) * exp(-x) = 1/2
    constexpr double EASE_RATE_HALF_LIVES = 1.6783469900166608;

    using Clock = std::chrono::steady_clock;

    /// State of the wheel and the glide of the one view of the game
    struct State
    {
        WheelMomentum wheel;
        /// The last tick had the time of its event, not of the clock (the two do not compare)
        bool hasEventTime = false;
        EasedGlide easedGlide;
        std::optional<Clock::time_point> lastGlide;
    };
    State state;

    double getClockSeconds() { return std::chrono::duration<double>(Clock::now().time_since_epoch()).count(); }

    /// Position on the axis on which single ticks are even, from the logarithm of the zoom: the logarithm up to 100 %,
    /// beyond stretched by exp(shrink * logZoom) up to NEAR_ZOOM, so that an even tick there is a smaller step
    float toTickAxis(float logZoom, float shrink)
    {
        if(shrink <= 0.f || logZoom <= 0.f)
            return logZoom;
        const float logNear = std::log(NEAR_ZOOM);
        if(logZoom <= logNear)
            return std::expm1(shrink * logZoom) / shrink;
        return (std::expm1(shrink * logNear) / shrink) + ((logZoom - logNear) * std::exp(shrink * logNear));
    }

    /// Logarithm of the zoom at a position on the axis of the ticks (inverse of toTickAxis)
    float fromTickAxis(float pos, float shrink)
    {
        if(shrink <= 0.f || pos <= 0.f)
            return pos;
        const float logNear = std::log(NEAR_ZOOM);
        const float posNear = std::expm1(shrink * logNear) / shrink;
        if(pos <= posNear)
            return std::log1p(shrink * pos) / shrink;
        return logNear + ((pos - posNear) * std::exp(-shrink * logNear));
    }
} // namespace

static_assert(static_cast<int>(MAX_STEP_LEVEL) == reg::entry(reg::Key::smooth_zoom_step).maxValue);
static_assert(static_cast<int>(MAX_SPEEDUP_LEVEL) == reg::entry(reg::Key::smooth_zoom_speedup).maxValue);
static_assert(static_cast<int>(MAX_GLIDE_LEVEL) == reg::entry(reg::Key::smooth_zoom_glide).maxValue);
static_assert(static_cast<int>(MAX_NEAR_LEVEL) == reg::entry(reg::Key::smooth_zoom_near).maxValue);
static_assert(static_cast<int>(MAX_EASE_LEVEL) == reg::entry(reg::Key::smooth_zoom_ease).maxValue);

Params getParams(const Levels& levels)
{
    Params params;
    params.baseStep = BASE_STEPS[std::min(levels.step, MAX_STEP_LEVEL)];
    params.maxStep = std::max(params.baseStep, MAX_STEPS[std::min(levels.speedup, MAX_SPEEDUP_LEVEL)]);
    params.nearStepShare = NEAR_STEP_SHARES[std::min(levels.nearZoom, MAX_NEAR_LEVEL)];
    params.halfLifeS = HALF_LIVES_S[std::min(levels.glide, MAX_GLIDE_LEVEL)];
    params.isEased = levels.ease > 0;
    return params;
}

Params getParams()
{
    const auto level = [](reg::Key key) { return static_cast<unsigned>(reg::value(key)); };
    Levels levels;
    levels.step = level(reg::Key::smooth_zoom_step);
    levels.speedup = level(reg::Key::smooth_zoom_speedup);
    levels.glide = level(reg::Key::smooth_zoom_glide);
    levels.nearZoom = level(reg::Key::smooth_zoom_near);
    levels.ease = level(reg::Key::smooth_zoom_ease);
    return getParams(levels);
}

float WheelMomentum::tick(float target, bool zoomIn, double timeS, const Params& params, float minZoom, float maxZoom)
{
    RTTR_Assert(target > 0.f && minZoom > 0.f && minZoom <= maxZoom);
    RTTR_Assert(params.baseStep > 0.f && params.nearStepShare > 0.f && params.nearStepShare <= 1.f);
    const bool isSameDirection = lastTickS_ && zoomIn == lastZoomIn_ && timeS >= *lastTickS_;
    if(isSameDirection && timeS - *lastTickS_ < SAME_TICK_S)
        return std::clamp(target, minZoom, maxZoom);
    const bool isQuick = isSameDirection && timeS - *lastTickS_ <= QUICK_TICK_S;
    run_ = isQuick ? std::min(run_ + 1, MAX_RUN) : 0;
    lastTickS_ = timeS;
    lastZoomIn_ = zoomIn;

    // A single tick is an even step on the axis of the ticks, so a tick in and a tick out cancel
    const float logTarget = std::log(target);
    const float shrink = -std::log(params.nearStepShare) / std::log(NEAR_ZOOM);
    const float tickLength = std::log1p(params.baseStep);
    const float singleStep =
      std::abs(fromTickAxis(toTickAxis(logTarget, shrink) + (zoomIn ? tickLength : -tickLength), shrink) - logTarget);
    // Quick ticks grow from it to the largest step along a smoothstep in the logarithm of the step: the first ones
    // stay close to a single tick
    float logStep = singleStep;
    if(run_ > 0)
    {
        const float maxLogStep = std::max(singleStep, std::log1p(params.maxStep));
        const float rampShare = math::smoothstep(0.f, static_cast<float>(RAMP_TICKS), static_cast<float>(run_));
        logStep = singleStep * std::pow(maxLogStep / singleStep, rampShare);
    }
    float result = std::exp(zoomIn ? logTarget + logStep : logTarget - logStep);
    // A single tick close to 100 % lands on it, scrolling through does not stop there
    if(run_ == 0 && std::abs(std::log(result)) < SNAP_STEP_SHARE * singleStep)
        result = 1.f;
    return std::clamp(result, minZoom, maxZoom);
}

void WheelMomentum::reset()
{
    lastTickS_.reset();
    run_ = 0;
}

float glide(float current, float target, double dtS, double halfLifeS)
{
    RTTR_Assert(current > 0.f && target > 0.f && dtS >= 0.);
    const float logCurrent = std::log(current);
    const float diff = std::log(target) - logCurrent;
    if(halfLifeS <= 0. || std::abs(diff) < END_LOG_DIFF)
        return target;
    const auto remaining = static_cast<float>(std::exp2(-dtS / halfLifeS));
    if(std::abs(diff * remaining) < END_LOG_DIFF)
        return target;
    return std::exp(logCurrent + diff * (1.f - remaining));
}

float EasedGlide::next(float current, float target, double dtS, double halfLifeS)
{
    RTTR_Assert(current > 0.f && target > 0.f && dtS >= 0.);
    if(lastZoom_ != current)
        speed_ = 0.;
    const double logTarget = std::log(target);
    const double way = std::log(current) - logTarget;
    if(halfLifeS <= 0. || std::abs(way) < END_LOG_DIFF)
        return arrive(target);
    // Exact solution of the critically damped motion over dtS, the same at every frame rate
    const double rate = EASE_RATE_HALF_LIVES / halfLifeS;
    const double decay = std::exp(-rate * dtS);
    const double drive = speed_ + (rate * way);
    const double nextWay = (way + (drive * dtS)) * decay;
    if(std::abs(nextWay) < END_LOG_DIFF || (nextWay > 0.) != (way > 0.))
        return arrive(target);
    speed_ = (speed_ - (rate * drive * dtS)) * decay;
    const auto result = static_cast<float>(std::exp(logTarget + nextWay));
    lastZoom_ = result;
    return result;
}

void EasedGlide::reset()
{
    lastZoom_.reset();
    speed_ = 0.;
}

float EasedGlide::arrive(float target)
{
    lastZoom_ = target;
    speed_ = 0.;
    return target;
}

bool isActive()
{
    return reg::value(reg::Key::smooth_zoom) != 0 && newLook::isOn();
}

std::optional<float> getWheelTarget(float target, bool zoomIn, float minZoom, float maxZoom, unsigned eventTimeMs)
{
    if(!isActive())
    {
        state.wheel.reset();
        return std::nullopt;
    }
    // Events that the game reads together in one frame keep the time between them only in the time of the event
    const bool hasEventTime = eventTimeMs != 0;
    if(devConfig::isReproducible() || hasEventTime != state.hasEventTime)
        state.wheel.reset();
    state.hasEventTime = hasEventTime;
    const double timeS = hasEventTime ? eventTimeMs / 1000. : getClockSeconds();
    return state.wheel.tick(target, zoomIn, timeS, getParams(), minZoom, maxZoom);
}

std::optional<float> getNextZoom(float current, float target)
{
    if(!isActive())
    {
        state.lastGlide.reset();
        state.easedGlide.reset();
        return std::nullopt;
    }
    const Clock::time_point now = Clock::now();
    double dtS = NOMINAL_FRAME_S;
    if(state.lastGlide && !devConfig::isReproducible())
    {
        const double sinceLast = std::chrono::duration<double>(now - *state.lastGlide).count();
        if(sinceLast <= MAX_FRAME_S)
            dtS = sinceLast;
    }
    state.lastGlide = now;
    const Params params = getParams();
    if(!params.isEased)
    {
        state.easedGlide.reset();
        return glide(current, target, dtS, params.halfLifeS);
    }
    return state.easedGlide.next(current, target, dtS, params.halfLifeS);
}

} // namespace graphicsMod::smoothZoom
