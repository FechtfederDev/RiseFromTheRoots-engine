// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "TerrainLavaGround.h"
#include "Register.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/frame/FrameContext.h"
#include <glad/glad.h>
#include <algorithm>
#include <cmath>
#include <deque>

namespace graphicsMod::terrainLavaGround {
namespace reg = graphicsMod::reg;

namespace {
    // BEGIN TERRAIN LAVA GROUND PARAMS (parsed by external benchmarks)
    // {darken, contrast, relief, scorch} per level 1 to 3
    const std::array<Params, 3> PARAMS = {{
      {0.88f, 0.25f, 0.5f, 0.9f},
      {0.78f, 0.5f, 0.8f, 0.8f},
      {0.68f, 0.75f, 1.1f, 0.7f},
    }};
    // END TERRAIN LAVA GROUND PARAMS

    // The map as the shader reads it: ground x = node x * frame::NODE_DX, ground y = node row * NODE_DY *
    // GROUND_Y_SCALE
    constexpr float NODE_DY = 28.f;

    struct Uniforms
    {
        unsigned program = 0;
        GLint on = -1, param = -1, texel = -1, texMax = -1, nearTex = -1, nearMap = -1;
    };
    struct State
    {
        unsigned width = 0, height = 0;
        std::vector<uint8_t> field;
        bool dirty = false;
        gl::Texture texture;
        Uniforms uniforms;
    };
    void releaseGl(bool /*contextCurrent*/);
    State& state()
    {
        static State s;
        static const bool registered = (graphicsMod::glContext::addReleaser(releaseGl), true);
        (void)registered;
        return s;
    }
    void releaseGl(bool /*contextCurrent*/)
    {
        State& s = state();
        s.texture.reset();
        s.dirty = !s.field.empty();
        s.uniforms = Uniforms{};
    }

    const graphicsMod::glsl::Source GLSL("terrain/TerrainLavaGround.glsl");

    gl::Texture createTexture(const State& s)
    {
        gl::Texture texture;
        texture.create();
        GLint prev = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
        glBindTexture(GL_TEXTURE_2D, texture.get());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE8, static_cast<GLsizei>(s.width), static_cast<GLsizei>(s.height), 0,
                     GL_LUMINANCE, GL_UNSIGNED_BYTE, s.field.data());
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prev));
        return texture;
    }
} // namespace

static_assert(static_cast<int>(MAX_LEVEL) == reg::entry(reg::Key::terrain_lava_ground).maxValue);
void setLevel(unsigned level)
{
    reg::set(reg::Key::terrain_lava_ground, static_cast<int>(std::min(level, MAX_LEVEL)));
}

unsigned getLevel()
{
    return static_cast<unsigned>(reg::value(reg::Key::terrain_lava_ground));
}

bool isOn()
{
    return static_cast<unsigned>(reg::value(reg::Key::terrain_lava_ground)) > 0;
}

Params getParams(unsigned level)
{
    if(level == 0)
        return {1.f, 0.f, 0.f, 1.f};
    return PARAMS[std::min(level, MAX_LEVEL) - 1];
}

std::array<float, 3> getStoneTone(unsigned level)
{
    if(level == 0)
        return {{1.f, 1.f, 1.f}};
    const Params p = getParams(level);
    const float f = p.darken * p.scorch;
    return {{f * SCORCH_TINT[0], f * SCORCH_TINT[1], f * SCORCH_TINT[2]}};
}

bool isGroundTerrain(bool winter, unsigned landscapeS2Id, uint8_t s2Id)
{
    return !winter && landscapeS2Id == 1 && s2Id == 0x12;
}

std::vector<uint8_t> makeNearField(unsigned width, unsigned height, const std::vector<bool>& lavaNode)
{
    const size_t n = static_cast<size_t>(width) * height;
    std::vector<uint8_t> field(n, 0);
    if(width == 0 || height == 0 || lavaNode.size() != n)
        return field;
    const unsigned reach = static_cast<unsigned>(std::ceil(REACH_NODES));
    std::vector<int> steps(n, -1);
    std::deque<size_t> queue;
    for(size_t i = 0; i < n; i++)
    {
        if(lavaNode[i])
        {
            steps[i] = 0;
            queue.push_back(i);
        }
    }
    while(!queue.empty())
    {
        const size_t i = queue.front();
        queue.pop_front();
        if(static_cast<unsigned>(steps[i]) >= reach)
            continue;
        const int x = static_cast<int>(i % width), y = static_cast<int>(i / width);
        const int w = static_cast<int>(width), h = static_cast<int>(height);
        // Neighbours: west, east, and in the rows above and below the two nodes next to it (odd rows are shifted half a
        // node to the right: above an even row x - 1 and x, above an odd row x and x + 1)
        const int shift = (y & 1) ? 0 : -1;
        const std::array<std::array<int, 2>, 6> around = {{{{x - 1, y}},
                                                           {{x + 1, y}},
                                                           {{x + shift, y - 1}},
                                                           {{x + shift + 1, y - 1}},
                                                           {{x + shift, y + 1}},
                                                           {{x + shift + 1, y + 1}}}};
        for(const auto& p : around)
        {
            const int nx = ((p[0] % w) + w) % w, ny = ((p[1] % h) + h) % h;
            const size_t j = static_cast<size_t>(ny) * width + static_cast<size_t>(nx);
            if(steps[j] < 0)
            {
                steps[j] = steps[i] + 1;
                queue.push_back(j);
            }
        }
    }
    for(size_t i = 0; i < n; i++)
    {
        if(steps[i] >= 0)
            field[i] = static_cast<uint8_t>(
              std::lround(255.f * std::clamp(1.f - static_cast<float>(steps[i]) / REACH_NODES, 0.f, 1.f)));
    }
    return field;
}

void setNearField(unsigned width, unsigned height, std::vector<uint8_t> field)
{
    State& s = state();
    s.width = width;
    s.height = height;
    s.field = std::move(field);
    s.dirty = true;
}

const char* getGlsl()
{
    return GLSL;
}

bool apply(unsigned program, bool ground, const std::array<float, 2>& textureExtent)
{
    State& s = state();
    Uniforms& u = s.uniforms;
    if(u.program != program)
    {
        u = Uniforms{};
        u.program = program;
        const auto loc = [&](const char* name) { return glGetUniformLocation(program, name); };
        u.on = loc("uLavaGround");
        u.param = loc("uLavaGroundP");
        u.texel = loc("uLavaGroundTexel");
        u.texMax = loc("uLavaGroundTexMax");
        u.nearTex = loc("uLavaNear");
        u.nearMap = loc("uLavaNearMap");
    }
    if(u.on < 0)
        return false;
    if(!isOn() || !ground)
    {
        glUniform1f(u.on, 0.f);
        return false;
    }
    glUniform1f(u.on, static_cast<float>(getLevel()));
    const Params p = getParams(getLevel());
    glUniform4f(u.param, p.darken, p.contrast, p.relief, p.scorch);
    GLint texW = 0, texH = 0;
    if(textureExtent[0] > 0.f && textureExtent[1] > 0.f)
    {
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &texW);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &texH);
    }
    const bool smooth = texW > 0 && texH > 0;
    glUniform2f(u.texel, smooth ? 1.f / static_cast<float>(texW) : 0.f, smooth ? 1.f / static_cast<float>(texH) : 0.f);
    glUniform2f(u.texMax, smooth ? textureExtent[0] : 0.f, smooth ? textureExtent[1] : 0.f);
    // The field of the closeness to the lava (an empty field: 1 texel of 0, no scorch)
    if(s.dirty || !s.texture.isValid())
    {
        s.texture.reset();
        State blank;
        const bool has = !s.field.empty() && s.width > 0 && s.height > 0;
        if(!has)
        {
            blank.width = blank.height = 1;
            blank.field = {0};
            s.texture = createTexture(blank);
        } else
            s.texture = createTexture(s);
        s.dirty = false;
    }
    GLint active = GL_TEXTURE0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    glActiveTexture(GL_TEXTURE0 + NEAR_UNIT);
    glBindTexture(GL_TEXTURE_2D, s.texture.get());
    glActiveTexture(static_cast<GLenum>(active));
    glUniform1i(u.nearTex, static_cast<GLint>(NEAR_UNIT));
    const bool has = !s.field.empty() && s.width > 0 && s.height > 0;
    const float w = has ? static_cast<float>(s.width) : 1.f, h = has ? static_cast<float>(s.height) : 1.f;
    glUniform4f(u.nearMap, 1.f / frame::NODE_DX, 1.f / (NODE_DY * frame::GROUND_Y_SCALE), 1.f / w, 1.f / h);
    return true;
}

} // namespace graphicsMod::terrainLavaGround
