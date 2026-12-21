// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/farview/FarViewRenderer.h"

/// The pulse of the reach of a catapult in the military view as a plan (register far_view_military_pulse_percent):
/// instead of the strong rim of a front line the reach is a faint line, a pulse of light runs out from the catapult,
/// flares up at the rim, dies away there, and the next one starts (FarViewReachPulse.glsl).
///
/// Display only: the pulses run with the time of the overlay. All catapults of the viewer pulse together, so one pulse
/// comes in a loop however many there are.
namespace graphicsMod::farView::reachPulse {

/// The strength of a pulse travels as whole percent in a spot, the phase as the fraction (FV_PULSE_WHOLE)
constexpr float STRENGTH_STEPS = 100.f;

/// The values of the settings in their units
struct Params
{
    float strength = 0.f;    ///< "far_view_military_pulse_percent" as a share (0 none, up to 2)
    float loopSeconds = 1.f; ///< seconds from one pulse to the next
};
Params getParams();

/// The reach is drawn as a pulse: a rim (militaryPlan::Params::hasBandRim) with a strength of the pulse
bool isShown(const Params& params, bool hasBandRim);

/// The phase of the pulses at seconds of the overlay (overlay::getSeconds): 0 to 1, 0 when they leave the catapults
float getPhase(const Params& params, double seconds);

/// The strength of the pulse in whole steps of STRENGTH_STEPS with the phase as the fraction
float packStrengthAndPhase(float strength, float phase);

/// The reach of a catapult at (x, y) with its pulse: reachNodes as for the band, the colour that of the band
/// (SpotKind::BandPulse)
Spot getSpot(const Params& params, float x, float y, float reachNodes, float phase, unsigned color);

} // namespace graphicsMod::farView::reachPulse
