// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/SignLayer.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "s25util/Log.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <vector>

namespace graphicsMod::signLayer {

/// Calls func(cell) for the cells the box of the vertices touches until it returns true; true if it did
template<class T_Func>
bool Signs::anyCell(const spriteBatch::Vertex* vertices, const size_t numVertices, T_Func&& func)
{
    const auto toCell = [](const GLfloat position) { return static_cast<int>(std::floor(position / CELL)); };
    const auto [left, right] =
      std::minmax_element(vertices, vertices + numVertices, [](const auto& a, const auto& b) { return a.x < b.x; });
    const auto [top, bottom] =
      std::minmax_element(vertices, vertices + numVertices, [](const auto& a, const auto& b) { return a.y < b.y; });
    const int lastColumn = std::min(toCell(right->x), toCell(left->x) + GRID - 1);
    const int lastRow = std::min(toCell(bottom->y), toCell(top->y) + GRID - 1);
    for(int row = toCell(top->y); row <= lastRow; row++)
    {
        for(int column = toCell(left->x); column <= lastColumn; column++)
        {
            const auto cell = (static_cast<size_t>(row & (GRID - 1)) * GRID) + static_cast<size_t>(column & (GRID - 1));
            if(func(cell))
                return true;
        }
    }
    return false;
}

void Signs::clear()
{
    batch_.clear();
    cells_.reset();
    isCovered_ = false;
}

void Signs::add(const unsigned texture, const frame::SpriteArrays& arrays)
{
    constexpr GLsizei quadVertices = 4;
    const size_t first = batch_.getVertices().size();
    batch_.add(texture, quadVertices, arrays, 0.f);
    anyCell(&batch_.getVertices()[first], quadVertices, [this](const size_t cell) {
        cells_.set(cell);
        return false;
    });
}

void Signs::cover(const spriteBatch::Batch& sprites, const size_t first, const GLfloat minAlpha)
{
    const std::vector<spriteBatch::Draw>& draws = sprites.getDraws();
    for(size_t i = first; i < draws.size(); i++)
    {
        const spriteBatch::Draw& draw = draws[i];
        // (a shade or a light on a sprite belongs to what it lies on)
        if(draw.blend != spriteBatch::Blend::Normal)
            continue;
        if(anyCell(&sprites.getVertices()[draw.first], draw.count,
                   [this](const size_t cell) { return cells_.test(cell); }))
        {
            batch_.addErasing(sprites, draw, std::max(minAlpha, draw.minAlpha));
            isCovered_ = true;
        }
    }
}

namespace {
    /// Name of the layer in the fallback report
    constexpr char NAME[] = "sign layer";

    const graphicsMod::glsl::Source VERTEX_SHADER("light/ObjectShadow.vert.glsl");
    const graphicsMod::glsl::Source FRAGMENT_SHADER("sprites/SignLayer.frag.glsl");
} // namespace

void Renderer::ensureProgram()
{
    if(gl_.program.isValid())
        return;
    fallback::require(spriteBatch::canDrawLayer(), "separate blending of the alpha is missing");
    fallback::require(gl_.fb.load(glContext::getProcLoader()), "no framebuffer objects");
    gl_.program = glProgram::build(VERTEX_SHADER, FRAGMENT_SHADER, "sign layer shader (vertex)",
                                   "sign layer shader (fragment)", "sign layer shader (link)");
    gl_.invSize = glGetUniformLocation(gl_.program.get(), "uInvSize");
    glUseProgram(gl_.program.get());
    glUniform1i(glGetUniformLocation(gl_.program.get(), "uLayer"), 0);
    glUseProgram(0);
}

/// The layer in the size of the image, the framebuffer bound is left to the caller
void Renderer::ensureLayer(const int width, const int height)
{
    if(gl_.width == width && gl_.height == height)
        return;
    gl_.width = gl_.height = 0;
    gl_.fbo.reset();
    gl_.layer.create();
    VIDEODRIVER.bindTexture(gl_.layer.get());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    gl_.fbo.create(gl_.fb);
    gl_.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, gl_.fbo.get());
    gl_.fb.framebufferTexture2D(glFramebuffer::FRAMEBUFFER, glFramebuffer::COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                                gl_.layer.get(), 0);
    fallback::require(gl_.fb.isComplete(NAME), "framebuffer incomplete");
    gl_.width = width;
    gl_.height = height;
}

/// Lays the layer over the image bound now (inside the scissor box of the world)
void Renderer::drawLayer() const
{
    static const std::array<GLfloat, 8> corners = {-1.f, -1.f, 1.f, -1.f, 1.f, 1.f, -1.f, 1.f};
    glPushAttrib(GL_COLOR_BUFFER_BIT | GL_ENABLE_BIT);
    glDisable(GL_CULL_FACE);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(gl_.program.get());
    glUniform2f(gl_.invSize, 1.f / static_cast<float>(gl_.width), 1.f / static_cast<float>(gl_.height));
    VIDEODRIVER.bindTexture(gl_.layer.get());
    glVertexPointer(2, GL_FLOAT, 0, corners.data());
    glTexCoordPointer(2, GL_FLOAT, 0, corners.data());
    glDrawArrays(GL_QUADS, 0, 4);
    glUseProgram(0);
    glPopAttrib();
    // (nothing keeps the layer bound while it is drawn into)
    VIDEODRIVER.bindTexture(0);
}

/// Draws the signs without what the sprites over them hide. False if the driver lacks something.
bool Renderer::drawCovered()
{
    if(fallback::isFailed(NAME))
        return false;
    std::array<GLint, 4> viewport{};
    glGetIntegerv(GL_VIEWPORT, viewport.data());
    if(viewport[0] != 0 || viewport[1] != 0 || viewport[2] <= 0 || viewport[3] <= 0)
        return false;
    GLint prevFbo = 0;
    glGetIntegerv(glFramebuffer::FRAMEBUFFER_BINDING, &prevFbo);
    try
    {
        ensureProgram();
        ensureLayer(viewport[2], viewport[3]);
    } catch(const std::exception& e)
    {
        if(gl_.fb.bindFramebuffer)
            gl_.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, static_cast<GLuint>(prevFbo));
        fallback::fail(NAME, e.what());
        LOG.write("The symbols of the construction aid are drawn over the objects: %1%\n") % e.what();
        return false;
    }
    gl_.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, gl_.fbo.get());
    glPushAttrib(GL_COLOR_BUFFER_BIT);
    glClearColor(0.f, 0.f, 0.f, 0.f);
    glClear(GL_COLOR_BUFFER_BIT);
    glPopAttrib();
    spriteBatch::draw(signs_.getBatch(), spriteBatch::Target::Layer);
    gl_.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, static_cast<GLuint>(prevFbo));
    drawLayer();
    return true;
}

void Renderer::cover(const size_t first, const GLfloat minAlpha)
{
    if(!signs_.empty())
        signs_.cover(spriteBatch::getCollected(), first, minAlpha);
}

void Renderer::cover(const unsigned texture, const GLsizei numVertices, const frame::SpriteArrays& arrays,
                     const GLfloat minAlpha)
{
    if(signs_.empty())
        return;
    spriteBatch::Batch sprite;
    sprite.add(texture, numVertices, arrays, minAlpha);
    signs_.cover(sprite, 0, minAlpha);
}

void Renderer::draw()
{
    if(signs_.empty())
        return;
    if(!signs_.isCovered() || !drawCovered())
        spriteBatch::draw(signs_.getBatch(), spriteBatch::Target::Image);
    signs_.clear();
}

} // namespace graphicsMod::signLayer
