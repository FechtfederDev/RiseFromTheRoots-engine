// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/terrain/GroundPatches.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/SpriteBatch.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/terrain/HdGround.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace graphicsMod::groundPatches {

namespace {
    /// Byte of a color channel at full strength
    constexpr float COLOR_MAX = 255.f;

    const glsl::Source VERTEX_SHADER("terrain/GroundPatches.vert.glsl");
    const glsl::Source FRAGMENT_SHADER("terrain/GroundPatches.frag.glsl");

    bool isInSand(const frame::FrameContext& context)
    {
        return context.world.sandPaint && reg::value(reg::Key::ground_patch_terrain) != 0
               && !reg::isFailed(reg::Key::ground_patch_terrain);
    }
} // namespace

void Patches::add(const frame::SpriteTexture& texture, const frame::SpriteArrays& arrays)
{
    Quad quad;
    quad.texture = texture.patch;
    quad.core = texture.patchCore;
    quad.cover = texture.patchCover;
    quad.shade = shade_;
    std::copy_n(arrays.vertices, quad.vertices.size(), quad.vertices.begin());
    std::copy_n(arrays.texCoords, quad.texCoords.size(), quad.texCoords.begin());
    for(size_t i = 0; i < QUAD_VERTICES; i++)
    {
        for(size_t c = 0; c < arrays.color.size(); c++)
            quad.colors[(i * arrays.color.size()) + c] =
              arrays.colors ? arrays.colors[(i * arrays.color.size()) + c] : arrays.color[c];
    }
    quads_.push_back(quad);
}

template<typename AddDraw>
void Patches::addDraws(const AddDraw& addDraw) const
{
    const auto addQuad = [&addDraw](const Quad& quad, const unsigned texture) {
        frame::SpriteArrays arrays;
        arrays.vertices = quad.vertices.data();
        arrays.texCoords = quad.texCoords.data();
        arrays.colors = quad.colors.data();
        addDraw(texture, static_cast<GLsizei>(QUAD_VERTICES), arrays);
    };
    for(const Quad& quad : quads_)
        addQuad(quad, quad.texture);
    for(const Quad& quad : quads_)
        addQuad(quad, quad.core);
}

void Patches::appendTo(spriteBatch::Batch& batch) const
{
    addDraws([&batch](const unsigned texture, const GLsizei numVertices, const frame::SpriteArrays& arrays) {
        batch.add(texture, numVertices, arrays, 0.f);
    });
}

void Patches::releaseGl() noexcept
{
    sand_ = Sand();
}

bool Patches::ensureProgram()
{
    if(sand_.tried)
        return sand_.program.isValid();
    sand_.tried = true;
    try
    {
        fallback::require(glCreateShader && glUseProgram && glUniform2f, "OpenGL 2.0 functions are missing");
        sand_.program = glProgram::build(VERTEX_SHADER, FRAGMENT_SHADER, "ground patch shader", "ground patch shader",
                                         "ground patch program");
    } catch(const std::exception& e)
    {
        // (drawn in their own pixels from now on, the fallback reports it)
        reg::fail(reg::Key::ground_patch_terrain, e.what());
        return false;
    }
    const GLuint program = sand_.program.get();
    glUseProgram(program);
    glUniform1i(glGetUniformLocation(program, "uCover"), 0);
    sand_.offset = glGetUniformLocation(program, "uOffset");
    sand_.groundY = glGetUniformLocation(program, "uGroundY");
    glUseProgram(0);
    return true;
}

bool Patches::drawInSand(const frame::FrameContext& context, const PointF& offset)
{
    if(!ensureProgram())
        return false;
    const GLuint program = sand_.program.get();
    glUseProgram(program);
    hdGround::apply(program, context.world.sandPaint, context.world.groundPeriodPx, 0.f);
    glUniform2f(sand_.offset, offset.x, offset.y);
    glUniform1f(sand_.groundY, frame::GROUND_Y_SCALE);
    glActiveTexture(GL_TEXTURE0);
    // (the texture bound before stays bound after, as the video driver remembers it)
    GLint prev = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev);
    // (client arrays as the sprites draw without the batch; vertex and texture coordinate arrays are on in the world)
    for(const Quad& quad : quads_)
    {
        std::array<GLubyte, 4 * QUAD_VERTICES> colors = quad.colors;
        for(size_t i = 0; i < QUAD_VERTICES; i++)
        {
            for(size_t c = 0; c < 3; c++)
                colors[(i * 4) + c] =
                  static_cast<GLubyte>(std::lround(std::min(quad.shade * colors[(i * 4) + c], COLOR_MAX)));
        }
        glBindTexture(GL_TEXTURE_2D, quad.cover);
        glEnableClientState(GL_COLOR_ARRAY);
        glVertexPointer(2, GL_FLOAT, 0, quad.vertices.data());
        glTexCoordPointer(2, GL_FLOAT, 0, quad.texCoords.data());
        glColorPointer(4, GL_UNSIGNED_BYTE, 0, colors.data());
        glDrawArrays(GL_QUADS, 0, static_cast<GLsizei>(QUAD_VERTICES));
        glDisableClientState(GL_COLOR_ARRAY);
    }
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prev));
    glUseProgram(0);
    // (the color the sprites draw in after a color array, see spriteBatch)
    glColor4ub(255, 255, 255, 255);
    return true;
}

bool Patches::draw(const frame::FrameContext& context, const PointF& offset)
{
    if(empty())
        return true;
    if(isInSand(context) && drawInSand(context, offset))
        return true;
    spriteBatch::begin();
    if(!spriteBatch::isCollecting())
        return false;
    addDraws([](const unsigned texture, const GLsizei numVertices, const frame::SpriteArrays& arrays) {
        spriteBatch::add(texture, numVertices, arrays, 0.f);
    });
    spriteBatch::end();
    return true;
}

} // namespace graphicsMod::groundPatches
