// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/apron/GroundApron.h"
#include "graphicsMod/GBuffer.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "s25util/Log.h"
#include <glad/glad.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace graphicsMod::groundApron {

namespace {
    /// Size of a texel of the level the calm color is read from, in world pixels: about the size of the blades of the
    /// grass pattern of the HD ground, so the level holds their mean
    constexpr float CALM_TEXEL = 2.f;

    struct Gl
    {
        bool tried = false;
        gl::Program program;
        gl::Texture image;
        int imageWidth = 0, imageHeight = 0;
        GLint gbufferInvSize = -1, imageInvSize = -1, margin = -1, screenPerWorld = -1, width = -1, natureWidth = -1,
              calmLod = -1, keep = -1, wallsOnly = -1;
    };

    void releaseGl(bool /*contextCurrent*/);

    Gl& gl()
    {
        static Gl g;
        static const bool registered = (glContext::addReleaser(releaseGl), true);
        (void)registered;
        return g;
    }

    void releaseGl(bool /*contextCurrent*/) { gl() = Gl(); }

    // The full screen quad of the object shadows
    const graphicsMod::glsl::Source VERTEX_SHADER("light/ObjectShadow.vert.glsl");
    const graphicsMod::glsl::Source FRAGMENT_SHADER("apron/GroundApron.frag.glsl");

    /// Sets the program up on first use; false if it is not available
    bool ensureProgram(Gl& g)
    {
        if(g.tried)
            return g.program.isValid();
        g.tried = true;
        try
        {
            fallback::require(glCreateShader && glUseProgram && glActiveTexture, "OpenGL 2.0 functions are missing");
            g.program = glProgram::build(VERTEX_SHADER, FRAGMENT_SHADER, "ground apron shader", "ground apron shader",
                                         "ground apron program");
        } catch(const std::exception& e)
        {
            reg::fail(reg::Key::ground_apron, e.what());
            LOG.write("Ground apron is not available: %1%\n") % e.what();
            return false;
        }
        const GLuint program = g.program.get();
        glUseProgram(program);
        glUniform1i(glGetUniformLocation(program, "gbuffer"), 0);
        glUniform1i(glGetUniformLocation(program, "mask"), 1);
        glUniform1i(glGetUniformLocation(program, "image"), 2);
        g.gbufferInvSize = glGetUniformLocation(program, "gbufferInvSize");
        g.imageInvSize = glGetUniformLocation(program, "imageInvSize");
        g.margin = glGetUniformLocation(program, "margin");
        g.screenPerWorld = glGetUniformLocation(program, "screenPerWorld");
        g.width = glGetUniformLocation(program, "width");
        g.natureWidth = glGetUniformLocation(program, "natureWidth");
        g.calmLod = glGetUniformLocation(program, "calmLod");
        g.keep = glGetUniformLocation(program, "keep");
        g.wallsOnly = glGetUniformLocation(program, "wallsOnly");
        glUseProgram(0);
        return true;
    }

    /// Copies the world drawn so far (bound framebuffer, viewport at 0, 0) into the image texture with its mipmaps
    void copyImage(Gl& g, int width, int height)
    {
        if(!g.image.isValid())
            g.image.create();
        glBindTexture(GL_TEXTURE_2D, g.image.get());
        if(g.imageWidth != width || g.imageHeight != height)
        {
            glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, GL_TRUE);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            g.imageWidth = width;
            g.imageHeight = height;
        }
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, width, height);
    }

    unsigned getLevel() { return static_cast<unsigned>(reg::value(reg::Key::ground_apron)); }
    /// Setting "ground_apron_nature": the seam at the foot of natural objects, only with the apron
    float getNatureWidthNow()
    {
        return reg::value(reg::Key::ground_apron_nature) > 0 ? getNatureWidth(getLevel()) : 0.f;
    }
} // namespace

bool isWallsOnly()
{
    return reg::value(reg::Key::ground_apron_walls_only) > 0;
}

static_assert(static_cast<int>(MAX_LEVEL) == reg::entry(reg::Key::ground_apron).maxValue);

float getWidth(unsigned level)
{
    // World pixels from the foot: a narrow trodden strip, the widest about two steps of a settler
    constexpr float widths[MAX_LEVEL + 1] = {0.f, 3.f, 5.f, 8.f};
    return widths[std::min(level, MAX_LEVEL)];
}

float getNatureWidth(unsigned level)
{
    // A stone or a bush is lower and smaller than a building: only a light seam where its foot meets the grass
    constexpr float NATURE_SHARE = 0.6f;
    return NATURE_SHARE * getWidth(level);
}

float getCalmLod(float screenPerWorld)
{
    return std::log2(std::max(1.f, CALM_TEXEL * screenPerWorld));
}

bool isWanted()
{
    return getLevel() > 0 && !reg::isFailed(reg::Key::ground_apron) && gbuffer::isAvailable();
}

void apply(unsigned maskTexture, unsigned width, unsigned height, const float keep)
{
    if(!isWanted() || !maskTexture || !width || !height || keep <= 0.f)
        return;
    gbuffer::Target target{};
    Gl& g = gl();
    if(!gbuffer::getTarget(target) || !ensureProgram(g))
        return;
    glPushAttrib(GL_COLOR_BUFFER_BIT | GL_ENABLE_BIT | GL_VIEWPORT_BIT);
    glViewport(0, 0, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
    glActiveTexture(GL_TEXTURE2);
    copyImage(g, static_cast<int>(width), static_cast<int>(height));
    glDisable(GL_ALPHA_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(g.program.get());
    glUniform2f(g.gbufferInvSize, 1.f / static_cast<float>(target.width), 1.f / static_cast<float>(target.height));
    glUniform2f(g.imageInvSize, 1.f / static_cast<float>(width), 1.f / static_cast<float>(height));
    glUniform1f(g.margin, static_cast<float>(target.margin));
    glUniform1f(g.screenPerWorld, target.screenPerWorld);
    glUniform1f(g.width, getWidth(getLevel()));
    glUniform1f(g.natureWidth, getNatureWidthNow());
    glUniform1f(g.calmLod, getCalmLod(target.screenPerWorld));
    glUniform1f(g.keep, keep);
    glUniform1f(g.wallsOnly, isWallsOnly() ? 1.f : 0.f);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, maskTexture);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, target.texture);
    glBegin(GL_QUADS);
    glVertex2f(-1.f, -1.f);
    glVertex2f(1.f, -1.f);
    glVertex2f(1.f, 1.f);
    glVertex2f(-1.f, 1.f);
    glEnd();
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
    glPopAttrib();
}

} // namespace graphicsMod::groundApron
