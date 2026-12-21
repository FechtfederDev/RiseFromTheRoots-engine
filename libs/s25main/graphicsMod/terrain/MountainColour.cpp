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
    };
    /// Rows of the register per landscape: greenland, wasteland, winter world
    constexpr std::array<Keys, 3> KEYS = {{
      {Key::mountain_colour_hue_deg, Key::mountain_colour_saturation_percent, Key::mountain_colour_brightness_percent},
      {Key::mountain_colour_wasteland_hue_deg, Key::mountain_colour_wasteland_saturation_percent,
       Key::mountain_colour_wasteland_brightness_percent},
      {Key::mountain_colour_winter_hue_deg, Key::mountain_colour_winter_saturation_percent,
       Key::mountain_colour_winter_brightness_percent},
    }};
} // namespace

Change getChange(const unsigned landscape)
{
    const Keys& keys = KEYS[landscape < KEYS.size() ? landscape : 0u];
    return {reg::value(keys.hue), reg::value(keys.saturation), reg::value(keys.brightness)};
}

Change getChange()
{
    if(!mountainLook::hasSeam())
        return {};
    return getChange(landscapeChoice::getLandscape().value_or(0u));
}

Uniforms getUniforms(const Change& change)
{
    const float hue = static_cast<float>(change.hueDeg) * RADIANS_PER_DEGREE;
    return {std::cos(hue), std::sin(hue), 1.f + static_cast<float>(change.saturationPercent) * PER_PERCENT,
            1.f + static_cast<float>(change.brightnessPercent) * PER_PERCENT};
}

const char* getGlsl()
{
    return GLSL;
}

void apply(unsigned program, bool rock)
{
    static unsigned cachedProgram = 0;
    static GLint location = -1;
    if(cachedProgram != program)
    {
        cachedProgram = program;
        location = glGetUniformLocation(program, "uMountainColour");
    }
    if(location < 0)
        return;
    const Uniforms u = getUniforms(rock ? getChange() : Change{});
    glUniform4f(location, u.hueCos, u.hueSin, u.chroma, u.lightness);
}

} // namespace graphicsMod::mountainColour
