// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/fade/LookFade.h"
#include "CaptureControl.h"
#include "graphicsMod/ModKeys.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/Fallback.h"
#include "graphicsMod/core/FrameProfile.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/GlFramebuffer.h"
#include "graphicsMod/core/GlHandle.h"
#include "graphicsMod/core/GlProgram.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/core/GpuTimer.h"
#include "s25util/Log.h"
#include <glad/glad.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <string>

namespace graphicsMod::lookFade {

namespace {
    using glFramebuffer::COLOR_ATTACHMENT0;
    using glFramebuffer::FRAMEBUFFER;
    using glFramebuffer::FRAMEBUFFER_BINDING;

    constexpr std::array<unsigned, 3> DURATIONS_MS = {150, 250, 350};
    /// Height of the blurred pictures in pixels: the blur is the same share of the screen at every size
    constexpr unsigned BLUR_HEIGHT = 180;
    /// Passes of the blur kernel across and down: each widens the blur (Gaussian, sigma 1.7 pixels of the small picture
    /// each)
    constexpr unsigned BLUR_ROUNDS = 2;

    const glsl::Source VERTEX_SHADER("light/ObjectShadow.vert.glsl");
    const glsl::Source DOWN_SHADER("fade/LookFadeDown.frag.glsl");
    const glsl::Source BLUR_SHADER("fade/LookFadeBlur.frag.glsl");
    const glsl::Source MIX_SHADER("fade/LookFade.frag.glsl");

    float smoothStep(float from, float to, float x)
    {
        const float t = std::clamp((x - from) / (to - from), 0.f, 1.f);
        return t * t * (3.f - 2.f * t);
    }

    void drawQuad()
    {
        glBegin(GL_QUADS);
        glVertex2f(-1.f, -1.f);
        glVertex2f(1.f, -1.f);
        glVertex2f(1.f, 1.f);
        glVertex2f(-1.f, 1.f);
        glEnd();
    }

    /// A texture with its framebuffer
    struct Target
    {
        gl::Texture texture;
        gl::Framebuffer framebuffer;
    };

    /// GL state the passes change, restored afterwards
    class StateScope
    {
    public:
        StateScope()
        {
            glGetIntegerv(GL_VIEWPORT, viewport_.data());
            glGetIntegerv(FRAMEBUFFER_BINDING, &framebuffer_);
            glActiveTexture(GL_TEXTURE0);
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture_);
            for(const GLenum cap : CAPS)
                enabled_.push_back(glIsEnabled(cap));
            for(const GLenum cap : CAPS)
                glDisable(cap);
        }
        ~StateScope()
        {
            glUseProgram(0);
            for(unsigned unit = 4; unit-- > 1;)
            {
                glActiveTexture(GL_TEXTURE0 + unit);
                glBindTexture(GL_TEXTURE_2D, 0);
            }
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texture_));
            glViewport(viewport_[0], viewport_[1], viewport_[2], viewport_[3]);
            for(unsigned i = 0; i < CAPS.size(); i++)
            {
                if(enabled_[i])
                    glEnable(CAPS[i]);
            }
        }
        StateScope(const StateScope&) = delete;
        StateScope& operator=(const StateScope&) = delete;

        GLuint getFramebuffer() const { return static_cast<GLuint>(framebuffer_); }

    private:
        /// Fixed function tests and blending would change the pictures
        static constexpr std::array<GLenum, 4> CAPS = {GL_BLEND, GL_ALPHA_TEST, GL_SCISSOR_TEST, GL_DITHER};
        std::array<GLint, 4> viewport_{};
        GLint framebuffer_ = 0;
        GLint texture_ = 0;
        std::vector<GLboolean> enabled_;
    };

    /// The pictures in OpenGL (2.0 plus framebuffer objects): the old picture sharp and blurred, the new one copied
    /// from the framebuffer each frame of the fade and blurred in the small size
    class GlImages : public Images
    {
    public:
        /// Programs set up on first use; false if not available (the switch is marked failed)
        bool isReady();
        bool keep(unsigned width, unsigned height) override;
        void draw(const Weights& weights) override;
        void release() override;
        /// Everything forgotten (the context is gone or made again)
        void reset();
        std::size_t getTextureBytes() const;

    private:
        struct Programs
        {
            gl::Program down, blur, mix;
            GLint downInvSize = -1, downInvSrcSize = -1, blurInvSize = -1, blurDirection = -1, mixInvSize = -1,
                  mixWeights = -1;
        };
        void createTextures(unsigned width, unsigned height);
        Target createTarget(unsigned width, unsigned height);
        /// Small blurred copy of the full sized texture source into result (passes through low0 and low1)
        void blur(const gl::Texture& source, const Target& result);
        void beginTimer();
        void endTimer();
        void pollTimers(bool all);

        glFramebuffer::Functions functions_;
        bool tried_ = false;
        Programs programs_;
        unsigned width_ = 0, height_ = 0, lowWidth_ = 0, lowHeight_ = 0;
        gl::Texture old_, current_;
        Target low0_, low1_, oldBlurred_, newBlurred_;
        // GPU time of the passes (only without the GPU timing of the frame profiler: queries do not nest)
        std::vector<unsigned> timerSlots_;
        unsigned timerSlot_ = gpuTimer::NONE;
        unsigned frames_ = 0, timedFrames_ = 0;
        double gpuMsSum_ = 0., gpuMsMax_ = 0.;
        std::size_t peakBytes_ = 0;
    };

    GlImages& glImages();

    Fade& fade()
    {
        static Fade f(glImages());
        return f;
    }

    GlImages& glImages()
    {
        static GlImages images;
        static const bool registered = (glContext::addReleaser([](bool /*contextCurrent*/) { images.reset(); }), true);
        (void)registered;
        return images;
    }

    bool GlImages::isReady()
    {
        if(tried_)
            return programs_.mix.isValid();
        tried_ = true;
        try
        {
            fallback::require(glCreateShader && glUseProgram && glActiveTexture, "OpenGL 2.0 functions are missing");
            if(!functions_.load(glContext::getProcLoader()))
                throw std::runtime_error("OpenGL framebuffer objects are not available");
            Programs p;
            p.down = glProgram::build(VERTEX_SHADER, DOWN_SHADER, "look fade shader", "look fade shader (down)",
                                      "look fade program (down)");
            p.blur = glProgram::build(VERTEX_SHADER, BLUR_SHADER, "look fade shader", "look fade shader (blur)",
                                      "look fade program (blur)");
            p.mix = glProgram::build(VERTEX_SHADER, MIX_SHADER, "look fade shader", "look fade shader (mix)",
                                     "look fade program (mix)");
            p.downInvSize = glGetUniformLocation(p.down.get(), "invSize");
            p.downInvSrcSize = glGetUniformLocation(p.down.get(), "invSrcSize");
            p.blurInvSize = glGetUniformLocation(p.blur.get(), "invSize");
            p.blurDirection = glGetUniformLocation(p.blur.get(), "direction");
            p.mixInvSize = glGetUniformLocation(p.mix.get(), "invSize");
            p.mixWeights = glGetUniformLocation(p.mix.get(), "weights");
            glUseProgram(p.mix.get());
            for(GLint unit = 0; unit < 4; unit++)
                glUniform1i(glGetUniformLocation(p.mix.get(), ("t" + std::to_string(unit)).c_str()), unit);
            glUseProgram(0);
            programs_ = std::move(p);
        } catch(const std::exception& e)
        {
            reg::fail(reg::Key::look_fade, e.what());
            LOG.write("The fade of the all key is not available, it switches at once: %1%\n") % e.what();
            return false;
        }
        return true;
    }

    Target GlImages::createTarget(unsigned width, unsigned height)
    {
        Target t;
        t.texture.create();
        glBindTexture(GL_TEXTURE_2D, t.texture.get());
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(width), static_cast<GLsizei>(height), 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        return t;
    }

    void GlImages::createTextures(unsigned width, unsigned height)
    {
        release();
        width_ = width;
        height_ = height;
        const unsigned divisor = std::max(2u, static_cast<unsigned>(std::lround(height / double(BLUR_HEIGHT))));
        lowWidth_ = std::max(1u, width / divisor);
        lowHeight_ = std::max(1u, height / divisor);
        old_ = createTarget(width, height).texture;
        current_ = createTarget(width, height).texture;
        for(Target* t : {&low0_, &low1_, &oldBlurred_, &newBlurred_})
        {
            *t = createTarget(lowWidth_, lowHeight_);
            t->framebuffer.create(functions_);
            functions_.bindFramebuffer(FRAMEBUFFER, t->framebuffer.get());
            functions_.framebufferTexture2D(FRAMEBUFFER, COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->texture.get(), 0);
            if(!functions_.isComplete("look fade"))
                throw std::runtime_error("framebuffer object is incomplete");
        }
        peakBytes_ = std::max(peakBytes_, getTextureBytes());
    }

    std::size_t GlImages::getTextureBytes() const
    {
        if(!old_.isValid())
            return 0;
        return std::size_t(4) * (2u * width_ * height_ + 4u * lowWidth_ * lowHeight_);
    }

    void GlImages::blur(const gl::Texture& source, const Target& result)
    {
        glViewport(0, 0, static_cast<GLsizei>(lowWidth_), static_cast<GLsizei>(lowHeight_));
        functions_.bindFramebuffer(FRAMEBUFFER, low0_.framebuffer.get());
        glUseProgram(programs_.down.get());
        const float invLowWidth = 1.f / static_cast<float>(lowWidth_);
        const float invLowHeight = 1.f / static_cast<float>(lowHeight_);
        glUniform2f(programs_.downInvSize, invLowWidth, invLowHeight);
        glUniform2f(programs_.downInvSrcSize, 1.f / static_cast<float>(width_), 1.f / static_cast<float>(height_));
        glBindTexture(GL_TEXTURE_2D, source.get());
        drawQuad();
        // Across and down, BLUR_ROUNDS times: low0 -> low1 -> low0 ..., the last one into the result
        glUseProgram(programs_.blur.get());
        glUniform2f(programs_.blurInvSize, invLowWidth, invLowHeight);
        for(unsigned round = 0; round < BLUR_ROUNDS; round++)
        {
            functions_.bindFramebuffer(FRAMEBUFFER, low1_.framebuffer.get());
            glUniform2f(programs_.blurDirection, invLowWidth, 0.f);
            glBindTexture(GL_TEXTURE_2D, low0_.texture.get());
            drawQuad();
            const bool last = round + 1 == BLUR_ROUNDS;
            functions_.bindFramebuffer(FRAMEBUFFER, last ? result.framebuffer.get() : low0_.framebuffer.get());
            glUniform2f(programs_.blurDirection, 0.f, invLowHeight);
            glBindTexture(GL_TEXTURE_2D, low1_.texture.get());
            drawQuad();
        }
    }

    void GlImages::beginTimer()
    {
        pollTimers(false);
        constexpr std::size_t MAX_SLOTS = 8;
        if(gpuTimer::isAvailable() && gpuTimer::isBuffered() && !frameProfile::isGpuTiming()
           && timerSlots_.size() < MAX_SLOTS)
            timerSlot_ = gpuTimer::begin();
    }

    void GlImages::endTimer()
    {
        frames_++;
        if(timerSlot_ == gpuTimer::NONE)
            return;
        gpuTimer::end(timerSlot_);
        timerSlots_.push_back(timerSlot_);
        timerSlot_ = gpuTimer::NONE;
    }

    void GlImages::pollTimers(bool all)
    {
        while(!timerSlots_.empty())
        {
            double ms = 0.;
            if(!gpuTimer::poll(timerSlots_.front(), ms))
            {
                if(!all)
                    break;
                // (the last frames of a fade: not read, never waited for)
                gpuTimer::release(timerSlots_.front());
            } else
            {
                gpuMsSum_ += ms;
                gpuMsMax_ = std::max(gpuMsMax_, ms);
                timedFrames_++;
                gpuTimer::release(timerSlots_.front());
            }
            timerSlots_.erase(timerSlots_.begin());
        }
    }

    bool GlImages::keep(unsigned width, unsigned height)
    {
        if(!isReady() || !width || !height)
            return false;
        try
        {
            const StateScope state;
            if(width != width_ || height != height_ || !old_.isValid())
                createTextures(width, height);
            beginTimer();
            functions_.bindFramebuffer(FRAMEBUFFER, state.getFramebuffer());
            glBindTexture(GL_TEXTURE_2D, old_.get());
            glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, static_cast<GLsizei>(width),
                                static_cast<GLsizei>(height));
            blur(old_, oldBlurred_);
            functions_.bindFramebuffer(FRAMEBUFFER, state.getFramebuffer());
            endTimer();
        } catch(const std::exception& e)
        {
            reg::fail(reg::Key::look_fade, e.what());
            LOG.write("The fade of the all key is not available, it switches at once: %1%\n") % e.what();
            release();
            return false;
        }
        return true;
    }

    void GlImages::draw(const Weights& weights)
    {
        if(!old_.isValid())
            return;
        const StateScope state;
        beginTimer();
        // Before the old picture fades the new one is not needed
        if(weights.toNew > 0.f)
        {
            functions_.bindFramebuffer(FRAMEBUFFER, state.getFramebuffer());
            glBindTexture(GL_TEXTURE_2D, current_.get());
            glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, static_cast<GLsizei>(width_),
                                static_cast<GLsizei>(height_));
            blur(current_, newBlurred_);
        }
        functions_.bindFramebuffer(FRAMEBUFFER, state.getFramebuffer());
        glViewport(0, 0, static_cast<GLsizei>(width_), static_cast<GLsizei>(height_));
        glUseProgram(programs_.mix.get());
        glUniform2f(programs_.mixInvSize, 1.f / static_cast<float>(width_), 1.f / static_cast<float>(height_));
        glUniform3f(programs_.mixWeights, weights.oldBlur, weights.toNew, weights.newBlur);
        const std::array<GLuint, 4> textures = {old_.get(), oldBlurred_.texture.get(), current_.get(),
                                                newBlurred_.texture.get()};
        for(unsigned unit = 4; unit-- > 0;)
        {
            glActiveTexture(GL_TEXTURE0 + unit);
            glBindTexture(GL_TEXTURE_2D, textures[unit]);
        }
        drawQuad();
        endTimer();
    }

    void GlImages::release()
    {
        // (one frame is only the kept picture: a key that changed nothing)
        if(frames_ > 1)
        {
            pollTimers(true);
            if(timedFrames_ > 0)
                LOG.write("Look fade: %1% frames, GPU %2$.2f ms per frame (most %3$.2f ms), textures %4$.1f MB\n")
                  % frames_ % (gpuMsSum_ / timedFrames_) % gpuMsMax_ % (peakBytes_ / (1024. * 1024.));
            else
                LOG.write("Look fade: %1% frames, textures %2$.1f MB\n") % frames_ % (peakBytes_ / (1024. * 1024.));
        }
        frames_ = timedFrames_ = 0;
        gpuMsSum_ = gpuMsMax_ = 0.;
        peakBytes_ = 0;
        old_.reset();
        current_.reset();
        for(Target* t : {&low0_, &low1_, &oldBlurred_, &newBlurred_})
            *t = Target();
        width_ = height_ = lowWidth_ = lowHeight_ = 0;
    }

    void GlImages::reset()
    {
        for(const unsigned slot : timerSlots_)
            gpuTimer::release(slot);
        timerSlots_.clear();
        frames_ = 0;
        release();
        programs_ = Programs();
        functions_ = glFramebuffer::Functions();
        tried_ = false;
    }
} // namespace

unsigned getDurationMs(int stage)
{
    return DURATIONS_MS[static_cast<unsigned>(std::clamp(stage, 0, static_cast<int>(DURATIONS_MS.size()) - 1))];
}

Weights getWeights(float progress)
{
    // The old picture blurs, then it fades into the new one, which gets sharp again; the phases overlap a little
    const float p = std::clamp(progress, 0.f, 1.f);
    return Weights{smoothStep(0.f, 0.4f, p), smoothStep(0.3f, 0.7f, p), 1.f - smoothStep(0.6f, 1.f, p)};
}

void Fade::hold(const KeyEvent& ke, unsigned durationMs)
{
    heldKeys_.push_back(ke);
    heldDurationMs_ = durationMs;
}

void Fade::draw(unsigned width, unsigned height, Clock::time_point now, std::optional<float> still)
{
    if(running_)
    {
        if(width != width_ || height != height_)
            stop();
        else
        {
            if(!start_)
                start_ = now;
            const float progress =
              still ? *still :
                      std::chrono::duration<float, std::milli>(now - *start_).count() / static_cast<float>(durationMs_);
            if(!still && progress >= 1.f)
                stop();
            else
                images_.draw(getWeights(progress));
        }
    }
    if(isHolding())
    {
        // (over a running fade: the picture as it is shown now)
        kept_ = images_.keep(width, height);
        width_ = width;
        height_ = height;
    }
}

void Fade::sendHeldKeys(const Send& send)
{
    if(!isHolding())
        return;
    const std::vector<KeyEvent> keys = std::move(heldKeys_);
    heldKeys_.clear();
    bool changed = false;
    for(const KeyEvent& ke : keys)
        changed = send(ke) || changed;
    if(kept_ && changed)
    {
        running_ = true;
        start_.reset();
        durationMs_ = std::max(1u, heldDurationMs_);
    } else if(kept_ || running_)
        stop();
    kept_ = false;
}

void Fade::stop()
{
    running_ = false;
    start_.reset();
    images_.release();
}

namespace {
    /// Point of the fade of a still picture (look_fade_at in per cent), none: the fade runs
    std::optional<float> getStill()
    {
        const int at = reg::value(reg::Key::look_fade_at);
        return at > 0 ? std::optional<float>(static_cast<float>(at) / 100.f) : std::nullopt;
    }
} // namespace

bool holdsKey(const KeyEvent& ke, const GraphicsModSettings& settings)
{
    // (the capture mode does not follow the wall clock: only still pictures)
    if(reg::value(reg::Key::look_fade) == 0 || reg::isFailed(reg::Key::look_fade)
       || (capture::isActive() && !getStill()) || modKeys::getAction(ke, settings) != modKeys::Action::All
       || glContext::getId() == 0)
        return false;
    if(!glImages().isReady())
        return false;
    fade().hold(ke, getDurationMs(reg::value(reg::Key::look_fade_time)));
    return true;
}

void drawOverlay()
{
    Fade& f = fade();
    if(!f.isRunning() && !f.isHolding())
        return;
    if(f.isRunning() && reg::value(reg::Key::look_fade) == 0)
        f.stop();
    GLint viewport[4];
    glGetIntegerv(GL_VIEWPORT, viewport);
    f.draw(static_cast<unsigned>(std::max(0, viewport[0] + viewport[2])),
           static_cast<unsigned>(std::max(0, viewport[1] + viewport[3])), Fade::Clock::now(), getStill());
}

void sendHeldKeys(const std::function<void(const KeyEvent&)>& relay)
{
    fade().sendHeldKeys([&relay](const KeyEvent& ke) {
        const unsigned before = modKeys::getNumLookChanges();
        relay(ke);
        return modKeys::getNumLookChanges() != before;
    });
}

std::size_t getTextureBytes()
{
    return glImages().getTextureBytes();
}

} // namespace graphicsMod::lookFade
