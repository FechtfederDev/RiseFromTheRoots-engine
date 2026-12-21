// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/zoom/SmoothZoom.h"
#include <optional>

struct KeyEvent;

/// Zoom while a key is held (graphics mod): Page Up zooms in, Page Down out. A press zooms by a single tick of the
/// smooth wheel zoom (graphicsMod::smoothZoom), so a tap of the key is a small step. Held longer than HOLD_DELAY_S,
/// the target zoom moves on steadily, slowly at first and then faster, until the key is released. The view glides
/// after the target and so comes to rest softly after the release. Buttons of a controller bound to these keys (the
/// shoulder buttons of a handheld) zoom the same way.
///
/// Display only: the zoom is not part of the game state. Only while the switch (setting "hold_zoom") is on and the new
/// look is shown; otherwise the keys do nothing, as in the original. With reproducible frames
/// (devConfig::isReproducible) every frame counts as one at the nominal rate.
namespace graphicsMod::holdZoom {

/// Speed of the zoom while a key is held, in the logarithm of the zoom per second
struct Params
{
    /// Speed when the steady zoom starts
    double slowSpeed = 0.;
    /// Speed after RAMP_S of steady zoom
    double fastSpeed = 0.;
};

/// Highest stage of the setting "hold_zoom_speed"
constexpr unsigned MAX_SPEED_LEVEL = 3;

/// Speeds for a stage of the setting (levels beyond the highest one are clamped)
Params getParams(unsigned speedLevel);
/// The same from the register
Params getParams();

/// Time a key is held before the steady zoom starts (seconds): shorter is a tap
constexpr double HOLD_DELAY_S = 0.25;
/// Time in which the steady zoom grows softly from its slow to its fast speed (seconds)
constexpr double RAMP_S = 1.;
/// Without a frame for this long the held key counts as released (seconds): its release went to another desktop
constexpr double STALE_S = 1.;

/// Distance in the logarithm of the zoom the steady zoom covers after the key is held for heldS seconds (without the
/// step of the press)
double getHeldDistance(double heldS, const Params& params);

/// The zoom key held now: the target from the press, the time it is held and its release
class ZoomKey
{
public:
    /// Target zoom after a press in the direction zoomIn from target: a single tick of the wheel, clamped to [minZoom,
    /// maxZoom]. A repeated press of the key held already (repeat of the keyboard) changes nothing.
    float press(float target, bool zoomIn, const smoothZoom::Params& tick, float minZoom, float maxZoom);
    /// Target zoom after the key is held dtS seconds more, clamped to [minZoom, maxZoom]; nothing if no key is held
    std::optional<float> hold(float target, double dtS, const Params& params, float minZoom, float maxZoom);
    /// The key of this direction is released; one of the other direction stays held
    void release(bool zoomIn);
    /// No key is held
    void reset();
    bool isHeld() const { return heldZoomIn_.has_value(); }

private:
    std::optional<bool> heldZoomIn_;
    double heldS_ = 0.;
};

/// True if the keys zoom now: switched on and the new look shown
bool isActive();
/// dskGameInterface::msgKeyDown: the target after a press of a zoom key, nothing for other keys or if not active (the
/// key goes on to the game then)
std::optional<float> onKeyDown(const KeyEvent& ke, float target, float minZoom, float maxZoom);
/// dskGameInterface::msgKeyUp: release of a key, true if it is a zoom key and the keys zoom
bool onKeyUp(const KeyEvent& ke);
/// dskGameInterface: the target of this frame while a zoom key is held, nothing otherwise
std::optional<float> getHeldTarget(float target, float minZoom, float maxZoom);

} // namespace graphicsMod::holdZoom
