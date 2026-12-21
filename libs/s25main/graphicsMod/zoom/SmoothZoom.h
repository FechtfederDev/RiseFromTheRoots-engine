// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <optional>

/// Smooth zoom with the mouse wheel (graphics mod): a tick of the wheel multiplies the target zoom by a base step,
/// ticks that follow each other quickly in the same direction grow the step softly up to a largest step, so a fast
/// turn of the wheel crosses the whole range in a few ticks while a single tick stays small. A change of the direction
/// or a pause starts again with the base step; events of the wheel at once are one tick. In the near zoom a single tick
/// is smaller (a share of the base step at NEAR_ZOOM), so the first tick of a move there starts gently. Single ticks
/// are symmetric: a tick in and a tick out cancel. Only a single tick that lands close to 100 % snaps to it, scrolling
/// through does not. The gaps between the ticks are those of the events where the video driver tells their time (on
/// Wayland the time of the compositor), not those of the frames in which the game reads them.
///
/// The view glides to the target in the logarithm of the zoom over the real time of the frames, so the glide looks the
/// same at every zoom and every frame rate, without jumps and without overshooting: either exponentially (it sets off
/// at once) or eased (it sets off softly and keeps its speed from one target to the next). It glides to every target
/// of the view, also to the zoom levels of the keys.
///
/// Display only: the zoom is not part of the game state. Only while the switch (setting "smooth_zoom") is on and the
/// new look is shown; otherwise the view zooms as the original. With reproducible frames (devConfig::isReproducible)
/// every frame counts as one at the nominal rate and every tick as a single one, so a capture shows the same zoom.
namespace graphicsMod::smoothZoom {

/// Steps of the wheel and the glide of the view
struct Params
{
    /// Relative step of a single tick up to 100 % (0.07: 7 % more or less zoom)
    float baseStep = 0.f;
    /// Largest relative step of quick ticks (equal to baseStep: no speed-up)
    float maxStep = 0.f;
    /// Share of the base step left to a single tick at NEAR_ZOOM and beyond (1: the same step at every zoom)
    float nearStepShare = 1.f;
    /// Time in which the view covers half of its way to the target (in the logarithm of the zoom)
    double halfLifeS = 0.;
    /// The glide sets off softly instead of at once
    bool isEased = false;
};

/// Highest stage of the settings "smooth_zoom_step", "smooth_zoom_speedup", "smooth_zoom_glide", "smooth_zoom_near"
/// and "smooth_zoom_ease"
constexpr unsigned MAX_STEP_LEVEL = 4;
constexpr unsigned MAX_SPEEDUP_LEVEL = 3;
constexpr unsigned MAX_GLIDE_LEVEL = 3;
constexpr unsigned MAX_NEAR_LEVEL = 3;
constexpr unsigned MAX_EASE_LEVEL = 1;
/// Stages of the settings, in their order
struct Levels
{
    unsigned step = 0;
    unsigned speedup = 0;
    unsigned glide = 0;
    unsigned nearZoom = 0;
    unsigned ease = 0;
};
/// Steps for the stages of the settings (levels beyond the highest one are clamped)
Params getParams(const Levels& levels);
/// The same from the register
Params getParams();

/// Ticks closer than this follow each other quickly (seconds): the step grows
constexpr double QUICK_TICK_S = 0.2;
/// Events of the wheel in the same direction closer than this to the first one are one tick (seconds, less than a
/// frame at 60 frames per second): some input layers send a press of a button bound to the wheel or a notch of a high
/// resolution wheel as several events at once
constexpr double SAME_TICK_S = 0.012;
/// Quick ticks after the first one until the step is the largest one
constexpr unsigned RAMP_TICKS = 5;
/// Zoom from which a single tick has the near share of the base step; from 100 % to it the step shrinks evenly in the
/// logarithm of the zoom (the largest zoom of the game)
constexpr float NEAR_ZOOM = 3.f;

/// The ticks of the wheel: the step of the next tick from the ticks before it
class WheelMomentum
{
public:
    /// Target zoom after an event of the wheel at timeS (seconds of a steady clock) from target, clamped to [minZoom,
    /// maxZoom]; target itself for a further event of the same tick
    float tick(float target, bool zoomIn, double timeS, const Params& params, float minZoom, float maxZoom);
    /// Ticks before the last one in its quick run (0: the last tick was a single one)
    unsigned getRun() const { return run_; }
    /// Forget the ticks: the next one is a single one
    void reset();

private:
    std::optional<double> lastTickS_;
    bool lastZoomIn_ = false;
    unsigned run_ = 0;
};

/// Zoom after an exponential glide of dtS seconds from current towards target (both > 0); exactly target once it is
/// closer than END_LOG_DIFF in the logarithm of the zoom
float glide(float current, float target, double dtS, double halfLifeS);
/// Remaining difference in the logarithm of the zoom at which the glide ends on the target (0.02 %: far below a pixel
/// of a 4K view)
constexpr float END_LOG_DIFF = 0.0002f;
/// Frame time assumed with reproducible frames and after a pause of the glide longer than MAX_FRAME_S
constexpr double NOMINAL_FRAME_S = 1. / 60.;
constexpr double MAX_FRAME_S = 0.1;

/// Eased glide: critically damped in the logarithm of the zoom. From rest it covers half of the way in one half life
/// like the exponential glide, but sets off softly, ends without overshooting and follows a moving target closer.
class EasedGlide
{
public:
    /// Zoom after dtS seconds from current towards target (both > 0); keeps the speed if current is the zoom it gave
    /// last, else starts at rest; exactly target once it is closer than END_LOG_DIFF or would pass it
    float next(float current, float target, double dtS, double halfLifeS);
    /// Stop: the next glide starts at rest
    void reset();

private:
    float arrive(float target);

    std::optional<float> lastZoom_;
    /// Speed of the zoom in its logarithm per second
    double speed_ = 0.;
};

/// True if the wheel and the view zoom smoothly now: switched on and the new look shown
bool isActive();
/// dskGameInterface::wheelZoom: the target after an event of the wheel at eventTimeMs (milliseconds of the clock of the
/// video driver, MouseCoords::time; 0: unknown, then the time of the call counts), nothing if not active (the original
/// step then). The time of the event keeps the gaps between ticks that the game reads together in one frame.
std::optional<float> getWheelTarget(float target, bool zoomIn, float minZoom, float maxZoom, unsigned eventTimeMs = 0);
/// GameWorldView::setNextZoomFactor: the zoom of this frame on the way from current to target, nothing if not
/// active (the original animation then)
std::optional<float> getNextZoom(float current, float target);

} // namespace graphicsMod::smoothZoom
