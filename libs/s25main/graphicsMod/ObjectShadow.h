// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include <memory>
#include <string>

/// Shadows the objects cast on each other (graphics mod, ray marched
/// pass over the G-buffer): trees and buildings darken where another, higher object stands between them and the sun.
///
/// The cast shadows of castShadow only fall on the ground (pixels the objects left untouched). This pass reads the
/// G-buffer of the mask pass (graphicsMod::gbuffer: absolute height and object id per pixel) and, for every pixel of an
/// object, marches from its height towards the sun: per world pixel of height t the ray moves (-x, -(1 - y)) of the
/// sun (frame::getSun) * zoom on the screen (left and up for the sun of the original). If the G-buffer there holds
/// another object that is higher than the ray and not thicker than THICKNESS below it, the pixel is in its shadow. The
/// own object never shades itself (its own shading is in the sprite). Figures, flags, signs and player colors receive
/// nothing, the ground keeps castShadow.
///
/// The pass is a full screen quad multiplied onto the world (blending, no copy of the image) after the objects and
/// before the passes of the world look: in sRGB the factor (1 - strength * shadow)^(1 / 2.2), close to darkening in
/// linear light.
///
/// Display only: no game state, only while the world look with its mask pass is shown and the
/// switch (setting "object_shadow") is on; it switches the G-buffer on with it. Without it, nothing changes.
namespace graphicsMod::objectShadow {

/// Setting "object_shadow": 0 off (default), 1 to 3 the strength 0.25, 0.4, 0.55 (darkening in linear light at full
/// shadow)
constexpr unsigned MAX_LEVEL = 3;
void setLevel(unsigned level);
unsigned getLevel();
/// Strength of a level (0 for level 0)
float getStrength(unsigned level);

/// Parameters of the ray (as upscaler/gbuffer.raymarch, world pixels of height)
constexpr unsigned STEPS = 12;
constexpr float T_MAX = 72.f;
constexpr float THICKNESS = 24.f;
/// Width of the soft edge of the occlusion: SOFT + SOFT_T * t (penumbra grows with the distance)
constexpr float SOFT = 2.f;
constexpr float SOFT_T = 0.08f;

/// True if the next frame wants the pass: switched on and the G-buffer can be drawn
bool isWanted();

/// Offset in screen pixels (x right, y down) of step k (1..STEPS) for screenPerWorld screen pixels per world pixel:
/// the ray position rounded to the nearest pixel (shift invariant for whole pixel shifts of the view)
Point<int> stepOffset(unsigned k, float screenPerWorld);
/// Occlusion 0..1 of a ray at height rayHeight (world pixels) by a caster of height casterHeight at distance t
float occlusion(float casterHeight, float rayHeight, float t);

/// State of the last frame
struct Stats
{
    /// The pass ran in the last frame drawn with the look
    bool shown = false;
    float strength = 0.f;
    unsigned margin = 0;
};

/// The pass with its program, created on first use. The world look owns it and releases it with its GL context.
class Pass
{
public:
    Pass();
    ~Pass();
    Pass(const Pass&) = delete;
    Pass& operator=(const Pass&) = delete;

    /// worldLook::DrawScope::finish: multiplies the shadows onto the world just drawn into the bound framebuffer. The
    /// G-buffer must come from the mask pass of the same frame, maskTexture is the mask of the look (layers, player
    /// colors), width and height the size of the world (viewport at 0, 0), keep the share of the strength kept far
    /// out (frame::FrameContext::farViewKeep). Does nothing if switched off or unavailable.
    void apply(unsigned maskTexture, unsigned width, unsigned height, float keep);
    /// Deletes the program (only forgets it if its context is gone). The next apply creates it again, a program that
    /// failed is tried again.
    void release() noexcept;
    const Stats& getStats() const { return stats_; }
    /// Last error (empty: none); after an error the switch stays without effect
    const char* getError() const { return error_.c_str(); }

    /// GL objects of the pass (defined in the source)
    struct Gl;

private:
    std::unique_ptr<Gl> gl_;
    Stats stats_;
    std::string error_;
};

} // namespace graphicsMod::objectShadow
