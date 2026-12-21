// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "TerrainNoiseMap.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/GlBake.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "s25util/Log.h"
#include <glad/glad.h>
#include <algorithm>
#include <cmath>
#include <exception>
#include <string>

namespace graphicsMod::terrainNoiseMap {

namespace {
    const graphicsMod::glsl::Source GLSL("terrain/TerrainNoiseMap.glsl");
    const graphicsMod::glsl::Source NOISE_GLSL("terrain/TerrainSurface.noise.glsl");
    // The full screen quad of the object shadows
    const graphicsMod::glsl::Source VERTEX_SHADER("light/ObjectShadow.vert.glsl");
    const graphicsMod::glsl::Source BAKE_SHADER("terrain/TerrainNoiseMap.bake.frag.glsl");
} // namespace

const char* getGlsl()
{
    return GLSL;
}

std::array<unsigned, 2> getSize(const std::array<float, 2>& periodPx, unsigned maxTextureSize)
{
    const auto most = static_cast<float>(std::min(MAX_TEXELS, maxTextureSize));
    std::array<unsigned, 2> size{};
    for(unsigned i = 0; i < 2; i++)
    {
        const float texels = std::min(std::ceil(periodPx[i] / TEXEL_PX), most);
        if(texels < 1.f || periodPx[i] / texels > MAX_TEXEL_PX)
            return {0, 0};
        size[i] = static_cast<unsigned>(texels);
    }
    return size;
}

void NoiseMap::prepareBake()
{
    GLint units = 0;
    glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &units);
    fallback::require(units > static_cast<GLint>(TEXTURE_UNIT), "no texture unit for the terrain noise map");
    fallback::require(fb_.load(glContext::getProcLoader()), "framebuffer objects are not available");
    GLint maxSize = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxSize);
    maxTextureSize_ = static_cast<unsigned>(std::max(maxSize, 1));
    const std::string fragment = std::string("#version 120\n") + NOISE_GLSL.text() + GLSL.text() + BAKE_SHADER.text();
    bake_ = glProgram::build(VERTEX_SHADER, fragment.c_str(), "terrain noise map (vertex)",
                             "terrain noise map (fragment)", "terrain noise map (link)");
    bakeTexelPx_ = glGetUniformLocation(bake_.get(), "uTexelPx");
    bakePeriod_ = glGetUniformLocation(bake_.get(), "uPeriod");
}

bool NoiseMap::ensureMap(const std::array<float, 2>& periodPx, const SetLayers& setLayers)
{
    if(map_.isValid() && mapPeriod_ == periodPx)
        return true;
    if(isUnavailable_)
        return false;
    try
    {
        if(!bake_.isValid())
            prepareBake();
        const std::array<unsigned, 2> size = getSize(periodPx, maxTextureSize_);
        if(size[0] == 0)
        {
            map_.reset();
            return false;
        }
        const GLuint program = bake_.get();
        map_ = glBake::render(
          fb_, program, {size[0], size[1], GL_RGBA8},
          [&] {
              glUniform2f(bakeTexelPx_, periodPx[0] / static_cast<float>(size[0]),
                          periodPx[1] / static_cast<float>(size[1]));
              glUniform2f(bakePeriod_, periodPx[0], periodPx[1]);
              setLayers(program);
          },
          "terrain noise map");
        mapPeriod_ = periodPx;
        LOG.write("Terrain noise map baked: %1% x %2% texels\n") % size[0] % size[1];
        return true;
    } catch(const std::exception& e)
    {
        isUnavailable_ = true;
        map_.reset();
        LOG.write("The terrain shader computes its noise (no noise map): %1%\n") % e.what();
        return false;
    }
}

void NoiseMap::apply(unsigned program, const std::array<float, 2>& periodPx, const SetLayers& setLayers)
{
    if(program_ != program)
    {
        program_ = program;
        uMap_ = glGetUniformLocation(program, "uNoiseMap");
        uScale_ = glGetUniformLocation(program, "uNoiseMapScale");
    }
    if(uScale_ < 0)
        return;
    GLint active = GL_TEXTURE0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    glActiveTexture(GL_TEXTURE0 + TEXTURE_UNIT);
    const bool hasMap = ensureMap(periodPx, setLayers);
    if(hasMap)
        glBindTexture(GL_TEXTURE_2D, map_.get());
    glActiveTexture(static_cast<GLenum>(active));
    if(!hasMap)
    {
        glUniform2f(uScale_, 0.f, 0.f);
        return;
    }
    glUniform1i(uMap_, static_cast<GLint>(TEXTURE_UNIT));
    glUniform2f(uScale_, 1.f / periodPx[0], 1.f / periodPx[1]);
}

} // namespace graphicsMod::terrainNoiseMap
