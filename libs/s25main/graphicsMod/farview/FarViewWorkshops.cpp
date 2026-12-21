// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewWorkshops.h"
#include "RTTR_Assert.h"
#include "buildings/nobUsual.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/farview/FarViewOverlay.h"
#include <algorithm>
#include <cmath>

namespace graphicsMod::farView::workshops {

namespace {
    constexpr unsigned FULL_PRODUCTIVITY = 100;
    /// Below this share of the productivity the pulse runs no slower: a workshop working a tenth pulses ten times
    /// slower than one working fully, and so faintly that it seems to stand still
    constexpr double SLOWEST_TEMPO_SHARE = 0.1;
    /// A workshop not asked for this many seconds is forgotten (it is gone or out of the view): back in the view it
    /// starts again at the phase of its id
    constexpr double FORGET_AFTER_S = 2.0;
    /// A step of the time longer than this (the game loaded, the time running backwards) moves no pulse on
    constexpr double LONGEST_STEP_S = 1.0;
    /// The fraction of the golden ratio: the start phases of the ids spread evenly over the cycle
    constexpr double GOLDEN_FRACTION = 0.6180339887498949;

    double getProductivityShare(const unsigned productivity)
    {
        return static_cast<double>(std::min(productivity, FULL_PRODUCTIVITY)) / static_cast<double>(FULL_PRODUCTIVITY);
    }

    PulseClock& clock()
    {
        static PulseClock pulses;
        return pulses;
    }
} // namespace

PulseParams getPulseParams()
{
    return PulseParams{static_cast<float>(reg::value(reg::Key::far_view_workshop_pulse_percent)) / 100.f,
                       static_cast<float>(reg::value(reg::Key::far_view_workshop_pulse_period_s))};
}

double getPeriod(const PulseParams& params, const unsigned productivity)
{
    return static_cast<double>(params.periodS) / std::max(getProductivityShare(productivity), SLOWEST_TEMPO_SHARE);
}

float getLevel(const double phase, const unsigned productivity)
{
    return static_cast<float>(getProductivityShare(productivity) * (0.5 - 0.5 * std::cos(math::TWO_PI * phase)));
}

double PulseClock::getPhase(const unsigned objId, const double periodS, const double seconds)
{
    RTTR_Assert(periodS > 0.);
    const auto it = phases_.find(objId);
    if(it == phases_.end())
    {
        const double start = std::fmod(objId * GOLDEN_FRACTION, 1.);
        phases_.emplace(objId, Phase{start, seconds});
        return start;
    }
    Phase& phase = it->second;
    const double step = seconds - phase.seconds;
    if(step > 0. && step <= LONGEST_STEP_S)
        phase.cycles = std::fmod(phase.cycles + step / periodS, 1.);
    phase.seconds = seconds;
    return phase.cycles;
}

void PulseClock::forget(const double seconds)
{
    for(auto it = phases_.begin(); it != phases_.end();)
    {
        if(std::abs(seconds - it->second.seconds) > FORGET_AFTER_S)
            it = phases_.erase(it);
        else
            ++it;
    }
}

void beginFrame()
{
    clock().forget(overlay::getSeconds());
}

float getPulseLevel(const nobUsual& building)
{
    const PulseParams params = getPulseParams();
    if(params.share <= 0.f)
        return 0.f;
    const unsigned productivity = building.getProductivity();
    const double phase = clock().getPhase(building.getObjId(), getPeriod(params, productivity), overlay::getSeconds());
    return getLevel(phase, productivity);
}

} // namespace graphicsMod::farView::workshops
