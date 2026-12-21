// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewGauge.h"
#include "RTTR_Assert.h"
#include "graphicsMod/ui/UiFont.h"
#include "graphicsMod/ui/UiTheme.h"
#include <glad/glad.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>

namespace graphicsMod::farView::gauge {

namespace {
    constexpr unsigned MAX_PER_CENT = 100;
    /// Per cent at which the fill has the colour of the half productivity
    constexpr unsigned HALF_PER_CENT = 50;
    /// Radius of the corners as a share of the height, width of the rim in pixels of the world (at least one of the
    /// screen)
    constexpr float RADIUS_SHARE = 0.3f;
    constexpr float RIM_WIDTH = 0.5f;
    /// Height of the font of the per cent as a share of the height of the gauge (its figures keep free space
    /// above and below them), and the least one to read it
    constexpr float TEXT_SHARE = 0.8f;
    constexpr unsigned MIN_TEXT_PX = 12;

    constexpr uiFont::Face FACE = uiFont::Face::Text;

    /// The text centred on centre, its glyphs on whole pixels of the screen
    void drawCentred(const std::string& text, const uiTokens::Rgba color, const PointF& centre, const unsigned pixels,
                     const float screenPerWorld)
    {
        const std::u32string glyphs = uiFont::decode(text);
        const std::optional<float> width = uiFont::getWidth(FACE, pixels, glyphs);
        if(!width)
            return;
        // Where the middle lies on the screen (the matrices of the world neither turn nor shear)
        std::array<GLfloat, 16> projection{}, modelview{};
        std::array<GLint, 4> viewport{};
        glGetFloatv(GL_PROJECTION_MATRIX, projection.data());
        glGetFloatv(GL_MODELVIEW_MATRIX, modelview.data());
        glGetIntegerv(GL_VIEWPORT, viewport.data());
        const auto toScreen = [&](const float pos, const unsigned axis) {
            const float eye = (modelview[5u * axis] * pos) + modelview[12u + axis];
            const float ndc = (projection[5u * axis] * eye) + projection[12u + axis];
            return (ndc + 1.f) / 2.f * static_cast<float>(viewport[2u + axis]);
        };
        const float left = toScreen(centre.x, 0) - (*width / 2.f);
        // (the screen counts upwards, the world downwards)
        const float baseline = toScreen(centre.y, 1) - (uiFont::getCapHeight(FACE, pixels) / 2.f);
        glPushMatrix();
        glTranslatef(
          centre.x - ((*width / 2.f) - (std::round(left) - left)) / screenPerWorld,
          centre.y + ((uiFont::getCapHeight(FACE, pixels) / 2.f) - (std::round(baseline) - baseline)) / screenPerWorld,
          0.f);
        glScalef(1.f / screenPerWorld, 1.f / screenPerWorld, 1.f);
        uiFont::draw(FACE, pixels, 0.f, 0.f, glyphs, color);
        glPopMatrix();
    }
} // namespace

Layout getLayout(const unsigned perCent, const PointF& foot, const float screenPerWorld)
{
    const uiPainter::RectF capsule(foot.x - (WIDTH / 2.f), foot.y - HEIGHT, foot.x + (WIDTH / 2.f), foot.y);
    const float share = static_cast<float>(std::min(perCent, MAX_PER_CENT)) / static_cast<float>(MAX_PER_CENT);
    const uiPainter::RectF fill(capsule.left, capsule.top, capsule.left + (WIDTH * share), capsule.bottom);
    const auto textPx = static_cast<unsigned>(std::lround(HEIGHT * TEXT_SHARE * screenPerWorld));
    return Layout{capsule, fill, textPx >= MIN_TEXT_PX ? textPx : 0u};
}

uiTokens::Rgba getTextColor(const unsigned perCent)
{
    return isWeak(perCent) ? uiTokens::GAUGE_TEXT_WEAK : uiTokens::GAUGE_TEXT;
}

uiTokens::Rgba getFillColor(const unsigned perCent)
{
    const auto mixBetween = [perCent](const uiTokens::Rgba from, const uiTokens::Rgba to, const unsigned low,
                                      const unsigned high) {
        return uiTokens::mix(from, to, static_cast<float>(perCent - low) / static_cast<float>(high - low));
    };
    if(isWeak(perCent))
        return uiTokens::GAUGE_LOW;
    if(perCent <= HALF_PER_CENT)
        return mixBetween(uiTokens::GAUGE_LOW, uiTokens::GAUGE_HALF, WEAK_BELOW_PER_CENT, HALF_PER_CENT);
    if(perCent < MAX_PER_CENT)
        return mixBetween(uiTokens::GAUGE_HALF, uiTokens::GAUGE_FULL, HALF_PER_CENT, MAX_PER_CENT);
    return uiTokens::GAUGE_FULL;
}

void draw(const unsigned perCent, const PointF& foot, const float screenPerWorld)
{
    RTTR_Assert(screenPerWorld > 0.f);
    const Layout layout = getLayout(perCent, foot, screenPerWorld);
    constexpr float radius = HEIGHT * RADIUS_SHARE;
    uiPainter::fillRoundRect(layout.capsule, radius, uiTokens::GAUGE_GROUND);
    uiPainter::fillRoundRect(layout.fill, std::min(radius, layout.fill.getWidth() / 2.f), getFillColor(perCent));
    uiPainter::strokeRoundRect(layout.capsule, radius, std::max(RIM_WIDTH, 1.f / screenPerWorld), uiTokens::GAUGE_RIM);
    if(layout.textPx > 0 && uiTheme::hasFonts())
    {
        const PointF middle((layout.capsule.left + layout.capsule.right) / 2.f,
                            (layout.capsule.top + layout.capsule.bottom) / 2.f);
        drawCentred(std::to_string(std::min(perCent, MAX_PER_CENT)) + " %", getTextColor(perCent), middle,
                    layout.textPx, screenPerWorld);
    }
}

} // namespace graphicsMod::farView::gauge
