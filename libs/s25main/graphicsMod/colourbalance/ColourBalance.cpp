// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/colourbalance/ColourBalance.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/LandscapeChoice.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "helpers/format.hpp"
#include "s25util/Log.h"
#include <glad/glad.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <mygettext/mygettext.h>
#include <optional>
#include <stdexcept>

namespace graphicsMod::colourBalance {

struct Pass::Gl
{
    bool tried = false;
    gl::Program program;
    gl::Texture image;
    int imageWidth = 0, imageHeight = 0;
    GLint invSize = -1, shadow = -1, contrast = -1, saturation = -1, hueCos = -1, hueSin = -1, median = -1,
          darkEnd = -1, midtones = -1;
};

namespace {
    using ClassKeys = std::array<std::array<reg::Key, NUM_PARAMS>, NUM_CLASSES>;
    /// Rows of the register per landscape, class and parameter
    using K = reg::Key;
    constexpr std::array<ClassKeys, NUM_LANDSCAPES> KEYS = {{
      {{
        {K::colour_balance_building_shadow_percent, K::colour_balance_building_contrast_percent,
         K::colour_balance_building_saturation_percent, K::colour_balance_building_hue_degrees},
        {K::colour_balance_foliage_shadow_percent, K::colour_balance_foliage_contrast_percent,
         K::colour_balance_foliage_saturation_percent, K::colour_balance_foliage_hue_degrees},
        {K::colour_balance_ground_shadow_percent, K::colour_balance_ground_contrast_percent,
         K::colour_balance_ground_saturation_percent, K::colour_balance_ground_hue_degrees},
      }},
      {{
        {K::colour_balance_building_shadow_percent_wasteland, K::colour_balance_building_contrast_percent_wasteland,
         K::colour_balance_building_saturation_percent_wasteland, K::colour_balance_building_hue_degrees_wasteland},
        {K::colour_balance_foliage_shadow_percent_wasteland, K::colour_balance_foliage_contrast_percent_wasteland,
         K::colour_balance_foliage_saturation_percent_wasteland, K::colour_balance_foliage_hue_degrees_wasteland},
        {K::colour_balance_ground_shadow_percent_wasteland, K::colour_balance_ground_contrast_percent_wasteland,
         K::colour_balance_ground_saturation_percent_wasteland, K::colour_balance_ground_hue_degrees_wasteland},
      }},
      {{
        {K::colour_balance_building_shadow_percent_winter, K::colour_balance_building_contrast_percent_winter,
         K::colour_balance_building_saturation_percent_winter, K::colour_balance_building_hue_degrees_winter},
        {K::colour_balance_foliage_shadow_percent_winter, K::colour_balance_foliage_contrast_percent_winter,
         K::colour_balance_foliage_saturation_percent_winter, K::colour_balance_foliage_hue_degrees_winter},
        {K::colour_balance_ground_shadow_percent_winter, K::colour_balance_ground_contrast_percent_winter,
         K::colour_balance_ground_saturation_percent_winter, K::colour_balance_ground_hue_degrees_winter},
      }},
    }};

    /// Lift of the mid tones of the ground and the foliage per landscape, in L* points at L* 50
    constexpr std::array<K, NUM_LANDSCAPES> MIDTONE_KEYS = {K::colour_balance_midtones_lstar,
                                                            K::colour_balance_midtones_lstar_wasteland,
                                                            K::colour_balance_midtones_lstar_winter};

    float getMidtoneLift()
    {
        return static_cast<float>(reg::value(MIDTONE_KEYS[static_cast<unsigned>(getLandscape())]));
    }

    /// Median L* and dark end (3rd percentile of L*) of a class in the greenland of the new look, measured over
    /// recordings of reference scenes
    struct Tones
    {
        float median, darkEnd;
    };
    constexpr std::array<Tones, NUM_CLASSES> TONES = {{{37.45f, 11.23f}, {22.63f, 9.25f}, {38.71f, 18.76f}}};

    /// Values measured for the buildings and the foliage (setSuggestion): lift the shadows until the shady side is a
    /// third as bright as the sunny one, buildings as colourful as the ground (the buildings look the same in every
    /// landscape), foliage hue turned to that of the grass. The hue was measured in the greenland only: turned like
    /// that, the olive foliage of the wasteland gets red, so the other landscapes start with it neutral
    constexpr int SUGGESTED_BUILDING_SHADOW_PERCENT = 52;
    constexpr int SUGGESTED_BUILDING_SATURATION_PERCENT = -36;
    constexpr std::array<int, NUM_LANDSCAPES> SUGGESTED_FOLIAGE_HUE_DEGREES = {-15, 0, 0};

    using Gl = Pass::Gl;

    const graphicsMod::glsl::Source VERTEX_SHADER("light/ObjectShadow.vert.glsl");
    const graphicsMod::glsl::Source FRAGMENT_SHADER("colourbalance/ColourBalance.frag.glsl");

    /// Sets the program up on first use; false if it is not available
    bool ensureProgram(Gl& g)
    {
        if(g.tried)
            return g.program.isValid();
        g.tried = true;
        try
        {
            fallback::require(glCreateShader && glUseProgram && glActiveTexture, "OpenGL 2.0 functions are missing");
            g.program = glProgram::build(VERTEX_SHADER, FRAGMENT_SHADER, "colour balance shader",
                                         "colour balance shader", "colour balance program");
        } catch(const std::exception& e)
        {
            reg::fail(KEYS[0][0][0], e.what());
            LOG.write("Colour balance is not available: %1%\n") % e.what();
            return false;
        }
        const GLuint program = g.program.get();
        glUseProgram(program);
        glUniform1i(glGetUniformLocation(program, "image"), 0);
        glUniform1i(glGetUniformLocation(program, "mask"), 1);
        g.invSize = glGetUniformLocation(program, "invSize");
        g.shadow = glGetUniformLocation(program, "shadow");
        g.contrast = glGetUniformLocation(program, "contrast");
        g.midtones = glGetUniformLocation(program, "midtones");
        g.saturation = glGetUniformLocation(program, "saturation");
        g.hueCos = glGetUniformLocation(program, "hueCos");
        g.hueSin = glGetUniformLocation(program, "hueSin");
        g.median = glGetUniformLocation(program, "median");
        g.darkEnd = glGetUniformLocation(program, "darkEnd");
        glUseProgram(0);
        return true;
    }

    /// Copies the world drawn so far (bound framebuffer, viewport at 0, 0) into the image texture
    void copyImage(Gl& g, int width, int height)
    {
        if(!g.image.isValid())
            g.image.create();
        glBindTexture(GL_TEXTURE_2D, g.image.get());
        if(g.imageWidth != width || g.imageHeight != height)
        {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            g.imageWidth = width;
            g.imageHeight = height;
        }
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, width, height);
    }

    const ClassKeys& getKeys() { return KEYS[static_cast<unsigned>(getLandscape())]; }

    bool isClassSet(const ClassKeys& keys, unsigned cls)
    {
        return std::any_of(keys[cls].begin(), keys[cls].end(), [](reg::Key key) { return reg::value(key) != 0; });
    }

    constexpr float PERCENT = 0.01f;
    constexpr float DEGREES_TO_RADIANS = 3.14159265358979f / 180.f;
} // namespace

Landscape getLandscape()
{
    const std::optional<unsigned> landscape = landscapeChoice::getLandscape();
    return landscape && *landscape < NUM_LANDSCAPES ? static_cast<Landscape>(*landscape) : Landscape::Greenland;
}

std::string getLandscapeName(Landscape landscape)
{
    return landscapeChoice::getLandscapeName(static_cast<unsigned>(landscape));
}

reg::Key getKey(Landscape landscape, Class cls, Param param)
{
    return KEYS[static_cast<unsigned>(landscape)][static_cast<unsigned>(cls)][static_cast<unsigned>(param)];
}

reg::Key getKey(Class cls, Param param)
{
    return getKey(getLandscape(), cls, param);
}

int getValue(Class cls, Param param)
{
    return reg::value(getKey(cls, param));
}

void setValue(GraphicsModSettings& settings, Class cls, Param param, int value)
{
    const reg::Key key = getKey(cls, param);
    const reg::Entry& entry = reg::entry(key);
    const int clamped = std::clamp(value, entry.minValue, entry.maxValue);
    settings.set(key, clamped);
    reg::set(key, clamped);
}

void reset(GraphicsModSettings& settings, Class cls)
{
    for(unsigned p = 0; p < NUM_PARAMS; p++)
        setValue(settings, cls, static_cast<Param>(p), 0);
}

void setSuggestion(GraphicsModSettings& settings, Class cls)
{
    reset(settings, cls);
    switch(cls)
    {
        case Class::Building:
            setValue(settings, cls, Param::Shadow, SUGGESTED_BUILDING_SHADOW_PERCENT);
            setValue(settings, cls, Param::Saturation, SUGGESTED_BUILDING_SATURATION_PERCENT);
            break;
        case Class::Foliage:
            setValue(settings, cls, Param::Hue, SUGGESTED_FOLIAGE_HUE_DEGREES[static_cast<unsigned>(getLandscape())]);
            break;
        case Class::Ground: break;
    }
}

std::string getClassName(Class cls)
{
    switch(cls)
    {
        case Class::Building: return _("Buildings");
        case Class::Foliage: return _("Foliage");
        case Class::Ground: break;
    }
    return _("Ground");
}

std::string getParamName(Param param)
{
    switch(param)
    {
        case Param::Shadow: return _("Lift shadows");
        case Param::Contrast: return _("Contrast");
        case Param::Saturation: return _("Saturation");
        case Param::Hue: break;
    }
    return _("Hue");
}

std::string getValueText(Param param, int value)
{
    // The fonts of the game have no degree sign, so the unit is a word
    const std::string unit = param == Param::Hue ? _("deg") : "%";
    return helpers::format("%1$+d %2%", value, unit);
}

bool isWanted()
{
    if(reg::isFailed(KEYS[0][0][0]))
        return false;
    const ClassKeys& keys = getKeys();
    for(unsigned cls = 0; cls < NUM_CLASSES; cls++)
    {
        if(isClassSet(keys, cls))
            return true;
    }
    return getMidtoneLift() > 0.f;
}

Pass::Pass() = default;
Pass::~Pass() = default;

void Pass::release() noexcept
{
    gl_.reset();
}

void Pass::apply(unsigned maskTexture, unsigned width, unsigned height)
{
    if(!maskTexture || !width || !height || !isWanted())
        return;
    if(!gl_)
        gl_ = std::make_unique<Gl>();
    Gl& g = *gl_;
    if(!ensureProgram(g))
        return;
    const ClassKeys& keys = getKeys();
    std::array<float, NUM_CLASSES> shadow{}, contrast{}, saturation{}, hueCos{}, hueSin{}, median{}, darkEnd{};
    for(unsigned cls = 0; cls < NUM_CLASSES; cls++)
    {
        const auto value = [&keys, cls](Param param) {
            return static_cast<float>(reg::value(keys[cls][static_cast<unsigned>(param)]));
        };
        const float hue = value(Param::Hue) * DEGREES_TO_RADIANS;
        shadow[cls] = value(Param::Shadow) * PERCENT;
        contrast[cls] = value(Param::Contrast) * PERCENT;
        saturation[cls] = 1.f + value(Param::Saturation) * PERCENT;
        hueCos[cls] = std::cos(hue);
        hueSin[cls] = std::sin(hue);
        median[cls] = TONES[cls].median;
        darkEnd[cls] = TONES[cls].darkEnd;
    }
    glPushAttrib(GL_COLOR_BUFFER_BIT | GL_ENABLE_BIT | GL_VIEWPORT_BIT);
    glViewport(0, 0, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
    glActiveTexture(GL_TEXTURE0);
    copyImage(g, static_cast<int>(width), static_cast<int>(height));
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_BLEND);
    glUseProgram(g.program.get());
    glUniform2f(g.invSize, 1.f / static_cast<float>(width), 1.f / static_cast<float>(height));
    glUniform3fv(g.shadow, 1, shadow.data());
    glUniform3fv(g.contrast, 1, contrast.data());
    glUniform3fv(g.saturation, 1, saturation.data());
    glUniform3fv(g.hueCos, 1, hueCos.data());
    glUniform3fv(g.hueSin, 1, hueSin.data());
    glUniform3fv(g.median, 1, median.data());
    glUniform3fv(g.darkEnd, 1, darkEnd.data());
    glUniform1f(g.midtones, getMidtoneLift());
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, maskTexture);
    glActiveTexture(GL_TEXTURE0);
    glBegin(GL_QUADS);
    glVertex2f(-1.f, -1.f);
    glVertex2f(1.f, -1.f);
    glVertex2f(1.f, 1.f);
    glVertex2f(-1.f, 1.f);
    glEnd();
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
    glPopAttrib();
}

} // namespace graphicsMod::colourBalance
