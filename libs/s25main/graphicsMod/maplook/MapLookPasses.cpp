// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewOverlay.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/maplook/MapLook.internal.h"
#include "s25util/Log.h"
#include <glad/glad.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace graphicsMod::mapLook {

using detail::CONTRAST_PIVOT;
using detail::createLightTexture;
using detail::drawGlow;
using detail::drawRoads;
using detail::getLightColours;
using detail::getPlayerTints;
using detail::Gl;
using detail::PAPER_TINT;
using detail::PLAYER_FROM_SATURATION;
using detail::PLAYER_FULL_SATURATION;
using detail::PLAYER_HUE_FAR;
using detail::PLAYER_HUE_NEAR;
using detail::ROAD_LIGHT_TINT;
using detail::Sprite;
using detail::State;
using detail::state;

namespace {
    /// Opacity of the texture from which a sprite counts as its body in the mask of the look (as in the mask pass)
    constexpr float MASK_BODY_MIN_ALPHA = 0.5f;

    void releaseGl(bool /*contextCurrent*/);

    /// The GL objects of the passes in the state of the map look, released with the GL context
    Gl& gl()
    {
        static const bool registered = (glContext::addReleaser(releaseGl), true);
        (void)registered;
        return state().gl;
    }

    void releaseGl(bool /*contextCurrent*/) { gl() = Gl(); }

    // The full screen quad of the object shadows
    const graphicsMod::glsl::Source VERTEX_SHADER("light/ObjectShadow.vert.glsl");
    const graphicsMod::glsl::Source FRAGMENT_SHADER("maplook/MapLook.colour.frag.glsl");
    // The sprites of the batch with their vertex colors
    const graphicsMod::glsl::Source FADE_VERTEX_SHADER("sprites/SoftEdge.vert.glsl");
    const graphicsMod::glsl::Source FADE_FRAGMENT_SHADER("maplook/MapLook.fade.frag.glsl");

    /// Sets the program and the texture of the lights up on first use; false if they are not available
    bool ensureGl(Gl& g)
    {
        if(g.tried)
            return g.program.isValid();
        g.tried = true;
        try
        {
            fallback::require(glCreateShader && glUseProgram && glActiveTexture && glBlendEquation && glGetPointerv,
                              "OpenGL 2.0 functions are missing");
            fallback::require(g.fb.load(glContext::getProcLoader()), "no framebuffer objects");
            g.program = glProgram::build(VERTEX_SHADER, FRAGMENT_SHADER, "map look shader", "map look shader",
                                         "map look program");
            g.fadeProgram = glProgram::build(FADE_VERTEX_SHADER, FADE_FRAGMENT_SHADER, "map look fade shader",
                                             "map look fade shader", "map look fade program");
        } catch(const std::exception& e)
        {
            reg::fail(reg::Key::map_look, e.what());
            LOG.write("The map look is not available: %1%\n") % e.what();
            return false;
        }
        const GLuint program = g.program.get();
        glUseProgram(program);
        glUniform1i(glGetUniformLocation(program, "image"), 0);
        glUniform1i(glGetUniformLocation(program, "cover"), 1);
        glUniform1i(glGetUniformLocation(program, "glow"), 2);
        g.invSize = glGetUniformLocation(program, "invSize");
        g.colour = glGetUniformLocation(program, "colour");
        g.contrast = glGetUniformLocation(program, "contrast");
        g.colourKept = glGetUniformLocation(program, "colourKept");
        g.roadKept = glGetUniformLocation(program, "roadKept");
        g.pivot = glGetUniformLocation(program, "pivot");
        g.paper = glGetUniformLocation(program, "paper");
        g.roadLight = glGetUniformLocation(program, "roadLight");
        g.playerTints = glGetUniformLocation(program, "playerTints");
        g.numPlayerTints = glGetUniformLocation(program, "numPlayerTints");
        g.saturation = glGetUniformLocation(program, "saturation");
        g.hue = glGetUniformLocation(program, "hue");
        g.style = glGetUniformLocation(program, "style");
        g.planShare = glGetUniformLocation(program, "planShare");
        g.planStrong = glGetUniformLocation(program, "planStrong");
        g.planOrigin = glGetUniformLocation(program, "planOrigin");
        g.planScale = glGetUniformLocation(program, "planScale");
        glUseProgram(g.fadeProgram.get());
        glUniform1i(glGetUniformLocation(g.fadeProgram.get(), "uTex"), 0);
        glUniform1f(glGetUniformLocation(g.fadeProgram.get(), "uColorScale"), 1.f);
        g.fadeMinAlpha = glGetUniformLocation(g.fadeProgram.get(), "uMinAlpha");
        glUseProgram(0);
        createLightTexture(g);
        return true;
    }

    gl::Texture createTarget(int width, int height)
    {
        gl::Texture texture;
        texture.create();
        glBindTexture(GL_TEXTURE_2D, texture.get());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        return texture;
    }

    gl::Framebuffer attach(const glFramebuffer::Functions& fb, const gl::Texture& texture)
    {
        gl::Framebuffer fbo;
        fbo.create(fb);
        fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, fbo.get());
        fb.framebufferTexture2D(glFramebuffer::FRAMEBUFFER, glFramebuffer::COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                                texture.get(), 0);
        if(!fb.isComplete("map look"))
            throw std::runtime_error("map look: framebuffer incomplete");
        return fbo;
    }

    /// The textures of what covers the pixels and of the glow in the size of the image; false if they cannot be set up
    bool ensureTargets(Gl& g, int width, int height, GLuint prevFbo)
    {
        if(g.targetWidth == width && g.targetHeight == height)
            return true;
        try
        {
            g.coverFbo.reset();
            g.glowFbo.reset();
            g.cover = createTarget(width, height);
            g.glow = createTarget(width, height);
            g.coverFbo = attach(g.fb, g.cover);
            g.glowFbo = attach(g.fb, g.glow);
        } catch(const std::exception& e)
        {
            g.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, prevFbo);
            reg::fail(reg::Key::map_look, e.what());
            LOG.write("The map look is not available: %1%\n") % e.what();
            return false;
        }
        g.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, prevFbo);
        glBindTexture(GL_TEXTURE_2D, 0);
        g.targetWidth = width;
        g.targetHeight = height;
        return true;
    }

    void copyImage(Gl& g, unsigned width, unsigned height)
    {
        const auto w = static_cast<int>(width), h = static_cast<int>(height);
        if(!g.image.isValid())
            g.image.create();
        glBindTexture(GL_TEXTURE_2D, g.image.get());
        if(g.imageWidth != w || g.imageHeight != h)
        {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            g.imageWidth = w;
            g.imageHeight = h;
        }
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
    }

    /// The sprites kept into red of the bound target: for the cover by their opacity above their alpha test, as
    /// layers flat with the value of their layer where they are a body (red only)
    enum class SpriteMode
    {
        Cover,  ///< the objects that keep their colour into red
        Layers, ///< those as flat layers
        Alpha   ///< all collected objects into the alpha of the target by their opacity (cover of the ground)
    };
    void drawSprites(State& s, const SpriteMode mode)
    {
        const bool asLayers = mode == SpriteMode::Layers;
        if(s.sprites.empty())
            return;
        // The sprites keep their vertices where they were collected: sorted by texture, alpha test and layer in place
        std::stable_sort(s.sprites.begin(), s.sprites.end(), [](const Sprite& a, const Sprite& b) {
            if(a.texture != b.texture)
                return a.texture < b.texture;
            return a.minAlpha != b.minAlpha ? a.minAlpha < b.minAlpha : a.layer < b.layer;
        });
        // Red times the alpha of the texture (cover) or red as it is (layers), the alpha for the alpha test
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
        glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, asLayers ? GL_REPLACE : GL_MODULATE);
        if(asLayers)
        {
            // The game draws with a scale of 2, which would double the layer ids
            glTexEnvf(GL_TEXTURE_ENV, GL_RGB_SCALE, 1.f);
        }
        glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_PRIMARY_COLOR);
        glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_RGB, GL_SRC_COLOR);
        glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_RGB, GL_TEXTURE);
        glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_RGB, GL_SRC_ALPHA);
        glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_REPLACE);
        glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, GL_TEXTURE);
        glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_ALPHA, GL_SRC_ALPHA);
        glEnable(GL_ALPHA_TEST);
        for(size_t begin = 0; begin < s.sprites.size();)
        {
            const Sprite& first = s.sprites[begin];
            // (the cover holds the share of the highlighted in its red and their pulse in its blue: one of each for all
            // quads drawn at once)
            std::optional<std::pair<float, float>> highlight;
            size_t end = begin;
            for(; end < s.sprites.size(); end++)
            {
                const Sprite& sprite = s.sprites[end];
                if(sprite.texture != first.texture || sprite.minAlpha != first.minAlpha
                   || (asLayers && sprite.layer != first.layer))
                    break;
                if(sprite.onlyCover && mode != SpriteMode::Alpha)
                    continue;
                // (the cover takes the frames of a blended sway by their shares, drawFading)
                if(sprite.fadeShare && !asLayers)
                    continue;
                // (in the blueprint view only the highlighted objects keep their colour)
                if(mode == SpriteMode::Cover && farView::showsPlanLook() && !sprite.isHighlighted)
                    continue;
                if(mode == SpriteMode::Cover)
                {
                    const std::pair<float, float> own(sprite.highlightShare, sprite.pulseLevel);
                    if(highlight && *highlight != own)
                        break;
                    highlight = own;
                }
                const auto from = static_cast<std::ptrdiff_t>(sprite.first * 2u);
                const auto to = static_cast<std::ptrdiff_t>((sprite.first + sprite.count) * 2u);
                s.vertices.insert(s.vertices.end(), s.spriteVertices.begin() + from, s.spriteVertices.begin() + to);
                s.texCoords.insert(s.texCoords.end(), s.spriteTexCoords.begin() + from, s.spriteTexCoords.begin() + to);
            }
            if(asLayers)
            {
                glAlphaFunc(GL_GREATER, std::max(first.minAlpha, MASK_BODY_MIN_ALPHA));
                glColor4f(static_cast<float>(first.layer) / 255.f, 0.f, 0.f, 1.f);
            } else
            {
                glAlphaFunc(GL_GREATER, first.minAlpha);
                glColor4f(highlight ? highlight->first : 1.f, 0.f, highlight ? highlight->second : 0.f, 1.f);
            }
            if(!s.vertices.empty())
            {
                glBindTexture(GL_TEXTURE_2D, first.texture);
                glVertexPointer(2, GL_FLOAT, 0, s.vertices.data());
                glTexCoordPointer(2, GL_FLOAT, 0, s.texCoords.data());
                glDrawArrays(GL_QUADS, 0, static_cast<GLsizei>(s.vertices.size() / 2u));
            }
            s.vertices.clear();
            s.texCoords.clear();
            begin = end;
        }
        glDisable(GL_ALPHA_TEST);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glColor4f(1.f, 1.f, 1.f, 1.f);
    }

    /// The frames of the blended sways into the cover bound now, each by its share in its crossfade, added up: the two
    /// of a tree cover like one sprite, and where only one of them has leaves the cover follows its share without a
    /// jump. (The brightest of both would hold the whole of a frame from the first trace of it on, so the edge of the
    /// crown would jump between its colours and the plan with every frame.)
    void drawFading(const Gl& g, State& s)
    {
        glBlendEquation(GL_FUNC_ADD);
        glBlendFunc(GL_ONE, GL_ONE);
        glUseProgram(g.fadeProgram.get());
        glEnableClientState(GL_COLOR_ARRAY);
        const auto toByte = [](const float value) { return static_cast<GLubyte>(std::lround(value * 255.f)); };
        for(size_t begin = 0; begin < s.sprites.size();)
        {
            const Sprite& first = s.sprites[begin];
            size_t end = begin;
            for(; end < s.sprites.size(); end++)
            {
                const Sprite& sprite = s.sprites[end];
                if(sprite.texture != first.texture || sprite.minAlpha != first.minAlpha)
                    break;
                if(!sprite.fadeShare)
                    continue;
                const bool keepsColour = !sprite.onlyCover && (sprite.isHighlighted || !farView::showsPlanLook());
                const float cover = keepsColour ? getFadeCover(*sprite.fadeShare) : 0.f;
                // (a highlighted tree is no object of the plan look, which would outline the soft edge of its crown)
                const float object = keepsColour && farView::showsPlanLook() ? 0.f : *sprite.fadeShare;
                const std::array<GLubyte, 4> color = {toByte(cover * sprite.highlightShare), 0,
                                                      toByte(cover * sprite.pulseLevel), toByte(object)};
                const auto from = static_cast<std::ptrdiff_t>(sprite.first * 2u);
                const auto to = static_cast<std::ptrdiff_t>((sprite.first + sprite.count) * 2u);
                s.vertices.insert(s.vertices.end(), s.spriteVertices.begin() + from, s.spriteVertices.begin() + to);
                s.texCoords.insert(s.texCoords.end(), s.spriteTexCoords.begin() + from, s.spriteTexCoords.begin() + to);
                for(size_t i = 0; i < sprite.count; i++)
                    s.colors.insert(s.colors.end(), color.begin(), color.end());
            }
            if(!s.vertices.empty())
            {
                glUniform1f(g.fadeMinAlpha, first.minAlpha);
                glBindTexture(GL_TEXTURE_2D, first.texture);
                glVertexPointer(2, GL_FLOAT, 0, s.vertices.data());
                glTexCoordPointer(2, GL_FLOAT, 0, s.texCoords.data());
                glColorPointer(4, GL_UNSIGNED_BYTE, 0, s.colors.data());
                glDrawArrays(GL_QUADS, 0, static_cast<GLsizei>(s.vertices.size() / 2u));
            }
            s.vertices.clear();
            s.texCoords.clear();
            s.colors.clear();
            begin = end;
        }
        glDisableClientState(GL_COLOR_ARRAY);
        glColor4f(1.f, 1.f, 1.f, 1.f);
        glUseProgram(0);
        glBlendEquation(GL_MAX);
    }

    /// Draws what covers the pixels and the glow into their targets in the matrices of the world
    void drawTargets(Gl& g, State& s, const Params& p, const bool colouring, const GLuint prevFbo)
    {
        glPushAttrib(GL_COLOR_BUFFER_BIT | GL_ENABLE_BIT | GL_SCISSOR_BIT | GL_TEXTURE_BIT | GL_CURRENT_BIT);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_ALPHA_TEST);
        glDisable(GL_CULL_FACE);
        glEnable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
        glBlendEquation(GL_MAX);
        glActiveTexture(GL_TEXTURE0);
        glClientActiveTexture(GL_TEXTURE0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glClearColor(0.f, 0.f, 0.f, 0.f);
        g.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, g.coverFbo.get());
        glClear(GL_COLOR_BUFFER_BIT);
        if(colouring)
        {
            // The roads and the objects that keep their colour into the colours of the cover, the opacity of all
            // objects into its alpha
            glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
            drawRoads(g, s);
            drawSprites(s, SpriteMode::Cover);
            if(s.coverObjects)
            {
                glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
                drawSprites(s, SpriteMode::Alpha);
            }
            glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, s.coverObjects ? GL_TRUE : GL_FALSE);
            drawFading(g, s);
            glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        }
        g.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, g.glowFbo.get());
        glClear(GL_COLOR_BUFFER_BIT);
        drawGlow(g, s, p.glow);
        g.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, prevFbo);
        glBlendEquation(GL_FUNC_ADD);
        glBindTexture(GL_TEXTURE_2D, 0);
        glPopAttrib();
    }

    /// Style of the map, share of the far view and place of the map on the screen for the colour pass
    struct Plan
    {
        Style style = Style::PalerWorld;
        float share = 0.f;
        bool isStrong = false;
        /// Pixel of the map at the pixel (0, 0) of the viewport and per pixel of it
        std::array<float, 2> origin = {0.f, 0.f};
        std::array<float, 2> scale = {1.f, 1.f};
    };

    /// The plan of this frame: its place from the matrices of the objects (orthographic, without rotation) in a
    /// viewport of width x height and the offset of the view (the objects are drawn mapOffset before the map)
    Plan getPlan(const frame::FrameContext& context, const DrawPoint& mapOffset, int width, int height)
    {
        Plan plan;
        plan.style = getStyle();
        plan.share = context.farViewShare();
        plan.isStrong = context.farViewStage() >= MAX_STAGE;
        std::array<GLfloat, 16> projection{}, modelview{};
        glGetFloatv(GL_PROJECTION_MATRIX, projection.data());
        glGetFloatv(GL_MODELVIEW_MATRIX, modelview.data());
        // Entry (row, column) of projection * modelview, both column major
        const auto entry = [&projection, &modelview](size_t row, size_t column) {
            float sum = 0.f;
            for(size_t k = 0; k < 4u; k++)
                sum += projection[(k * 4u) + row] * modelview[(column * 4u) + k];
            return sum;
        };
        const float scaleX = entry(0, 0), shiftX = entry(0, 3), scaleY = entry(1, 1), shiftY = entry(1, 3);
        if(scaleX == 0.f || scaleY == 0.f)
            return plan;
        // A pixel of the viewport is at (ndc + 1) / 2 * size, an object at ndc = scale * position + shift
        plan.scale = {2.f / (static_cast<float>(width) * scaleX), 2.f / (static_cast<float>(height) * scaleY)};
        plan.origin = {(-(1.f + shiftX) / scaleX) + static_cast<float>(mapOffset.x),
                       (-(1.f + shiftY) / scaleY) + static_cast<float>(mapOffset.y)};
        return plan;
    }

    void drawColour(Gl& g, const State& s, const Params& p, const Plan& plan, const Colours& playerColours,
                    unsigned width, unsigned height)
    {
        glPushAttrib(GL_COLOR_BUFFER_BIT | GL_ENABLE_BIT | GL_VIEWPORT_BIT);
        glViewport(0, 0, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, g.glow.get());
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, g.cover.get());
        glActiveTexture(GL_TEXTURE0);
        copyImage(g, width, height);
        glDisable(GL_ALPHA_TEST);
        glDisable(GL_BLEND);
        glUseProgram(g.program.get());
        glUniform2f(g.invSize, 1.f / static_cast<float>(width), 1.f / static_cast<float>(height));
        glUniform1f(g.colour, p.colour);
        glUniform1f(g.contrast, p.contrast);
        glUniform1f(g.colourKept, p.colourKept);
        glUniform1f(g.roadKept, p.roadKept);
        glUniform1f(g.pivot, CONTRAST_PIVOT);
        glUniform3fv(g.paper, 1, PAPER_TINT.data());
        glUniform3f(g.roadLight, ROAD_LIGHT_TINT[0] * p.roadGlow, ROAD_LIGHT_TINT[1] * p.roadGlow,
                    ROAD_LIGHT_TINT[2] * p.roadGlow);
        const std::vector<GLfloat> tints = getPlayerTints(playerColours);
        const auto numTints = static_cast<GLsizei>(tints.size() / 3u);
        if(numTints > 0)
            glUniform3fv(g.playerTints, numTints, tints.data());
        glUniform1i(g.numPlayerTints, numTints);
        glUniform2f(g.saturation, PLAYER_FROM_SATURATION, PLAYER_FULL_SATURATION);
        glUniform2f(g.hue, PLAYER_HUE_NEAR, PLAYER_HUE_FAR);
        glUniform1i(g.style, static_cast<GLint>(plan.style));
        glUniform1f(g.planShare, plan.share);
        glUniform1f(g.planStrong, plan.isStrong ? 1.f : 0.f);
        glUniform2fv(g.planOrigin, 1, plan.origin.data());
        glUniform2fv(g.planScale, 1, plan.scale.data());
        getPlanHooks().upload(g.program.get(), plan.style);
        // The screen in tiles, each with the spots of the overlay reaching into it (the shader holds only so many)
        const farView::overlay::Screen screen{plan.origin, plan.scale, width, height, s.mapOffset};
        for(const farView::overlay::Tile& tile : farView::overlay::getTiles(farView::overlay::getSpots(), screen))
        {
            farView::overlay::upload(g.program.get(), screen, tile);
            const auto toNdc = [](unsigned pixel, unsigned size) {
                return (2.f * static_cast<float>(pixel) / static_cast<float>(size)) - 1.f;
            };
            const float left = toNdc(tile.x0, width), right = toNdc(tile.x1, width);
            const float bottom = toNdc(tile.y0, height), top = toNdc(tile.y1, height);
            glBegin(GL_QUADS);
            glVertex2f(left, bottom);
            glVertex2f(right, bottom);
            glVertex2f(right, top);
            glVertex2f(left, top);
            glEnd();
        }
        glUseProgram(0);
        getPlanHooks().unbind();
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, 0);
        glPopAttrib();
    }

    void clearFrame(State& s)
    {
        s.sprites.clear();
        s.spriteVertices.clear();
        s.spriteTexCoords.clear();
        s.roads.clear();
        s.roadsCollected = false;
    }
} // namespace

void drawObjectLayers()
{
    State& s = state();
    if(!s.spritesCollected || s.sprites.empty())
        return;
    glPushAttrib(GL_COLOR_BUFFER_BIT | GL_ENABLE_BIT | GL_SCISSOR_BIT | GL_TEXTURE_BIT | GL_CURRENT_BIT);
    glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glEnable(GL_TEXTURE_2D);
    glColorMask(GL_TRUE, GL_FALSE, GL_FALSE, GL_FALSE);
    glActiveTexture(GL_TEXTURE0);
    glClientActiveTexture(GL_TEXTURE0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    drawSprites(s, SpriteMode::Layers);
    glBindTexture(GL_TEXTURE_2D, 0);
    glPopClientAttrib();
    glPopAttrib();
    // The texture cache of the video driver: texture 0 is bound
    VIDEODRIVER.bindTexture(0);
}

void apply(const frame::FrameContext& context)
{
    // (the mask pass of the look draws the world again: what the image collected stays for the look after it)
    if(context.isMaskPass())
        return;
    State& s = state();
    if(!isGlowing(context))
    {
        clearFrame(s);
        return;
    }
    GLint viewport[4];
    glGetIntegerv(GL_VIEWPORT, viewport);
    Gl& g = gl();
    if(viewport[0] != 0 || viewport[1] != 0 || viewport[2] <= 0 || viewport[3] <= 0 || !ensureGl(g))
    {
        clearFrame(s);
        return;
    }
    GLint prevFbo = 0;
    glGetIntegerv(glFramebuffer::FRAMEBUFFER_BINDING, &prevFbo);
    if(!ensureTargets(g, viewport[2], viewport[3], static_cast<GLuint>(prevFbo)))
    {
        clearFrame(s);
        return;
    }
    const auto width = static_cast<unsigned>(viewport[2]), height = static_cast<unsigned>(viewport[3]);
    Params p = getParams(context.farViewStage(), s.roadStage, context.farViewShare(), context.farViewGlowShare());
    p.roadGlow *= s.roadLightScale;
    // Only the transport view of the far view shows the light of the roads
    if(!farView::showsRoadLight())
        p.roadGlow = 0.f;
    const Plan plan = getPlan(context, s.mapOffset, viewport[2], viewport[3]);
    drawTargets(g, s, p, isColouring(context), static_cast<GLuint>(prevFbo));
    drawColour(g, s, p, plan, getLightColours(s.lights), width, height);
    clearFrame(s);
    // The texture cache of the video driver: texture 0 is bound
    VIDEODRIVER.bindTexture(0);
}

} // namespace graphicsMod::mapLook
