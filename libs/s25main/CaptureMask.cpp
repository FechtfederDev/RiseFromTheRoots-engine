// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CaptureMask.h"
#include "FoWObject.h"
#include "WineLoader.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/GBuffer.h"
#include "graphicsMod/MaskBatch.h"
#include "graphicsMod/MaskProgram.h"
#include "graphicsMod/ObjectList.h"
#include "graphicsMod/WallLight.h"
#include "graphicsMod/core/FrameProfile.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/StreamArrays.h"
#include "nodeObjs/noStaticObject.h"
#include "gameTypes/GO_Type.h"
#include "gameData/TerrainDesc.h"
#include "s25util/Log.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <utility>

namespace captureMask {
namespace {
    bool active = false;
    Layer curLayer = Layer::Other;
    std::vector<unsigned> colors;

    /// Alpha of the shadow pixels of a glSmartBitmap is 0x40, the body is opaque
    constexpr GLfloat BODY_MIN_ALPHA = 0.5f;

    using Color = std::array<GLfloat, 4>;
    using Mask = std::array<GLboolean, 4>;
    constexpr Mask ALL_CHANNELS = {GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE};

    /// Fixed function state of a draw of the mask pass: constant color of the texture environment, write mask, alpha
    /// test, blending
    struct Fixed
    {
        Color color{};
        Mask mask = ALL_CHANNELS;
        GLenum alphaFunc = GL_GREATER;
        GLfloat alphaRef = 0.f;
        bool blend = true;
    };

    /// GL state of the mask pass. A sprite takes two or three draws with different values, a few thousand sprites per
    /// frame at small zoom: only what changes is set (each GL call costs the driver thread time, even if it changes
    /// nothing, and a change of the program costs the most). With GLSL all sprites are drawn with the program of the
    /// mask pass (graphicsMod::maskProgram), which stays bound from sprite to sprite. The fixed function state the
    /// draws would have set without it is kept in `wanted` and set for the draws with the fixed function (surfaces,
    /// no GLSL) and before other code draws in the mask pass (restoreState). Code that changes any of the state
    /// between two draws of the mask pass calls forgetState().
    struct Cache
    {
        /// Values in GL, each valid only if known
        Fixed gl;
        bool color = false, mask = false, alpha = false, blend = false;
        /// Texture environment: combine, constant RGB, texture alpha, scale 1
        bool combiner = false;
        /// Bound program (0: fixed function), blend equation MAX instead of ADD (only matters while blending), map on
        /// texture unit 1 (the light of graphicsMod::wallLight). Code outside of the mask pass leaves 0, ADD and 0.
        GLuint program = 0;
        bool equationMax = false;
        GLuint light = 0;
    };
    Cache cache;
    /// The fixed function state as the draws so far left it, and whether one of them set the texture environment
    Fixed wanted;
    bool wantedCombiner = false;

    constexpr Mask SHADOW_MASK = {GL_FALSE, GL_FALSE, GL_TRUE, GL_FALSE};
    constexpr Mask PLAYER_MASK = {GL_FALSE, GL_TRUE, GL_FALSE, GL_FALSE};

    /// Batch of the objects drawn from the object list (beginBatch, graphicsMod::maskBatch)
    struct Batching
    {
        /// GL functions tried and missing; vertex buffer of this context
        bool tried = false;
        bool failed = false;
        graphicsMod::gl::Buffer vertexBuffer;
        /// Between beginBatch and endBatch
        bool active = false;
        graphicsMod::maskBatch::Batch batch;
        /// Sprite of the object list drawn now (ListedSprite): its texture and arrays
        unsigned texture = 0;
        const GLfloat* vertices = nullptr;
        const GLfloat* texCoords = nullptr;
    };

    void releaseBatching(bool /*contextCurrent*/);

    Batching& batching()
    {
        static Batching b;
        static const bool registered = (graphicsMod::glContext::addReleaser(releaseBatching), true);
        (void)registered;
        return b;
    }

    void releaseBatching(bool /*contextCurrent*/)
    {
        Batching& b = batching();
        b.tried = b.failed = false;
        b.vertexBuffer.reset();
        b.active = false;
        b.batch.clear();
    }

    void drawBatch();

    void applyColor(const Color& c)
    {
        if(cache.color && cache.gl.color == c)
            return;
        glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, c.data());
        cache.gl.color = c;
        cache.color = true;
    }

    void applyMask(const Mask& m)
    {
        if(cache.mask && cache.gl.mask == m)
            return;
        glColorMask(m[0], m[1], m[2], m[3]);
        cache.gl.mask = m;
        cache.mask = true;
    }

    void applyAlpha(GLenum func, GLfloat ref)
    {
        if(cache.alpha && cache.gl.alphaFunc == func && cache.gl.alphaRef == ref)
            return;
        glAlphaFunc(func, ref);
        cache.gl.alphaFunc = func;
        cache.gl.alphaRef = ref;
        cache.alpha = true;
    }

    void applyBlend(bool on)
    {
        if(cache.blend && cache.gl.blend == on)
            return;
        if(on)
            glEnable(GL_BLEND);
        else
            glDisable(GL_BLEND);
        cache.gl.blend = on;
        cache.blend = true;
    }

    void applyCombiner()
    {
        if(cache.combiner)
            return;
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
        glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_REPLACE);
        glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_CONSTANT);
        glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_REPLACE);
        glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, GL_TEXTURE);
        glTexEnvf(GL_TEXTURE_ENV, GL_RGB_SCALE, 1.f);
        cache.combiner = true;
    }

    void useProgram(GLuint program)
    {
        if(cache.program == program)
            return;
        glUseProgram(program);
        cache.program = program;
    }

    void applyEquation(bool max)
    {
        if(cache.equationMax == max)
            return;
        glBlendEquation(max ? GL_MAX : GL_FUNC_ADD);
        cache.equationMax = max;
    }

    void bindLight(GLuint texture)
    {
        if(cache.light == texture)
            return;
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, texture);
        glActiveTexture(GL_TEXTURE0);
        cache.light = texture;
    }

    /// Program, blend equation and texture unit 1 as code outside of the mask pass expects them
    void releaseProgram()
    {
        useProgram(0);
        applyEquation(false);
        bindLight(0);
    }

    /// Blend factors of dual source blending (GL 3.3, not in the GL 2.0 header of glad)
    constexpr GLenum SRC1_COLOR = 0x88F9;
    constexpr GLenum ONE_MINUS_SRC1_COLOR = 0x88FA;

    /// With one blend state for all runs (maskProgram::Variant::Batch): run b draws with the state that run a set
    bool drawsWithStateOf(const graphicsMod::maskBatch::Key& a, const graphicsMod::maskBatch::Key& b)
    {
        using graphicsMod::maskBatch::Kind;
        return (a.kind == Kind::Shadow) == (b.kind == Kind::Shadow) && a.texture == b.texture && a.light == b.light
               && a.lit == b.lit && (!a.lit || a.uniforms == b.uniforms); //-V550
    }

    /// Draws the batch: run by run, each with one call (graphicsMod::maskBatch). With dual source blending all runs
    /// write through one write mask and blend function, the program writes the mask of each draw as blend factor:
    /// only the shadow marks change the blend equation (MAX), and runs of the same texture and map share a call.
    void drawBatch()
    {
        Batching& b = batching();
        if(b.batch.empty())
            return;
        const graphicsMod::frameProfile::MaskScope profile(graphicsMod::frameProfile::MaskSprites);
        const std::vector<graphicsMod::maskBatch::Run>& runs = b.batch.getRuns();
        const std::vector<GLfloat>& vertices = b.batch.getVertices();
        glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
        if(!b.vertexBuffer.isValid())
            b.vertexBuffer.create();
        glBindBuffer(GL_ARRAY_BUFFER, b.vertexBuffer.get());
        graphicsMod::streamArrays::bufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(GLfloat), vertices.data(),
                                              GL_STREAM_DRAW);
        constexpr GLsizei stride = graphicsMod::maskBatch::FLOATS_PER_VERTEX * sizeof(GLfloat);
        const auto at = [](unsigned floats) {
            return reinterpret_cast<const void*>(static_cast<uintptr_t>(floats * sizeof(GLfloat))); // NOLINT
        };
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glDisableClientState(GL_COLOR_ARRAY);
        glVertexPointer(2, GL_FLOAT, stride, at(0));
        glTexCoordPointer(2, GL_FLOAT, stride, at(2));
        glEnableVertexAttribArray(graphicsMod::maskProgram::DRAW_ATTRIBUTE);
        using graphicsMod::maskProgram::Variant;
        const GLuint oneBlendProgram = graphicsMod::maskProgram::get(Variant::Batch);
        const Variant variant = oneBlendProgram ? Variant::Batch : Variant::Single;
        // (with one blend state the write bits are the fourth value)
        glVertexAttribPointer(graphicsMod::maskProgram::DRAW_ATTRIBUTE, oneBlendProgram ? 4 : 3, GL_FLOAT, GL_FALSE,
                              stride, at(graphicsMod::maskBatch::DRAW_OFFSET));
        glEnableVertexAttribArray(graphicsMod::maskProgram::LIGHT_ATTRIBUTE);
        glVertexAttribPointer(graphicsMod::maskProgram::LIGHT_ATTRIBUTE, 3, GL_FLOAT, GL_FALSE, stride,
                              at(graphicsMod::maskBatch::LIGHT_OFFSET));
        useProgram(oneBlendProgram ? oneBlendProgram : graphicsMod::maskProgram::get());
        applyAlpha(GL_ALWAYS, 0.f);
        if(oneBlendProgram)
        {
            applyMask(ALL_CHANNELS);
            applyBlend(true);
            glBlendFunc(SRC1_COLOR, ONE_MINUS_SRC1_COLOR);
        }
        const std::vector<GLint>& firsts = b.batch.getFirsts();
        const std::vector<GLsizei>& counts = b.batch.getCounts();
        for(size_t i = 0; i < runs.size();)
        {
            const graphicsMod::maskBatch::Key& key = runs[i].key;
            // As drawProgram: shadow marks with blend MAX (a flat mark of full strength is the same then)
            const bool shadow = key.kind == graphicsMod::maskBatch::Kind::Shadow;
            if(oneBlendProgram)
                applyEquation(shadow);
            else
            {
                applyMask(key.mask);
                applyBlend(shadow);
                if(shadow)
                    applyEquation(true);
            }
            VIDEODRIVER.bindTexture(key.texture);
            if(key.light)
                bindLight(key.light);
            if(key.lit)
                graphicsMod::maskProgram::setUniforms(graphicsMod::maskBatch::uniformsOf(key), variant);
            size_t end = i + 1;
            while(oneBlendProgram && end < runs.size() && drawsWithStateOf(key, runs[end].key))
                end++;
            // A call of several draws, each the draw it was (llvmpipe rasterizes a draw of several quads other than
            // the same quads drawn one by one, see gbuffer::flushBodies). The draws of the runs follow each other.
            const size_t begin = runs[i].begin;
            const size_t numDraws = runs[end - 1].begin + runs[end - 1].size - begin;
            if(numDraws == 1)
                glDrawArrays(GL_QUADS, firsts[begin], counts[begin]);
            else
                multiDrawArrays(GL_QUADS, &firsts[begin], &counts[begin], static_cast<GLsizei>(numDraws));
            i = end;
        }
        if(oneBlendProgram)
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDisableVertexAttribArray(graphicsMod::maskProgram::DRAW_ATTRIBUTE);
        glDisableVertexAttribArray(graphicsMod::maskProgram::LIGHT_ATTRIBUTE);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glPopClientAttrib();
        // (GL leaves the values of attributes drawn from arrays undefined)
        graphicsMod::maskProgram::forgetAttributes();
        b.batch.clear();
    }

    /// Collects a draw of the sprite drawn now into the batch: false if it cannot be batched (then it is drawn at
    /// once). The kind follows from the write mask: blue only is a shadow mark (with blend MAX, or a flat mark of full
    /// strength, the same then), green only a player color, red and more a body.
    bool collect(GLenum mode, GLint first, GLsizei count, const graphicsMod::maskProgram::Values& values,
                 const Mask& writeMask, bool blendMax, GLuint light)
    {
        Batching& b = batching();
        if(!b.active || !b.vertices || mode != GL_QUADS || count <= 0)
            return false;
        using graphicsMod::maskBatch::Kind;
        Kind kind;
        if(writeMask == SHADOW_MASK)
        {
            const bool full = values.mode == graphicsMod::maskProgram::Mode::Flat && values.color[2] == 1.f; //-V550
            if(!blendMax && !full)
                return false;
            kind = Kind::Shadow;
        } else if(writeMask == PLAYER_MASK && !blendMax)
            kind = Kind::Player;
        else if(writeMask[0] && !blendMax)
            kind = Kind::Body;
        else
            return false;
        b.batch.add(graphicsMod::maskBatch::makeKey(kind, b.texture, light, writeMask, values), values, b.vertices,
                    b.texCoords, first, count);
        return true;
    }

    /// Output = constant color, alpha = texture alpha where the texture alpha is above minAlpha; only the channels in
    /// `mask` are written. Sets what the draw wants, the draw function sets it in GL.
    void want(std::array<uint8_t, 3> rgb, std::array<GLboolean, 3> mask, GLfloat minAlpha)
    {
        wanted.color = {rgb[0] / 255.f, rgb[1] / 255.f, rgb[2] / 255.f, 1.f};
        wanted.mask = {mask[0], mask[1], mask[2], GL_FALSE};
        wanted.alphaFunc = GL_GREATER;
        wanted.alphaRef = minAlpha;
        wanted.blend = false;
        wantedCombiner = true;
    }

    /// Sets the fixed function and the wanted state (writeMask: instead of the wanted one)
    void applyFixed(const Mask& writeMask)
    {
        useProgram(0);
        applyCombiner();
        applyColor(wanted.color);
        applyMask(writeMask);
        applyAlpha(wanted.alphaFunc, wanted.alphaRef);
        applyBlend(wanted.blend);
    }

    /// Draws with the fixed function and the wanted state (writeMask: instead of the wanted one)
    void drawFixed(GLenum mode, GLint first, GLsizei count, const Mask& writeMask)
    {
        // Margin pass of the G-buffer: the mask is not drawn there (only the bodies are recorded)
        if(graphicsMod::gbuffer::isMarginPass())
            return;
        drawBatch();
        applyFixed(writeMask);
        glDrawArrays(mode, first, count);
    }

    /// Draws with the program of the mask pass (the program tests the alpha itself)
    void drawProgram(GLenum mode, GLint first, GLsizei count, GLuint program,
                     const graphicsMod::maskProgram::Values& values, const Mask& writeMask, bool blendMax, GLuint light)
    {
        if(graphicsMod::gbuffer::isMarginPass())
            return;
        if(collect(mode, first, count, values, writeMask, blendMax, light))
            return;
        // Drawn now: after what the batch collected so far
        drawBatch();
        const Batching& b = batching();
        if(b.active && b.vertices)
        {
            // (a sprite of the batch does not set its arrays and texture)
            glVertexPointer(2, GL_FLOAT, 0, b.vertices);
            glTexCoordPointer(2, GL_FLOAT, 0, b.texCoords);
            VIDEODRIVER.bindTexture(b.texture);
        }
        useProgram(program);
        graphicsMod::maskProgram::setUniforms(values);
        graphicsMod::maskProgram::setAttributes(values);
        applyMask(writeMask);
        applyAlpha(GL_ALWAYS, 0.f);
        applyBlend(blendMax);
        if(blendMax)
            applyEquation(true);
        if(light)
            bindLight(light);
        glDrawArrays(mode, first, count);
    }

    /// The wanted fixed function draw, with the program of the mask pass if there is one
    void drawFlat(GLenum mode, GLint first, GLsizei count, const Mask& writeMask)
    {
        const GLuint program = graphicsMod::maskProgram::get();
        if(!program)
        {
            drawFixed(mode, first, count, writeMask);
            return;
        }
        graphicsMod::maskProgram::Values values;
        values.mode = graphicsMod::maskProgram::Mode::Flat;
        values.color = {wanted.color[0], wanted.color[1], wanted.color[2]};
        values.minAlpha = wanted.alphaRef;
        drawProgram(mode, first, count, program, values, writeMask, wanted.blend, 0);
    }

    uint8_t layerValue() { return static_cast<uint8_t>(curLayer); }

    uint8_t playerValue(unsigned color)
    {
        const auto it = std::find(colors.begin(), colors.end(), color);
        return it == colors.end() ? UNKNOWN_PLAYER : static_cast<uint8_t>(it - colors.begin() + 1);
    }

    /// Soft shadow of an HD texture with the given strength: only black pixels are shadow, blue = alpha * strength,
    /// strength 255 / 0x40 for sprites (0x40 = 255 as for the originals), 1 for shadows drawn on their own (alpha is
    /// the strength there). Soft edges of the body are colored and stay unmarked. Overlapping shadows keep the
    /// strongest. False without GLSL.
    bool drawSoftShadow(GLenum mode, GLint first, GLsizei count, GLfloat strength)
    {
        const GLuint program = graphicsMod::maskProgram::get();
        if(!program)
            return false;
        const graphicsMod::frameProfile::MaskScope profile(graphicsMod::frameProfile::MaskSoftShadow);
        want({0, 0, 255}, {GL_FALSE, GL_FALSE, GL_TRUE}, 0.f);
        wanted.blend = true;
        graphicsMod::maskProgram::Values values;
        values.mode = graphicsMod::maskProgram::Mode::SoftShadow;
        values.strength = strength;
        drawProgram(mode, first, count, program, values, wanted.mask, true, 0);
        return true;
    }

    /// G-buffer: the body of an object at a node a second time, only into the G-buffer (height and id), without
    /// blending (hard edges at the alpha test of the mask)
    void drawGBufferBody(GLenum mode, GLint first, GLsizei count, const graphicsMod::maskProgram::Values& values,
                         GLuint light)
    {
        // Kept and drawn after the objects (graphicsMod::gbuffer::flushBodies)
        if(mode == GL_QUADS)
            graphicsMod::gbuffer::recordBody(values, light, first, count);
    }

    /// The opaque body: layer in red, green and blue cleared. With the wall light of the world look also its light in
    /// alpha (same pixels), sprites without a map write the alpha of their texture there (no light).
    void drawOpaque(GLenum mode, GLint first, GLsizei count)
    {
        const bool wallLight = graphicsMod::wallLight::isRecording();
        const GLuint program = graphicsMod::maskProgram::get();
        const bool gbuffer = program && graphicsMod::gbuffer::hasBody();
        if(wallLight)
        {
            const graphicsMod::frameProfile::MaskScope profile(graphicsMod::frameProfile::MaskLight);
            graphicsMod::maskProgram::Values values;
            GLuint light = 0;
            if(graphicsMod::wallLight::getMaskBody(layerValue(), BODY_MIN_ALPHA, values, light))
            {
                // Recording needs the program. As the fixed function left it: no blending, no alpha test (the alpha is
                // the light), alpha not written
                wanted.blend = false;
                wanted.alphaFunc = GL_ALWAYS;
                wanted.alphaRef = 0.f;
                wanted.mask = {GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE};
                drawProgram(mode, first, count, program, values, ALL_CHANNELS, false, light);
                if(gbuffer)
                    drawGBufferBody(mode, first, count, values, light);
                return;
            }
        }
        want({layerValue(), 0, 0}, {GL_TRUE, GL_TRUE, GL_TRUE}, BODY_MIN_ALPHA);
        drawFlat(mode, first, count, wallLight ? ALL_CHANNELS : wanted.mask);
        if(gbuffer)
        {
            graphicsMod::maskProgram::Values values;
            values.mode = graphicsMod::maskProgram::Mode::Flat;
            values.color = {wanted.color[0], wanted.color[1], wanted.color[2]};
            values.minAlpha = wanted.alphaRef;
            drawGBufferBody(mode, first, count, values, 0);
        }
    }

    void drawBody(GLenum mode, GLint first, GLsizei count, bool softEdges)
    {
        if(softEdges)
        {
            if(drawSoftShadow(mode, first, count, 255.f / 64.f))
            {
                drawOpaque(mode, first, count);
                return;
            }
        }
        // Semi-transparent pixels are the shadow: mark all, then the opaque body overwrites its pixels
        want({0, 0, 255}, {GL_FALSE, GL_FALSE, GL_TRUE}, 0.f);
        drawFlat(mode, first, count, wanted.mask);
        drawOpaque(mode, first, count);
    }
} // namespace

bool isActive()
{
    return active;
}

void forgetState()
{
    // (what the batch collected comes before what other code draws)
    drawBatch();
    // Program, blend equation and unit 1 back to what other code expects, all else unknown
    releaseProgram();
    cache = Cache();
    graphicsMod::maskProgram::forgetAttributes();
}

void restoreState()
{
    if(!active)
    {
        if(graphicsMod::objectList::isRecording())
            graphicsMod::objectList::addOtherDraw();
        return;
    }
    drawBatch();
    releaseProgram();
    if(wantedCombiner)
    {
        applyCombiner();
        applyColor(wanted.color);
    }
    applyMask(wanted.mask);
    applyAlpha(wanted.alphaFunc, wanted.alphaRef);
    applyBlend(wanted.blend);
}

void begin(std::vector<unsigned> playerColors)
{
    forgetState();
    // As end() leaves it
    wanted = Fixed();
    wantedCombiner = false;
    active = true;
    curLayer = Layer::Other;
    colors = std::move(playerColors);
}

void end()
{
    forgetState();
    batching().active = false;
    active = false;
    // Defaults as set by VideoDriverWrapper::Initialize and expected by TerrainRenderer (GL_COMBINE)
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_MODULATE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_TEXTURE);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_MODULATE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, GL_TEXTURE);
    glTexEnvf(GL_TEXTURE_ENV, GL_RGB_SCALE, 1.f);
    const std::array<GLfloat, 4> black = {0.f, 0.f, 0.f, 0.f};
    glTexEnvfv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_COLOR, black.data());
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glAlphaFunc(GL_GREATER, 0.f);
    glEnable(GL_BLEND);
}

bool beginBatch()
{
    Batching& b = batching();
    b.active = false;
    if(!active || b.failed || graphicsMod::gbuffer::isMarginPass() || !graphicsMod::maskProgram::get())
        return false;
    if(!b.tried)
    {
        b.tried = true;
        if(!glGenBuffers || !glBufferData || !glMultiDrawArrays || !glVertexAttribPointer || !glEnableVertexAttribArray
           || !glDisableVertexAttribArray)
        {
            b.failed = true;
            LOG.write("Mask pass: no batches (OpenGL functions missing), the objects are masked one by one\n");
            return false;
        }
    }
    b.active = true;
    return true;
}

void endBatch()
{
    Batching& b = batching();
    if(!b.active)
        return;
    drawBatch();
    b.active = false;
}

void flushBatch()
{
    drawBatch();
}

ListedSprite::ListedSprite(const unsigned texture, const float* vertices, const float* texCoords)
    : batched_(batching().active)
{
    if(!batched_)
        return;
    Batching& b = batching();
    b.texture = texture;
    b.vertices = vertices;
    b.texCoords = texCoords;
}

ListedSprite::~ListedSprite()
{
    if(!batched_)
        return;
    Batching& b = batching();
    b.texture = 0;
    b.vertices = b.texCoords = nullptr;
}

Layer layerOf(GO_Type got)
{
    switch(got)
    {
        case GO_Type::NobHq:
        case GO_Type::NobMilitary:
        case GO_Type::NobStorehouse:
        case GO_Type::NobUsual:
        case GO_Type::NobShipyard:
        case GO_Type::NobHarborbuilding:
        case GO_Type::NobTemple:
        case GO_Type::Buildingsite:
        case GO_Type::Shipbuildingsite:
        case GO_Type::Extension: return Layer::Building;
        case GO_Type::Flag: return Layer::Flag;
        case GO_Type::Tree: return Layer::Tree;
        case GO_Type::Grainfield:
        case GO_Type::Grapefield: return Layer::Field;
        case GO_Type::Granite:
        case GO_Type::Envobject:
        case GO_Type::Staticobject:
        case GO_Type::Disappearingmapenvobject: return Layer::Nature;
        case GO_Type::Animal:
        case GO_Type::Ship:
        case GO_Type::Fighting: return Layer::Figure;
        case GO_Type::Nothing:
        case GO_Type::Fire:
        case GO_Type::Sign:
        case GO_Type::Skeleton:
        case GO_Type::Roadsegment:
        case GO_Type::Ware:
        case GO_Type::Catapultstone:
        case GO_Type::Burnedwarehouse:
        case GO_Type::Charburnerpile:
        case GO_Type::Economymodehandler: return Layer::Other;
        default: return Layer::Figure; // all Nof* types
    }
}

Layer layerOf(const noBase& obj)
{
    if(obj.getGOT() == GO_Type::Envobject)
    {
        // Harvested fields: map_0_z 532 + type * 5 + 4 (noGrainfield::getHarvestMapLstID), wine bobs of
        // noGrapefield::getHarvestID
        const auto& env = static_cast<const noStaticObject&>(obj);
        const unsigned id = env.getItemID();
        if(env.getItemFile() == 0xFFFF && (id == 536 || id == 541))
            return Layer::Field;
        if(env.getItemFile() == 7
           && (id == wineaddon::bobIndex[wineaddon::BobTypes::WINEGROWER_GRAPEFIELDS_ONE] + 4
               || id == wineaddon::bobIndex[wineaddon::BobTypes::WINEGROWER_GRAPEFIELDS_TWO] + 4))
            return Layer::Field;
    }
    return layerOf(obj.getGOT());
}

Layer layerOf(FoW_Type type)
{
    switch(type)
    {
        case FoW_Type::Building:
        case FoW_Type::Buildingsite: return Layer::Building;
        case FoW_Type::Flag: return Layer::Flag;
        case FoW_Type::Tree: return Layer::Tree;
        case FoW_Type::Granite: return Layer::Nature;
        default: return Layer::Other;
    }
}

Layer layerOf(TerrainKind kind)
{
    switch(kind)
    {
        case TerrainKind::Water: return Layer::Water;
        case TerrainKind::Lava: return Layer::Lava;
        default: return Layer::Terrain;
    }
}

Layer getLayer()
{
    return curLayer;
}

ScopedLayer::ScopedLayer(Layer layer) : prev_(curLayer)
{
    curLayer = layer;
}

ScopedLayer::~ScopedLayer()
{
    curLayer = prev_;
}

void drawSurface(GLenum mode, GLint first, GLsizei count)
{
    if(!active)
    {
        glDrawArrays(mode, first, count);
        return;
    }
    // The terrain renderer and its hooks change the texture environment and blending around their draws
    forgetState();
    want({layerValue(), 0, 0}, {GL_TRUE, GL_TRUE, GL_TRUE}, BODY_MIN_ALPHA);
    drawFixed(mode, first, count, wanted.mask);
    forgetState();
}

void multiDrawArrays(GLenum mode, const GLint* firsts, const GLsizei* counts, GLsizei drawCount)
{
    for(GLsizei i = 0; i < drawCount; i += MAX_MULTI_DRAWS)
        glMultiDrawArrays(mode, firsts + i, counts + i, std::min(MAX_MULTI_DRAWS, drawCount - i));
}

void SurfaceBatch::add(GLint first, GLsizei count)
{
    if(!active)
    {
        glDrawArrays(mode_, first, count);
        return;
    }
    // (a run continuing the last one draws the same triangles in the same order)
    if(!counts_.empty() && firsts_.back() + counts_.back() == first)
        counts_.back() += count;
    else
    {
        firsts_.push_back(first);
        counts_.push_back(count);
    }
}

void SurfaceBatch::flush()
{
    if(counts_.empty())
        return;
    // As drawSurface for each run: the state is the same for all of them
    forgetState();
    want({layerValue(), 0, 0}, {GL_TRUE, GL_TRUE, GL_TRUE}, BODY_MIN_ALPHA);
    applyFixed(wanted.mask);
    if(counts_.size() > 1 && glMultiDrawArrays)
        multiDrawArrays(mode_, firsts_.data(), counts_.data(), static_cast<GLsizei>(counts_.size()));
    else
    {
        for(size_t i = 0; i < counts_.size(); i++)
            glDrawArrays(mode_, firsts_[i], counts_[i]);
    }
    forgetState();
    firsts_.clear();
    counts_.clear();
}

void drawSprite(GLsizei numQuads, unsigned playerColor, bool softEdges)
{
    if(!active)
    {
        glDrawArrays(GL_QUADS, 0, numQuads);
        return;
    }
    const graphicsMod::frameProfile::MaskScope profile(graphicsMod::frameProfile::MaskSprites);
    drawBody(GL_QUADS, 0, 4, softEdges);
    if(numQuads > 4)
    {
        want({0, playerValue(playerColor), 0}, {GL_FALSE, GL_TRUE, GL_FALSE}, BODY_MIN_ALPHA);
        drawFlat(GL_QUADS, 4, numQuads - 4, wanted.mask);
    }
}

void drawShadow(GLenum mode, GLint first, GLsizei count, bool softEdges)
{
    if(!active)
    {
        glDrawArrays(mode, first, count);
        return;
    }
    const graphicsMod::frameProfile::MaskScope profile(graphicsMod::frameProfile::MaskSprites);
    if(softEdges && drawSoftShadow(mode, first, count, 1.f))
        return;
    want({0, 0, 255}, {GL_FALSE, GL_FALSE, GL_TRUE}, 0.f);
    drawFlat(mode, first, count, wanted.mask);
}

} // namespace captureMask
