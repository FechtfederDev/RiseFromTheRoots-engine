// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/postcards/PostParchment.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/core/WorldNoise.h"
#include "graphicsMod/ui/UiPainter.h"
#include "helpers/mathFuncs.h"
#include <glad/glad.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace graphicsMod::postCards::parchment {

namespace {
    using Color = std::array<float, 3>;

    /// The ground in the middle, on the way and at the corners
    constexpr Color MIDDLE = {0xe9, 0xdc, 0xbd};
    constexpr Color GROUND = {0xdf, 0xcd, 0xa6};
    constexpr Color CORNER = {0xbf, 0x9f, 0x6b};
    /// Where the ground on the way lies, in parts of the way from the middle to the corners
    constexpr float GROUND_AT = 0.72f;
    /// The colour of the stains and fibres and of the edge, mixed in
    constexpr Color STAIN = {0x7a, 0x52, 0x22};
    /// Large stains and fine fibres along the sheet: their size in units of the interface and how much they darken
    constexpr std::array<float, 2> STAIN_SIZE = {110.f, 75.f};
    constexpr float STAIN_SHARE = 0.10f;
    constexpr std::array<float, 2> FIBRE_SIZE = {26.f, 5.f};
    constexpr float FIBRE_SHARE = 0.05f;
    constexpr std::array<float, 2> GRAIN_SIZE = {2.4f, 1.6f};
    constexpr float GRAIN_SHARE = 0.035f;
    /// The edge winds by so many units in waves of this size, and darkens inwards
    constexpr float EDGE_WAVE = 2.2f;
    constexpr std::array<float, 2> EDGE_WAVE_SIZE = {22.f, 22.f};
    constexpr float EDGE_WIDTH = 7.f;
    constexpr float EDGE_SHARE = 0.32f;
    /// Texture pixels per unit: sharp up to this scale of the interface
    constexpr float MAX_PIXELS_PER_UNIT = 2.f;

    constexpr float SHADOW_OFFSET = 5.f;
    constexpr float SHADOW_BLUR = 10.f;
    constexpr uiTokens::Rgba SHADOW(0, 0, 0, 0x73);

    /// Noise of about -1..1 in cells of this size
    float getNoise(const float x, const float y, const std::array<float, 2>& cellSize)
    {
        // (a lattice turned by a rational angle, wrapping far outside of the sheet)
        constexpr std::array<float, 2> ROTATION = {1.f, 2.f};
        constexpr std::array<float, 2> BASE = {5000.f, 5000.f};
        constexpr float CELL = 2.236068f;
        return worldNoise::evaluate({x / cellSize[0] * CELL + 50.f, y / cellSize[1] * CELL + 50.f}, BASE, ROTATION);
    }

    Color mix(const Color& a, const Color& b, const float share)
    {
        return {helpers::lerp(a[0], b[0], share), helpers::lerp(a[1], b[1], share), helpers::lerp(a[2], b[2], share)};
    }

    struct State
    {
        gl::Texture texture;
        Extent size{0, 0};
        bool hasReleaser = false;
    };
    State state;

    void releaseGl(bool /*contextCurrent*/)
    {
        state.texture.reset();
        state.size = Extent(0, 0);
    }

    unsigned getTexture(const Extent& size, const float pixelsPerUnit)
    {
        if(!state.hasReleaser)
        {
            glContext::addReleaser(releaseGl, glContext::Objects::FromData);
            state.hasReleaser = true;
        }
        if(!state.texture.isValid() || state.size != size)
        {
            const std::vector<uint8_t> pixels = bake(size, pixelsPerUnit);
            state.texture.create();
            state.size = size;
            VIDEODRIVER.bindTexture(state.texture.get());
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(size.x), static_cast<GLsizei>(size.y), 0,
                         GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        }
        return state.texture.get();
    }
} // namespace

std::vector<uint8_t> bake(const Extent& size, const float pixelsPerUnit)
{
    std::vector<uint8_t> pixels;
    pixels.reserve(static_cast<size_t>(size.x) * size.y * 4u);
    const float width = static_cast<float>(size.x) / pixelsPerUnit;
    const float height = static_cast<float>(size.y) / pixelsPerUnit;
    for(unsigned row = 0; row < size.y; row++)
    {
        const float y = (static_cast<float>(row) + 0.5f) / pixelsPerUnit;
        for(unsigned column = 0; column < size.x; column++)
        {
            const float x = (static_cast<float>(column) + 0.5f) / pixelsPerUnit;
            const float way = std::hypot(2.f * x / width - 1.f, 2.f * y / height - 1.f) / std::sqrt(2.f);
            Color color = way < GROUND_AT ? mix(MIDDLE, GROUND, way / GROUND_AT) :
                                            mix(GROUND, CORNER, (way - GROUND_AT) / (1.f - GROUND_AT));
            const float edge =
              std::min({x, y, width - x, height - y}) - EDGE_WAVE + EDGE_WAVE * 0.5f * getNoise(x, y, EDGE_WAVE_SIZE);
            const float stain = STAIN_SHARE * (0.5f + getNoise(x, y, STAIN_SIZE))
                                + FIBRE_SHARE * (0.5f + getNoise(x, y, FIBRE_SIZE))
                                + GRAIN_SHARE * (0.5f + getNoise(x, y, GRAIN_SIZE))
                                + EDGE_SHARE * std::exp(-std::max(edge, 0.f) / EDGE_WIDTH);
            color = mix(color, STAIN, std::clamp(stain, 0.f, 1.f));
            for(const float channel : color)
                pixels.push_back(static_cast<uint8_t>(std::lround(channel)));
            pixels.push_back(static_cast<uint8_t>(std::lround(255.f * math::smoothstep(-0.6f, 0.6f, edge))));
        }
    }
    return pixels;
}

void draw(const Rect& rect)
{
    const uiPainter::RectF r = uiPainter::toRectF(rect);
    uiPainter::dropShadow(r.grown(-EDGE_WAVE), 0.f, SHADOW_OFFSET, SHADOW_BLUR, SHADOW);
    const float pixelsPerUnit = std::clamp(uiPainter::getScale(), 1.f, MAX_PIXELS_PER_UNIT);
    const Extent size(static_cast<unsigned>(std::lround(r.getWidth() * pixelsPerUnit)),
                      static_cast<unsigned>(std::lround(r.getHeight() * pixelsPerUnit)));
    uiPainter::texturedRect(r, uiPainter::RectF(0.f, 0.f, 1.f, 1.f), getTexture(size, pixelsPerUnit),
                            uiTokens::Rgba(0xff, 0xff, 0xff, 0xff));
}

} // namespace graphicsMod::postCards::parchment
