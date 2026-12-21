// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/Register.h"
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

float FrameContext::farZoomKeep(unsigned level) const
{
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
