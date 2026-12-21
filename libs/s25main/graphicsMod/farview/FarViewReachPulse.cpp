// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewReachPulse.h"
#include "RTTR_Assert.h"
#include "graphicsMod/Register.h"
#include <cmath>

namespace graphicsMod::farView::reachPulse {

namespace {
    /// Seconds from one pulse to the next: calm on the map, yet a glance at it soon catches one
    constexpr float LOOP_SECONDS = 4.f;
} // namespace

Params getParams()
{
    return Params{static_cast<float>(reg::value(reg::Key::far_view_military_pulse_percent)) / STRENGTH_STEPS,
                  LOOP_SECONDS};
}

bool isShown(const Params& params, const bool hasBandRim)
{
    return hasBandRim && params.strength > 0.f;
}

float getPhase(const Params& params, const double seconds)
{
    RTTR_Assert(params.loopSeconds > 0.f);
    const double loops = seconds / params.loopSeconds;
    return static_cast<float>(loops - std::floor(loops));
}

float packStrengthAndPhase(const float strength, const float phase)
{
    RTTR_Assert(strength >= 0.f);
    // (packed as the radius of a circle with the phase of its pulse)
    return packRadiusAndPhase(std::round(strength * STRENGTH_STEPS), phase);
}

Spot getSpot(const Params& params, const float x, const float y, const float reachNodes, const float phase,
             const unsigned color)
{
    return Spot{x, y, reachNodes, packStrengthAndPhase(params.strength, phase), color, SpotKind::BandPulse};
}

} // namespace graphicsMod::farView::reachPulse
