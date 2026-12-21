// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/frame/FrameContext.h"
#include "RTTR_Assert.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/MathHelpers.h"
#include "gameData/GuiConsts.h"
#include <algorithm>
#include <cmath>

namespace graphicsMod::frame {

std::array<float, 2> getSunOnScreen()
{
    const float n = std::hypot(SUN_X, SUN_Y);
    return {{-SUN_X / n, SUN_Y / n}};
}

std::array<float, 2> getSunOnGround()
{
    const float y = GROUND_Y_SCALE * SUN_Y;
    const float n = std::hypot(SUN_X, y);
    return {{-SUN_X / n, y / n}};
}

std::array<float, 3> getSunLight(const float yScale) noexcept
{
    // (per unit of height the shadow lies (SUN_X, -yScale * SUN_Y) away on the ground)
    const std::array<float, 3> v = {{-SUN_X, yScale * SUN_Y, 1.f}};
    const float k = 1.f / std::sqrt((v[0] * v[0]) + (v[1] * v[1]) + (v[2] * v[2]));
    return {{v[0] * k, v[1] * k, v[2] * k}};
}

bool FrameContext::isLookAvailable() const
{
    return lookLoaded || (reg::value(reg::Key::shaders) != 0);
}

float getFarViewExponent(const int stage)
{
    return static_cast<float>(std::max(stage, 0)) * FAR_VIEW_EXPONENT_STEP;
}

float getFarViewOnset(const int stage)
{
    return std::pow(FAR_VIEW_ONSET_STEP, static_cast<float>(FAR_VIEW_MIDDLE_ONSET_STAGE - stage));
}

FarViewRange getFarViewRange(const float screenPerView, const float screenArea, const float exponent, const float onset)
{
    RTTR_Assert(screenPerView > 0.f && onset > 0.f);
    const float ratio = screenArea > 0.f ? FAR_VIEW_REFERENCE_AREA / screenArea : 1.f;
    FarViewRange range;
    range.start = FAR_VIEW_START_ZOOM * onset / (screenPerView * std::pow(ratio, exponent));
    range.full = std::min(ZOOM_FACTORS.front() * FAR_VIEW_FULL_AHEAD, range.start / FAR_VIEW_MIN_RANGE);
    return range;
}

FarViewRange getFarViewGlowRange(const FarViewRange& range)
{
    FarViewRange glow;
    glow.start = range.start * FAR_VIEW_GLOW_LEAD;
    glow.full = range.full * FAR_VIEW_GLOW_LEAD;
    return glow;
}

float getFarViewShare(const float zoom, const FarViewRange& range)
{
    RTTR_Assert(range.full > 0.f && range.start > range.full);
    if(zoom <= range.full)
        return 1.f;
    if(zoom >= range.start)
        return 0.f;
    return math::smoothstep(std::log(range.start), std::log(range.full), std::log(zoom));
}

namespace {
    /// Value of a switch looked up by its key, fallback without it (the far view has no effect then)
    int valueOf(const reg::Entry* entry, const int fallback)
    {
        return entry ? reg::value(reg::keyOf(*entry)) : fallback;
    }
} // namespace

unsigned FrameContext::farViewStage() const
{
    static const reg::Entry* const stage = reg::find("map_look");
    return static_cast<unsigned>(std::max(valueOf(stage, 0), 0));
}

FarViewRange FrameContext::farViewRange() const
{
    // (the switches are looked up by their keys: their defaults without them)
    static const reg::Entry* const exponent = reg::find("map_look_exponent");
    static const reg::Entry* const onset = reg::find("map_look_onset");
    return getFarViewRange(world.screenPerView, world.screenArea,
                           getFarViewExponent(valueOf(exponent, FAR_VIEW_DEFAULT_EXPONENT_STAGE)),
                           getFarViewOnset(valueOf(onset, FAR_VIEW_MIDDLE_ONSET_STAGE)));
}

float FrameContext::farViewShare() const
{
    return farViewStage() == 0 ? 0.f : getFarViewShare(world.zoom, farViewRange());
}

float FrameContext::farViewGlowShare() const
{
    if(farViewStage() == 0)
        return 0.f;
    return getFarViewShare(world.zoom, getFarViewGlowRange(farViewRange()));
}

float FrameContext::farZoomKeep(unsigned level) const
{
    if(farViewStage() > 0)
        return farViewKeep();
    // (the switch is looked up by its key: without it, e.g. after it was removed, nothing is simplified)
    static const reg::Entry* const entry = reg::find("far_zoom_lod");
    if(!entry || world.zoom >= FAR_ZOOM_FADE || reg::value(reg::keyOf(*entry)) < static_cast<int>(level))
        return 1.f;
    const float t = std::clamp((world.zoom - FAR_ZOOM_GONE) / (FAR_ZOOM_FADE - FAR_ZOOM_GONE), 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

namespace detail {
    FrameContext& edit()
    {
        static FrameContext context;
        return context;
    }
} // namespace detail

const FrameContext& current()
{
    return detail::edit();
}

} // namespace graphicsMod::frame
