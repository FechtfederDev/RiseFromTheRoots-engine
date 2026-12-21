// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "driver/KeyEvent.h"
#include <chrono>
#include <cstddef>
#include <functional>
#include <optional>
#include <vector>

struct GraphicsModSettings;

/// Fade of the all key of the graphics mod (switch look_fade): instead of jumping between the new and the original
/// look, the old picture goes blurred, fades into the new one and the new one gets sharp again. The key waits for the
/// end of the next frame: that frame, still drawn as before, is kept as the old picture, then the key goes on and
/// switches as without the fade. Only the picture on the screen changes, nothing of the game. Without the switch, in
/// the capture mode (except for still pictures, look_fade_at) and if the GL objects are not available the key switches
/// at once.
namespace graphicsMod::lookFade {

/// Length of the fade for a stage of look_fade_time (0 to 2: 150, 250, 350 ms)
unsigned getDurationMs(int stage);

/// How the fade mixes the pictures at a point of its time (0 at the key, 1 at the end):
/// old = mix(old sharp, old blurred, oldBlur), new = mix(new sharp, new blurred, newBlur), shown = mix(old, new, toNew)
struct Weights
{
    float oldBlur;
    float toNew;
    float newBlur;
};
Weights getWeights(float progress);

/// The pictures of the fade: OpenGL in the game, a fake in the tests
class Images
{
public:
    virtual ~Images() = default;
    /// Keep the picture of the framebuffer (width x height pixels at the origin) as the old one; false if that is not
    /// possible (then the key switches at once)
    virtual bool keep(unsigned width, unsigned height) = 0;
    /// Draw the fade over the framebuffer, which holds the new picture
    virtual void draw(const Weights& weights) = 0;
    /// Free everything of the fade
    virtual void release() = 0;
};

/// Course of a fade, independent of OpenGL and of the clock
class Fade
{
public:
    using Clock = std::chrono::steady_clock;
    /// Sends a key on to the game, true if it changed the look
    using Send = std::function<bool(const KeyEvent&)>;

    explicit Fade(Images& images) : images_(images) {}

    /// Hold the key until the end of the next frame (keys held already stay before it)
    void hold(const KeyEvent& ke, unsigned durationMs);
    /// After the frame is drawn, before the cursor: the fade over it, then the frame is kept if a key is held.
    /// still: the fade stays at this point of its time (0 to 1, reproducible pictures) instead of running.
    void draw(unsigned width, unsigned height, Clock::time_point now, std::optional<float> still = std::nullopt);
    /// After the frame: the held keys go on in their order. Without a kept picture or a change of the look there is
    /// no fade.
    void sendHeldKeys(const Send& send);

    /// The fade ends at once (held keys stay held)
    void stop();

    bool isHolding() const { return !heldKeys_.empty(); }
    bool isRunning() const { return running_; }

private:
    Images& images_;
    std::vector<KeyEvent> heldKeys_;
    unsigned heldDurationMs_ = 0;
    bool kept_ = false;
    bool running_ = false;
    /// The fade starts with the first frame drawn after the key (switching may take a while)
    std::optional<Clock::time_point> start_;
    unsigned durationMs_ = 0;
    unsigned width_ = 0, height_ = 0;
};

/// The window manager hands the key on (false) or the fade holds it for the next frame (true). Only the all key of
/// the mod (settings) while look_fade is on; in the capture mode only for a still picture (look_fade_at).
bool holdsKey(const KeyEvent& ke, const GraphicsModSettings& settings);
/// After all but the cursor is drawn: the fade over the frame, or the frame kept for a held key. Switching look_fade
/// off ends a fade.
void drawOverlay();
/// After the frame: the held keys go on through relay (the keyboard message of the window manager)
void sendHeldKeys(const std::function<void(const KeyEvent&)>& relay);
/// Video memory of the textures of the fade now, in bytes
std::size_t getTextureBytes();

} // namespace graphicsMod::lookFade
