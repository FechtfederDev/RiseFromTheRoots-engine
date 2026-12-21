// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/GBuffer.h"
#include "CaptureMask.h"
#include "MaskProgram.h"
#include "drivers/VideoDriverWrapper.h"
#include "figures/noFigure.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/FrameProfile.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlFramebuffer.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/core/StreamArrays.h"
#include "graphicsMod/frame/FrameContext.h"
#include "world/GameWorldBase.h"
#include "nodeObjs/noMovable.h"
#include "gameData/MapConsts.h"
#include "s25util/Log.h"
#include <glad/glad.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>
#include <unordered_map>

namespace graphicsMod::gbuffer {
namespace {
    // Height of the terrain into the G-buffer (the only draw buffer then): the absolute height per vertex
    const graphicsMod::glsl::Source HEIGHT_VERTEX_SHADER("frame/GBuffer.height.vert.glsl");
    const graphicsMod::glsl::Source HEIGHT_FRAGMENT_SHADER("frame/GBuffer.height.frag.glsl");
    // Bodies of the objects into the G-buffer (the only draw buffer then), all bodies with the same texture, height map
    // and alpha test in one draw. Per vertex: ground height of the node, y of the foot, id, and the depth that keeps
    // the order of the recording (the bodies of a draw are not in that order). The arithmetic of the height and the
    // alpha test is that of the program of the mask pass (maskProgram, gbufferOut), bit for bit.
    const graphicsMod::glsl::Source BODY_VERTEX_SHADER("frame/GBuffer.body.vert.glsl");
    const graphicsMod::glsl::Source BODY_FRAGMENT_SHADER("frame/GBuffer.body.frag.glsl");
    /// Generic attribute of the bodies (not aliased with the conventional ones on any driver)
    constexpr GLuint BODY_ATTRIBUTE = 6;
    /// Texture units of the height map and of the ground mask of the bodies
    constexpr GLint HEIGHT_UNIT = 2;
    constexpr GLint GROUND_UNIT = 3;
    constexpr GLenum DEPTH_ATTACHMENT = 0x8D00;
    constexpr GLenum DEPTH_COMPONENT24 = 0x81A6;
    constexpr GLenum RG = 0x8227;
    constexpr GLenum RG16 = 0x822C;
    /// Depth of the n-th body of a frame (window depth n / 2^20, exact in float and in 24 bits); bodies beyond keep the
    /// last depth (and lose against earlier ones where they overlap)
    constexpr unsigned MAX_BODIES = (1u << 20) - 1u;
    constexpr unsigned FLOATS_PER_VERTEX = 8;

    struct Gl
    {
        bool tried = false;
        glFramebuffer::Functions fb;
        /// The G-buffer with the margin (attachment 0), at least the visible size plus the margin (kept while it is
        /// large enough, the margin changes with the zoom). The visible area is its bottom right part.
        gl::Framebuffer stripFbo;
        gl::Texture marginTarget;
        int marginWidth = 0, marginHeight = 0;
        /// GL_RG16 (GL 3 or ARB_texture_rg), else GL_RGBA16 with blue and alpha unused
        bool rg = false;
        /// Depth of the G-buffer: keeps the order of the bodies, which are drawn grouped (flushBodies)
        gl::Renderbuffer depthBuffer;
        gl::Program heightProgram;
        gl::Program bodyProgram;
        GLint uQuantized = -1, uMinAlpha = -1, uHasHeight = -1, uHasGround = -1, uScale = -1;
        /// Vertex buffer of the recorded bodies (flushBodies)
        gl::Buffer bodyBuffer;
    };

    /// What the bodies of one draw share: texture, height map and ground mask with their scale, alpha test
    struct GroupKey
    {
        unsigned texture = 0;
        unsigned heightTexture = 0;
        unsigned groundTexture = 0;
        float scaleX = 1.f, scaleY = 1.f;
        float minAlpha = 0.f;
        bool quantized = false;

        bool operator==(const GroupKey& o) const
        {
            return texture == o.texture && heightTexture == o.heightTexture && groundTexture == o.groundTexture
                   && scaleX == o.scaleX && scaleY == o.scaleY && minAlpha == o.minAlpha //-V550
                   && quantized == o.quantized;
        }
    };

    struct GroupKeyHash
    {
        size_t operator()(const GroupKey& k) const
        {
            size_t h = std::hash<unsigned>()(k.texture);
            const auto mix = [&h](size_t v) { h ^= v + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2); };
            mix(std::hash<unsigned>()(k.heightTexture));
            mix(std::hash<unsigned>()(k.groundTexture));
            mix(std::hash<float>()(k.scaleX));
            mix(std::hash<float>()(k.scaleY));
            mix(std::hash<float>()(k.minAlpha));
            mix(k.quantized ? 1u : 0u);
            return h;
        }
    };

    /// Bodies recorded since the last flush with the same key, their quads (FLOATS_PER_VERTEX per vertex)
    struct BodyGroup
    {
        GroupKey key;
        std::vector<GLfloat> vertices;
    };

    /// Draw buffers of the framebuffer as set last
    enum class Targets
    {
        Unknown,
        Mask,
        GBuffer
    };

    struct State
    {
        /// First error (the fallback has it, reg::isFailed)
        std::string error;
        /// A MaskScope draws the G-buffer (main pass), strip: its margin pass
        bool active = false;
        bool strip = false;
        unsigned margin = 0;
        float screenPerWorld = 1.f;
        /// Visible size and the scissor rectangle of the margin pass outside of a StripScope (empty)
        int width = 0, height = 0;
        std::array<int, 4> scissor{};
        /// Size of the last G-buffer with the margin (0: none)
        int lastWidth = 0, lastHeight = 0;
        Targets targets = Targets::Unknown;
        /// Object at the node drawn now: ground height, y of the foot, id
        bool node = false;
        float ground = 0.f, footY = 0.f, id = 0.f;
        bool passExtras = false;
        /// Sprite drawn now: height map, ground mask and their scale
        unsigned heightTexture = 0;
        unsigned groundTexture = 0;
        PointF heightScale = PointF(1.f, 1.f);
        /// Sprite drawn now: texture and vertex arrays (nullptr: unknown, the body is drawn at once)
        unsigned spriteTexture = 0;
        const float* vertices = nullptr;
        const float* texCoords = nullptr;
        /// Recorded bodies, drawn by flushBodies: groups (kept with their capacity), their index by key, the groups
        /// with bodies since the last flush (in the order of their first body) and the bodies of the frame
        std::vector<BodyGroup> groups;
        std::unordered_map<GroupKey, unsigned, GroupKeyHash> groupIndex;
        std::vector<unsigned> usedGroups;
        unsigned lastGroup = 0;
        unsigned frameBodies = 0;
        /// glMultiDrawArrays of the bodies: first vertex 4 * i and count 4 of quad i (grown as needed)
        std::vector<GLint> quadFirsts;
        std::vector<GLsizei> quadCounts;
        /// In the margin pass (drawMargin): the mask draws are left out
        bool marginPass = false;
        /// Viewport of the main pass; the G-buffer was cleared in this frame
        std::array<int, 4> viewport{};
        bool mainCleared = false;
        /// Bound on texture units HEIGHT_UNIT and GROUND_UNIT
        unsigned boundHeight = 0;
        unsigned boundGround = 0;
        Gl gl;
    };

    void releaseGl(bool /*contextCurrent*/);

    State& state()
    {
        static State s;
        static const bool registered = (glContext::addReleaser(releaseGl), true);
        (void)registered;
        return s;
    }

    void deleteTargets(Gl& gl)
    {
        gl.stripFbo.reset();
        gl.marginTarget.reset();
        gl.depthBuffer.reset();
        gl.marginWidth = gl.marginHeight = 0;
    }

    void releaseGl(bool /*contextCurrent*/)
    {
        State& s = state();
        s.gl = Gl();
        s.lastWidth = s.lastHeight = 0;
        s.boundHeight = s.boundGround = 0;
        s.groups.clear();
        s.groupIndex.clear();
        s.usedGroups.clear();
    }

    /// Program of the shaders; attribute: name of the generic attribute BODY_ATTRIBUTE (nullptr: none)
    gl::Program linkProgram(const char* vertexShader, const char* fragmentShader, const char* attribute)
    {
        return glProgram::build(vertexShader, fragmentShader, "g-buffer shader (vertex)", "g-buffer shader (fragment)",
                                "cannot link a program of the G-buffer", [attribute](GLuint program) {
                                    if(attribute)
                                        glBindAttribLocation(program, BODY_ATTRIBUTE, attribute);
                                });
    }

    void linkPrograms(Gl& gl)
    {
        gl.heightProgram = linkProgram(HEIGHT_VERTEX_SHADER, HEIGHT_FRAGMENT_SHADER, nullptr);
        gl.bodyProgram = linkProgram(BODY_VERTEX_SHADER, BODY_FRAGMENT_SHADER, "body");
        const GLuint body = gl.bodyProgram.get();
        glUseProgram(body);
        glUniform1i(glGetUniformLocation(body, "tex"), 0);
        glUniform1i(glGetUniformLocation(body, "heightTex"), HEIGHT_UNIT);
        glUniform1i(glGetUniformLocation(body, "groundTex"), GROUND_UNIT);
        gl.uQuantized = glGetUniformLocation(body, "quantized");
        gl.uMinAlpha = glGetUniformLocation(body, "minAlpha");
        gl.uHasHeight = glGetUniformLocation(body, "hasHeight");
        gl.uHasGround = glGetUniformLocation(body, "hasGround");
        gl.uScale = glGetUniformLocation(body, "gbScale");
        glUseProgram(0);
    }

    gl::Texture createTexture(GLint format, GLenum pixelFormat, GLenum type, int width, int height)
    {
        gl::Texture texture;
        texture.create();
        glBindTexture(GL_TEXTURE_2D, texture.get());
        glTexImage2D(GL_TEXTURE_2D, 0, format, width, height, 0, pixelFormat, type, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        return texture;
    }

    bool isComplete(Gl& gl) { return gl.fb.isComplete("g-buffer"); }

    /// Framebuffer of the G-buffer with the margin (the mask texture only checked: the look has one)
    void ensureTargets(Gl& gl, int width, int height, int margin, GLuint maskTexture)
    {
        if(!gl.tried)
        {
            gl.tried = true;
            fallback::require(glCreateShader && glUseProgram && glDrawBuffers && glActiveTexture && glGenBuffers
                                && glVertexAttribPointer && glEnableVertexAttribArray && glMultiDrawArrays
                                && maskProgram::get(),
                              "OpenGL 2.0 functions or the program of the mask pass are missing");
            fallback::require(gl.fb.load(glContext::getProcLoader()), "no framebuffer objects");
            linkPrograms(gl);
            const auto* version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
            gl.rg = (version && version[0] >= '3' && version[0] <= '9') || glContext::hasExtension("GL_ARB_texture_rg");
        }
        if(!gl.heightProgram.isValid() || !gl.bodyProgram.isValid())
            throw std::runtime_error("not available");
        if(!maskTexture)
            throw std::runtime_error("the look has no mask");
        const bool stripOk =
          gl.stripFbo.isValid() && gl.marginWidth >= width + margin && gl.marginHeight >= height + margin;
        if(stripOk)
            return;
        GLint prevFbo = 0, prevTexture = 0;
        glGetIntegerv(glFramebuffer::FRAMEBUFFER_BINDING, &prevFbo);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTexture);
        if(!gl.stripFbo.isValid())
            gl.stripFbo.create(gl.fb);
        gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, gl.stripFbo.get());
        gl.marginTarget.reset();
        gl.marginWidth = std::max(width + margin, gl.marginWidth);
        gl.marginHeight = std::max(height + margin, gl.marginHeight);
        gl.marginTarget = gl.rg ? createTexture(RG16, RG, GL_UNSIGNED_SHORT, gl.marginWidth, gl.marginHeight) :
                                  createTexture(GL_RGBA16, GL_RGBA, GL_UNSIGNED_SHORT, gl.marginWidth, gl.marginHeight);
        gl.fb.framebufferTexture2D(glFramebuffer::FRAMEBUFFER, glFramebuffer::COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                                   gl.marginTarget.get(), 0);
        if(!gl.depthBuffer.isValid())
            gl.depthBuffer.create(gl.fb);
        gl.fb.bindRenderbuffer(glFramebuffer::RENDERBUFFER, gl.depthBuffer.get());
        gl.fb.renderbufferStorage(glFramebuffer::RENDERBUFFER, DEPTH_COMPONENT24, gl.marginWidth, gl.marginHeight);
        gl.fb.bindRenderbuffer(glFramebuffer::RENDERBUFFER, 0);
        gl.fb.framebufferRenderbuffer(glFramebuffer::FRAMEBUFFER, DEPTH_ATTACHMENT, glFramebuffer::RENDERBUFFER,
                                      gl.depthBuffer.get());
        glDrawBuffer(glFramebuffer::COLOR_ATTACHMENT0);
        glReadBuffer(glFramebuffer::COLOR_ATTACHMENT0);
        const bool complete = isComplete(gl);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prevTexture));
        gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, static_cast<GLuint>(prevFbo));
        if(!complete)
        {
            deleteTargets(gl);
            throw std::runtime_error("framebuffer object is incomplete");
        }
    }

    /// Draw buffers of the G-buffer framebuffer: the G-buffer (the second output of the program) or nothing (the
    /// mask draws of the margin pass)
    void setTargets(State& s, Targets targets)
    {
        if(s.targets == targets)
            return;
        if(targets == Targets::GBuffer)
        {
            const std::array<GLenum, 2> buffers = {GL_NONE, glFramebuffer::COLOR_ATTACHMENT0};
            glDrawBuffers(2, buffers.data());
        } else
            glDrawBuffer(GL_NONE);
        s.targets = targets;
    }

    /// Binds texture on the unit unless it is bound already
    void bindMap(GLint unit, unsigned texture, unsigned& bound)
    {
        if(bound == texture)
            return;
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D, texture);
        glActiveTexture(GL_TEXTURE0);
        bound = texture;
    }

    /// Forgets the recorded bodies (the groups keep their capacity)
    void clearBodies(State& s)
    {
        for(const unsigned i : s.usedGroups)
            s.groups[i].vertices.clear();
        s.usedGroups.clear();
    }
} // namespace

static_assert(static_cast<int>(MAX_LEVEL) == reg::entry(reg::Key::gbuffer).maxValue);
void setLevel(unsigned level)
{
    reg::set(reg::Key::gbuffer, static_cast<int>(std::min(level, MAX_LEVEL)));
}

unsigned getLevel()
{
    return static_cast<unsigned>(reg::value(reg::Key::gbuffer));
}

bool isWanted()
{
    return getLevel() > 0 && !reg::isFailed(reg::Key::gbuffer);
}

bool isAvailable()
{
    return !reg::isFailed(reg::Key::gbuffer);
}

unsigned marginFor(float screenPerWorld)
{
    return static_cast<unsigned>(std::ceil(static_cast<float>(MARGIN_WORLD) * std::max(screenPerWorld, 0.f)));
}

MaskScope::MaskScope(unsigned width, unsigned height, float screenPerWorld, unsigned maskTexture, bool extras,
                     bool drawMargin)
    : active_(false), drawMargin_(drawMargin), viewport_{}
{
    State& s = state();
    // The layout keeps its margin either way: without it the view would round to other pixels at odd zooms
    const unsigned margin = marginFor(screenPerWorld);
    try
    {
        ensureTargets(s.gl, static_cast<int>(width), static_cast<int>(height), static_cast<int>(margin), maskTexture);
    } catch(const std::exception& e)
    {
        reg::fail(reg::Key::gbuffer, e.what());
        s.error = e.what();
        LOG.write("G-buffer is not available, the mask pass draws as before: %1%\n") % s.error;
        throw;
    }
    glGetIntegerv(GL_VIEWPORT, viewport_.data());
    s.viewport = viewport_;
    s.margin = margin;
    s.screenPerWorld = screenPerWorld;
    s.width = static_cast<int>(width);
    s.height = static_cast<int>(height);
    s.lastWidth = s.lastHeight = 0;
    clearBodies(s);
    s.frameBodies = 0;
    s.mainCleared = false;
    s.active = true;
    s.passExtras = extras && getExtras();
    s.strip = false;
    s.targets = Targets::Unknown;
    active_ = true;
}

MaskScope::~MaskScope()
{
    restore();
}

void MaskScope::restore()
{
    if(!active_)
        return;
    active_ = false;
    State& s = state();
    s.active = s.strip = s.passExtras = false;
    clearBodies(s);
    s.targets = Targets::Unknown;
    bindMap(HEIGHT_UNIT, 0, s.boundHeight);
    bindMap(GROUND_UNIT, 0, s.boundGround);
}

namespace {
    /// Binds the G-buffer framebuffer and clears it all (0: no height, no object); the caller restores the binding,
    /// the scissor test and the clear color
    void bindAndClear(State& s)
    {
        s.gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, s.gl.stripFbo.get());
        s.targets = Targets::Unknown;
        glDisable(GL_SCISSOR_TEST);
        glDrawBuffer(glFramebuffer::COLOR_ATTACHMENT0);
        glClearColor(0.f, 0.f, 0.f, 0.f);
        // Depth 0: every body is in front of the terrain and of nothing (the depth test of the bodies is "greater")
        glPushAttrib(GL_DEPTH_BUFFER_BIT);
        glDepthMask(GL_TRUE);
        glClearDepth(0.0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glPopAttrib();
        glClearColor(0.f, 0.f, 0.f, 1.f);
        glEnable(GL_SCISSOR_TEST);
    }

    /// Draws the recorded bodies: one upload, one draw per group. The depth test keeps the order of the recording
    /// (later bodies cover earlier ones as if drawn one by one). Only the G-buffer is written; GL state as before
    /// (the state cache of captureMask is reset).
    void drawRecordedBodies(State& s)
    {
        if(s.usedGroups.empty())
            return;
        size_t total = 0;
        for(const unsigned i : s.usedGroups)
            total += s.groups[i].vertices.size();
        glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
        if(!s.gl.bodyBuffer.isValid())
            s.gl.bodyBuffer.create();
        glBindBuffer(GL_ARRAY_BUFFER, s.gl.bodyBuffer.get());
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(total * sizeof(GLfloat)), nullptr, GL_STREAM_DRAW);
        size_t offset = 0;
        for(const unsigned i : s.usedGroups)
        {
            const std::vector<GLfloat>& v = s.groups[i].vertices;
            streamArrays::bufferSubData(GL_ARRAY_BUFFER, offset * sizeof(GLfloat), v.size() * sizeof(GLfloat),
                                        v.data());
            offset += v.size();
        }
        constexpr GLsizei stride = FLOATS_PER_VERTEX * sizeof(GLfloat);
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glDisableClientState(GL_COLOR_ARRAY);
        glVertexPointer(2, GL_FLOAT, stride, nullptr);
        glTexCoordPointer(2, GL_FLOAT, stride, reinterpret_cast<const void*>(2 * sizeof(GLfloat))); // NOLINT
        glEnableVertexAttribArray(BODY_ATTRIBUTE);
        glVertexAttribPointer(BODY_ATTRIBUTE, 4, GL_FLOAT, GL_FALSE, stride,
                              reinterpret_cast<const void*>(4 * sizeof(GLfloat))); // NOLINT
        glPushAttrib(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_ENABLE_BIT);
        glDrawBuffer(glFramebuffer::COLOR_ATTACHMENT0);
        s.targets = Targets::Unknown;
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDisable(GL_BLEND);
        glDisable(GL_ALPHA_TEST);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_GREATER);
        glDepthMask(GL_TRUE);
        glUseProgram(s.gl.bodyProgram.get());
        // Other code (cast shadows) uses the units between the passes: bind the first maps again. The unit of the
        // ground masks is left as it is without any (restore() unbinds what was bound).
        s.boundHeight = std::numeric_limits<unsigned>::max();
        unsigned groundBound = std::numeric_limits<unsigned>::max();
        // First vertex and count of each quad for the multi draws
        const size_t numQuads = total / (4 * FLOATS_PER_VERTEX);
        for(auto q = static_cast<GLint>(s.quadFirsts.size()); q < static_cast<GLint>(numQuads); q++)
        {
            s.quadFirsts.push_back(4 * q);
            s.quadCounts.push_back(4);
        }
        GLint first = 0;
        for(const unsigned i : s.usedGroups)
        {
            BodyGroup& group = s.groups[i];
            const GroupKey& k = group.key;
            if(k.heightTexture)
                bindMap(HEIGHT_UNIT, k.heightTexture, s.boundHeight);
            if(k.groundTexture)
                bindMap(GROUND_UNIT, k.groundTexture, groundBound);
            VIDEODRIVER.bindTexture(k.texture);
            glUniform1f(s.gl.uQuantized, k.quantized ? 1.f : 0.f);
            glUniform1f(s.gl.uMinAlpha, k.minAlpha);
            glUniform1f(s.gl.uHasHeight, k.heightTexture ? 1.f : 0.f);
            glUniform1f(s.gl.uHasGround, k.groundTexture ? 1.f : 0.f);
            glUniform2f(s.gl.uScale, k.scaleX, k.scaleY);
            const auto count = static_cast<GLsizei>(group.vertices.size() / FLOATS_PER_VERTEX);
            // A quad per draw: llvmpipe rasterizes a draw of one quad other than the same quad in a draw of many (the
            // height maps are sampled with the nearest texel, at texel borders 0.1-0.7 % of the pixels moved by 1 world
            // pixel); a multi draw of single quads is the same bit for bit
            const GLsizei quads = count / 4;
            captureMask::multiDrawArrays(GL_QUADS, &s.quadFirsts[static_cast<size_t>(first / 4)], s.quadCounts.data(),
                                         quads);
            first += count;
            group.vertices.clear();
        }
        if(groundBound != std::numeric_limits<unsigned>::max())
            s.boundGround = groundBound;
        s.usedGroups.clear();
        glDisableVertexAttribArray(BODY_ATTRIBUTE);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glPopAttrib();
        glPopClientAttrib();
        // The program of the mask pass and the state cache of captureMask are no longer current
        glUseProgram(0);
        captureMask::forgetState();
    }
} // namespace

void MaskScope::drawMargin(const std::function<void()>& draw)
{
    if(!active_)
        return;
    const frameProfile::Scope profile(frameProfile::MaskGBufferMargin);
    State& s = state();
    const auto m = static_cast<int>(s.margin);
    const int fullWidth = s.width + m, fullHeight = s.height + m;
    // Framebuffer, scissor box and test back afterwards without asking for them (a query waits for the GL thread
    // of the driver; the binding is known to it)
    GLint prevFbo = 0;
    glGetIntegerv(glFramebuffer::FRAMEBUFFER_BINDING, &prevFbo);
    glPushAttrib(GL_SCISSOR_BIT);
    if(s.mainCleared)
    {
        s.gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, s.gl.stripFbo.get());
        glEnable(GL_SCISSOR_TEST);
    } else
        bindAndClear(s);
    s.mainCleared = true;
    clearBodies(s);
    // Outside of a StripScope nothing is drawn
    s.scissor = {0, 0, 0, 0};
    glScissor(0, 0, 0, 0);
    s.strip = true;
    s.targets = Targets::Unknown;
    setTargets(s, Targets::Mask);
    glViewport(0, 0, static_cast<GLsizei>(fullWidth), static_cast<GLsizei>(fullHeight));
    // The projection of the video driver (0,0 top left, render size), extended by the margin in view units
    const Extent renderSize = VIDEODRIVER.getRenderSize();
    const double marginX = static_cast<double>(m) * renderSize.x / s.width;
    const double marginY = static_cast<double>(m) * renderSize.y / s.height;
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(-marginX, renderSize.x, renderSize.y, -marginY, -100, 100);
    glMatrixMode(GL_MODELVIEW);
    /// Ends the margin pass and restores what it changed, also when the drawing throws
    struct MarginPass
    {
        MaskScope& scope;
        State& s;
        GLint prevFbo;
        MarginPass(MaskScope& scope, State& s, GLint prevFbo) : scope(scope), s(s), prevFbo(prevFbo)
        {
            s.marginPass = true;
        }
        MarginPass(const MarginPass&) = delete;
        MarginPass& operator=(const MarginPass&) = delete;
        ~MarginPass()
        {
            s.marginPass = false;
            glMatrixMode(GL_PROJECTION);
            glPopMatrix();
            glMatrixMode(GL_MODELVIEW);
            glViewport(scope.viewport_[0], scope.viewport_[1], scope.viewport_[2], scope.viewport_[3]);
            glPopAttrib();
            s.gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, static_cast<GLuint>(prevFbo));
            scope.restore();
        }
    };
    const MarginPass pass(*this, s, prevFbo);
    // Only passes that stay in the view read the G-buffer (water reflections): the margin stays empty
    if(drawMargin_)
        draw();
    s.lastWidth = fullWidth;
    s.lastHeight = fullHeight;
}

bool isActive()
{
    return state().active;
}

bool isMarginPass()
{
    return state().marginPass;
}

unsigned getMargin()
{
    return state().margin;
}

const char* getError()
{
    return state().error.c_str();
}

NodeScope::NodeScope(const GameWorldBase& world, const MapPoint pt, const float footY) : set_(state().active)
{
    if(!set_)
        return;
    State& s = state();
    s.node = true;
    s.ground = static_cast<float>(world.getNode(pt).altitude * HEIGHT_FACTOR);
    s.footY = footY;
    s.id = static_cast<float>(nodeId(pt));
}

NodeScope::~NodeScope()
{
    if(set_)
        state().node = false;
}

bool getExtras()
{
    // Level 2 of the reflections in the water reflects the figures: they write their bodies into the G-buffer
    return reg::value(reg::Key::water_reflection) >= 2;
}

bool hasPassExtras()
{
    const State& s = state();
    return s.active && s.passExtras;
}

std::vector<bool> buildReflectingNodes(const std::vector<bool>& waterTriangles, const unsigned width,
                                       const unsigned height)
{
    const size_t numNodes = static_cast<size_t>(width) * height;
    if(!numNodes || waterTriangles.size() != numNodes * 2u)
        return std::vector<bool>(numNodes, true);
    // Water at a node (one of its two triangles), widened along the row, then along the columns (wrapping)
    std::vector<bool> water(numNodes), row(numNodes), nodes(numNodes);
    for(size_t i = 0; i < numNodes; i++)
        water[i] = waterTriangles[2u * i] || waterTriangles[2u * i + 1u];
    const auto w = static_cast<int>(width), h = static_cast<int>(height);
    const auto wrap = [](int v, int n) { return ((v % n) + n) % n; };
    const auto index = [width](int x, int y) { return static_cast<size_t>(y) * width + static_cast<size_t>(x); };
    for(int y = 0; y < h; y++)
    {
        for(int x = 0; x < w; x++)
        {
            bool any = false;
            for(int dx = -REFLECT_COLUMNS; dx <= REFLECT_COLUMNS && !any; dx++)
                any = water[index(wrap(x + dx, w), y)];
            row[index(x, y)] = any;
        }
    }
    // A figure mirrors in the water in front of it (below on the screen) and a little behind its node
    for(int y = 0; y < h; y++)
    {
        for(int x = 0; x < w; x++)
        {
            bool any = false;
            for(int dy = -REFLECT_ROWS_ABOVE; dy <= REFLECT_ROWS_BELOW && !any; dy++)
                any = row[index(x, wrap(y + dy, h))];
            nodes[index(x, y)] = any;
        }
    }
    return nodes;
}

namespace {
    /// With the extras: true if a figure at pt can mirror in water (frame::World::reflectingNodes)
    bool reflects(const frame::World& world, const MapPoint pt)
    {
        if(!world.reflectingNodes)
            return true;
        const size_t i = static_cast<size_t>(pt.y) * world.reflectingWidth + pt.x;
        return i >= world.reflectingNodes->size() || (*world.reflectingNodes)[i];
    }
} // namespace

FigureScope::FigureScope(const frame::FrameContext& context, const GameWorldBase& world, const noBase& figure,
                         const DrawPoint& pos, MapPoint pt)
    : set_(state().active && state().passExtras)
{
    if(!set_)
        return;
    if(const auto* movable = dynamic_cast<const noMovable*>(&figure))
        pt = movable->getPos();
    if(!pt.isValid() || !reflects(context.world, pt))
    {
        set_ = false;
        return;
    }
    State& s = state();
    float ground = static_cast<float>(world.getNode(pt).altitude);
    DrawPoint foot = pos;
    if(figure.isMoving())
    {
        // Drawn between pt and its neighbour in the walking direction: the screen x of the walk (not changed by the
        // altitude) gives the share of the way, the ground height lies between the two nodes
        const auto& movable = static_cast<const noMovable&>(figure);
        const auto* walker = dynamic_cast<const noFigure*>(&figure);
        const DrawPoint walked = walker ? walker->calcFigurRelative() : movable.calcWalkingRelative();
        foot += walked;
        const Direction dir = movable.getCurMoveDir();
        const float stepX = (dir == Direction::West || dir == Direction::East) ? TR_W : TR_W / 2.f;
        const float share = std::clamp(std::abs(static_cast<float>(walked.x)) / stepX, 0.f, 1.f);
        const float next = static_cast<float>(world.getNode(world.getNeighbour(pt, dir)).altitude);
        ground += (next - ground) * share;
    }
    s.node = true;
    s.ground = ground * HEIGHT_FACTOR;
    s.footY = static_cast<float>(foot.y);
    s.id = static_cast<float>(figureId(pt));
}

FigureScope::FigureScope(const frame::FrameContext& context, const GameWorldBase& /*world*/, const MapPoint pt,
                         const DrawPoint& foot, const float altitude)
    : set_(state().active && state().passExtras && reflects(context.world, pt))
{
    if(!set_)
        return;
    State& s = state();
    s.node = true;
    s.ground = altitude * HEIGHT_FACTOR;
    s.footY = static_cast<float>(foot.y);
    s.id = static_cast<float>(figureId(pt));
}

FigureScope::~FigureScope()
{
    if(set_)
        state().node = false;
}

SpriteScope::SpriteScope(const unsigned heightTexture, const unsigned groundTexture, const PointF& scale,
                         const unsigned texture, const float* vertices, const float* texCoords)
    : prevTexture_(state().heightTexture), prevGroundTexture_(state().groundTexture), prevScale_(state().heightScale),
      prevSpriteTexture_(state().spriteTexture), prevVertices_(state().vertices), prevTexCoords_(state().texCoords)
{
    State& s = state();
    s.heightTexture = heightTexture;
    s.groundTexture = groundTexture;
    s.heightScale = scale;
    s.spriteTexture = texture;
    s.vertices = vertices;
    s.texCoords = texCoords;
}

SpriteScope::~SpriteScope()
{
    State& s = state();
    s.heightTexture = prevTexture_;
    s.groundTexture = prevGroundTexture_;
    s.heightScale = prevScale_;
    s.spriteTexture = prevSpriteTexture_;
    s.vertices = prevVertices_;
    s.texCoords = prevTexCoords_;
}

bool hasBody()
{
    const State& s = state();
    return s.active && s.node;
}

bool recordBody(const maskProgram::Values& values, const unsigned /*light*/, const int first, const int count)
{
    State& s = state();
    if(!s.active || !s.vertices || !s.texCoords || first < 0 || count != 4)
        return false;
    // Only what the G-buffer depends on: texture, height map, ground mask, alpha test of the mode (the light map does
    // not count)
    GroupKey key;
    key.texture = s.spriteTexture;
    key.heightTexture = s.heightTexture;
    key.groundTexture = s.groundTexture;
    if(s.heightTexture || s.groundTexture)
    {
        key.scaleX = s.heightScale.x;
        key.scaleY = s.heightScale.y;
    }
    key.minAlpha = values.minAlpha;
    key.quantized = values.mode == maskProgram::Mode::Flat;
    unsigned index = s.lastGroup;
    if(index >= s.groups.size() || !(s.groups[index].key == key))
    {
        const auto it = s.groupIndex.find(key);
        if(it != s.groupIndex.end())
            index = it->second;
        else
        {
            index = static_cast<unsigned>(s.groups.size());
            s.groups.push_back({key, {}});
            s.groupIndex.emplace(key, index);
        }
        s.lastGroup = index;
    }
    std::vector<GLfloat>& v = s.groups[index].vertices;
    if(v.empty())
        s.usedGroups.push_back(index);
    // Window depth n / 2^20 for the n-th body of the frame: z in normalized device coordinates
    s.frameBodies = std::min(s.frameBodies + 1u, MAX_BODIES);
    const GLfloat depth = static_cast<GLfloat>(s.frameBodies) * (1.f / 524288.f) - 1.f;
    for(int i = first; i < first + count; i++)
    {
        v.insert(v.end(), {s.vertices[2 * i], s.vertices[2 * i + 1], s.texCoords[2 * i], s.texCoords[2 * i + 1],
                           s.ground, s.footY, s.id, depth});
    }
    return true;
}

namespace {
    /// Main pass: draws into the visible part of the G-buffer, the bottom right of the one with the margin (window
    /// coordinates: the margin is left and on top), with the transformation of the caller and the viewport moved by
    /// the margin. The first call of a frame clears it. The mask framebuffer is not switched per sprite: two switches
    /// of the draw buffers per sprite cost more than the whole mask pass.
    void drawVisible(State& s, const std::function<void()>& draw)
    {
        GLint prevFbo = 0;
        glGetIntegerv(glFramebuffer::FRAMEBUFFER_BINDING, &prevFbo);
        glPushAttrib(GL_SCISSOR_BIT | GL_VIEWPORT_BIT);
        if(s.mainCleared)
            s.gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, s.gl.stripFbo.get());
        else
            bindAndClear(s);
        s.mainCleared = true;
        s.targets = Targets::Unknown;
        const auto m = static_cast<int>(s.margin);
        glViewport(s.viewport[0] + m, s.viewport[1], s.viewport[2], s.viewport[3]);
        glScissor(m, 0, s.width, s.height);
        s.strip = true;
        draw();
        s.strip = false;
        s.targets = Targets::Unknown;
        glPopAttrib();
        s.gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, static_cast<GLuint>(prevFbo));
    }
} // namespace

void flushBodies()
{
    State& s = state();
    if(!s.active)
        return;
    if(s.strip)
        drawRecordedBodies(s);
    else if(!s.usedGroups.empty())
    {
        const frameProfile::Scope profile(frameProfile::MaskGBufferFlush);
        drawVisible(s, [&s]() { drawRecordedBodies(s); });
    }
}

void drawTerrainHeights(const float* positions, const float* heights, const std::vector<TerrainRun>& runs,
                        const bool swamp)
{
    State& s = state();
    if(!s.active || runs.empty())
        return;
    if(!s.strip)
    {
        // Main pass: now (the transformation of the terrain is not that of the objects)
        drawVisible(s, [&]() { drawTerrainHeights(positions, heights, runs, swamp); });
        return;
    }
    // Only into the G-buffer: no blending, no alpha test, all channels (red and alpha 0: no object). The attributes
    // keep write mask, blending and alpha test of the caller.
    glPushAttrib(GL_COLOR_BUFFER_BIT);
    glDrawBuffer(glFramebuffer::COLOR_ATTACHMENT0);
    s.targets = Targets::Unknown;
    GLint prevProgram = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &prevProgram);
    glUseProgram(s.gl.heightProgram.get());
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_ALPHA_TEST);
    glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
    // Client arrays (after the objects a vertex buffer of other code may be bound)
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    glVertexPointer(2, GL_FLOAT, 0, positions);
    if(swamp)
        glTexCoordPointer(2, GL_FLOAT, 0, heights);
    else
        glTexCoordPointer(1, GL_FLOAT, 0, heights);
    for(const TerrainRun& run : runs)
    {
        glPushMatrix();
        glTranslatef(static_cast<float>(run.offset.x), static_cast<float>(run.offset.y), 0.f);
        glDrawArrays(GL_TRIANGLES, run.first, run.count);
        glPopMatrix();
    }
    glPopClientAttrib();
    glUseProgram(static_cast<GLuint>(prevProgram));
    glPopAttrib();
}

std::array<int, 2> getMarginNodes()
{
    const State& s = state();
    if(!s.strip)
        return {0, 0};
    // Sprites reach up from their foot and a little sideways: one node more
    const float worldMargin = static_cast<float>(s.margin) / std::max(s.screenPerWorld, 1e-3f);
    return {static_cast<int>(std::ceil(worldMargin / TR_W)) + 1, static_cast<int>(std::ceil(worldMargin / TR_H)) + 1};
}

bool getTarget(Target& target)
{
    const State& s = state();
    if(!s.gl.marginTarget.isValid() || s.lastWidth <= 0 || s.lastHeight <= 0)
        return false;
    target.texture = s.gl.marginTarget.get();
    target.width = s.gl.marginWidth;
    target.height = s.gl.marginHeight;
    target.margin = s.margin;
    target.screenPerWorld = s.screenPerWorld;
    return true;
}

bool read(std::vector<uint8_t>& packed, unsigned& width, unsigned& height)
{
    State& s = state();
    if(!s.gl.stripFbo.isValid() || s.lastWidth <= 0 || s.lastHeight <= 0)
        return false;
    width = static_cast<unsigned>(s.lastWidth);
    height = static_cast<unsigned>(s.lastHeight);
    std::vector<uint16_t> raw(static_cast<size_t>(width) * height * 4);
    GLint prevFbo = 0;
    glGetIntegerv(glFramebuffer::FRAMEBUFFER_BINDING, &prevFbo);
    s.gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, s.gl.stripFbo.get());
    glReadBuffer(glFramebuffer::COLOR_ATTACHMENT0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, s.lastWidth, s.lastHeight, GL_RGBA, GL_UNSIGNED_SHORT, raw.data());
    s.gl.fb.bindFramebuffer(glFramebuffer::FRAMEBUFFER, static_cast<GLuint>(prevFbo));
    packed.resize(raw.size());
    for(size_t i = 0; i < raw.size(); i += 4)
    {
        packed[i] = static_cast<uint8_t>(raw[i] >> 8);
        packed[i + 1] = static_cast<uint8_t>(raw[i] & 0xFF);
        packed[i + 2] = static_cast<uint8_t>(raw[i + 1] >> 8);
        packed[i + 3] = static_cast<uint8_t>(raw[i + 1] & 0xFF);
    }
    return true;
}

StripScope::StripScope(const Strip strip) : set_(state().strip)
{
    if(!set_)
        return;
    const State& s = state();
    const auto m = static_cast<int>(s.margin);
    // Window coordinates of the framebuffer: the view at the bottom right, the margin left and on top. The left strip
    // ends below the corner, the top strip has it.
    if(strip == Strip::Left)
        glScissor(0, 0, m, s.height);
    else
        glScissor(0, s.height, s.width + m, m);
}

StripScope::~StripScope()
{
    if(!set_)
        return;
    if(!unwind_.isUnwinding())
        flushBodies();
    const State& s = state();
    glScissor(s.scissor[0], s.scissor[1], s.scissor[2], s.scissor[3]);
}

} // namespace graphicsMod::gbuffer
