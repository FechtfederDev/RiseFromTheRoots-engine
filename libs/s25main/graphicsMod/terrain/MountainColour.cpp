// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/terrain/MountainColour.h"
#include "graphicsMod/LandscapeChoice.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/terrain/MountainLook.h"
#include <glad/glad.h>
#include <array>
#include <cmath>

namespace graphicsMod::mountainColour {

namespace {
    using reg::Key;

    const graphicsMod::glsl::Source GLSL("terrain/MountainColour.glsl");

    constexpr float RADIANS_PER_DEGREE = math::PI / 180.f;
    constexpr float PER_PERCENT = 0.01f;

    struct Keys
    {
        Key hue;
        Key saturation;
        Key brightness;
        Key contrast;
    };
    /// Rows of the register per landscape: greenland, wasteland, winter world
    constexpr std::array<Keys, 3> KEYS = {{
      {Key::mountain_colour_hue_deg, Key::mountain_colour_saturation_percent, Key::mountain_colour_brightness_percent,
       Key::mountain_colour_contrast_percent},
      {Key::mountain_colour_wasteland_hue_deg, Key::mountain_colour_wasteland_saturation_percent,
       Key::mountain_colour_wasteland_brightness_percent, Key::mountain_colour_wasteland_contrast_percent},
      {Key::mountain_colour_winter_hue_deg, Key::mountain_colour_winter_saturation_percent,
       Key::mountain_colour_winter_brightness_percent, Key::mountain_colour_winter_contrast_percent},
    }};
    /// Pivot of the contrast per landscape (greenland, wasteland, winter world): the mean L* of the rock as the terrain
    /// shader draws it (before the passes after it), measured on a mountain with its surroundings at zoom 2 with the
    /// material on the green and the snowy mountains, the seam on the wasteland and all values of the colour 0
    constexpr std::array<float, 3> CONTRAST_PIVOTS = {{52.f, 33.f, 62.f}};

    unsigned toIndex(const unsigned landscape) { return landscape < KEYS.size() ? landscape : 0u; }

    unsigned getCurrentLandscape() { return landscapeChoice::getLandscape().value_or(0u); }
} // namespace

Change getChange(const unsigned landscape)
{
    const Keys& keys = KEYS[toIndex(landscape)];
    return {reg::value(keys.hue), reg::value(keys.saturation), reg::value(keys.brightness), reg::value(keys.contrast)};
}

float getContrastPivot(const unsigned landscape)
{
    return CONTRAST_PIVOTS[toIndex(landscape)];
}

Change getChange()
{
    if(!mountainLook::hasSeam())
        return {};
    return getChange(getCurrentLandscape());
}

Uniforms getUniforms(const Change& change, const float contrastPivot)
{
    const float hue = static_cast<float>(change.hueDeg) * RADIANS_PER_DEGREE;
    return {std::cos(hue),
            std::sin(hue),
            1.f + static_cast<float>(change.saturationPercent) * PER_PERCENT,
            1.f + static_cast<float>(change.brightnessPercent) * PER_PERCENT,
            1.f + static_cast<float>(change.contrastPercent) * PER_PERCENT,
            contrastPivot};
}

const char* getGlsl()
{
    return GLSL;
}

void apply(unsigned program, bool rock)
{
    static unsigned cachedProgram = 0;
    static GLint colourLocation = -1;
    static GLint contrastLocation = -1;
    if(cachedProgram != program)
    {
        cachedProgram = program;
        colourLocation = glGetUniformLocation(program, "uMountainColour");
        contrastLocation = glGetUniformLocation(program, "uMountainContrast");
    }
    if(colourLocation < 0 || contrastLocation < 0)
        return;
    const Uniforms u = getUniforms(rock ? getChange() : Change{}, getContrastPivot(getCurrentLandscape()));
    glUniform4f(colourLocation, u.hueCos, u.hueSin, u.chroma, u.lightness);
    glUniform2f(contrastLocation, u.contrast, u.contrastPivot);
}

} // namespace graphicsMod::mountainColour
