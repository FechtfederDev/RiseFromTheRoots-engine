// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <map>

class nobUsual;

/// The workshops view as a plan as a workshop: the highlighted workshops pulse by their productivity. Display only: it
/// reads the productivity of the own workshops the view highlights and nothing else.
namespace graphicsMod::farView::workshops {

/// The values of the settings in their units
struct PulseParams
{
    float share;   ///< "far_view_workshop_pulse_percent" as a share: the lift of the brightness at full productivity
    float periodS; ///< "far_view_workshop_pulse_period_s": seconds of a pulse at full productivity
};
PulseParams getPulseParams();

/// Seconds of a pulse of a workshop of this productivity (per cent): the period at full productivity, as much longer as
/// it works less, at most the period of a tenth of the productivity
double getPeriod(const PulseParams& params, unsigned productivity);

/// The level of the pulse of a workshop of this productivity (per cent) at its phase (cycles): it rises smoothly from 0
/// at the start of a cycle to the share of the productivity in its middle and falls again. Above 100 per cent as 100.
float getLevel(double phase, unsigned productivity);

/// The phases of the pulses of the workshops, each running on by its own period: a change of the productivity changes
/// the speed of a pulse, never its phase (no jump of the brightness)
class PulseClock
{
public:
    /// The phase (cycles, 0 to 1) of the workshop with this id at seconds, run on from the last call by the period of
    /// its productivity. A workshop not seen before starts at a phase of its id, so that neighbours do not pulse in
    /// step.
    double getPhase(unsigned objId, double periodS, double seconds);
    /// Forgets the workshops not asked for since a while before seconds (gone or out of the view)
    void forget(double seconds);
    size_t size() const { return phases_.size(); }

private:
    struct Phase
    {
        double cycles;
        double seconds;
    };
    std::map<unsigned, Phase> phases_;
};

/// A new frame of the objects starts
void beginFrame();

/// The level of the pulse of a highlighted workshop as it is drawn now: its productivity and the time of the views
/// (overlay::getSeconds), 0 without the pulse (setting 0)
float getPulseLevel(const nobUsual& building);

} // namespace graphicsMod::farView::workshops
