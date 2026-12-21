// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/ui/UiRadiusPreview.h"
#include "RTTR_Assert.h"
#include "graphicsMod/NewLook.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTokens.h"
#include <glad/glad.h>
#include <algorithm>
#include <cmath>

namespace graphicsMod::uiRadiusPreview {
namespace {
    /// Widths in screen pixels at every zoom: the dark halo under the line, then the line
    constexpr float HALO_PX = 7.f;
    constexpr float LINE_PX = 3.f;
    /// The halo darkens the ground under the line so that it reads on grass, sand and snow alike
    constexpr uiTokens::Rgba HALO(uiTokens::INK.r, uiTokens::INK.g, uiTokens::INK.b, 0xa6);
} // namespace

std::vector<DrawPoint> getRing(const DrawPoint& centre, std::vector<DrawPoint> edge)
{
    if(edge.size() < 3)
        return {};
    const auto angle = [&centre](const DrawPoint& pt) {
        return std::atan2(static_cast<float>(pt.y - centre.y), static_cast<float>(pt.x - centre.x));
    };
    std::sort(edge.begin(), edge.end(),
              [&angle](const DrawPoint& a, const DrawPoint& b) { return angle(a) < angle(b); });
    edge.push_back(edge.front());
    return edge;
}

bool showsOutlineUnderMouse(const bool newLookOn, const int setting)
{
    return !newLookOn || setting == 0;
}

bool showsOutlineUnderMouse()
{
    return showsOutlineUnderMouse(newLook::isOn(), reg::value(reg::Key::radius_preview));
}

bool draw(const frame::FrameContext& context, const DrawPoint& centre, const std::vector<DrawPoint>& edge,
          const float opacity)
{
    RTTR_Assert(opacity >= 0.f && opacity <= 1.f);
    if(!newLook::isOn() || reg::value(reg::Key::radius_preview) == 0)
        return false;
    const std::vector<DrawPoint> ring = getRing(centre, edge);
    if(ring.empty())
        return true;
    const float screenPerWorld = context.world.zoom * context.world.screenPerView;
    RTTR_Assert(screenPerWorld > 0.f);
    glPushAttrib(GL_COLOR_BUFFER_BIT | GL_ENABLE_BIT | GL_CURRENT_BIT);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_TEXTURE_2D);
    uiPainter::polyline(ring, HALO_PX / screenPerWorld, uiTokens::withAlpha(HALO, opacity), screenPerWorld);
    uiPainter::polyline(ring, LINE_PX / screenPerWorld, uiTokens::withAlpha(uiTokens::ORNAMENT, opacity),
                        screenPerWorld);
    glPopAttrib();
    return true;
}

} // namespace graphicsMod::uiRadiusPreview
