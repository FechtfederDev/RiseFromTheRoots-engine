// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewRenderer.h"
#include <algorithm>
#include <cmath>

namespace graphicsMod::farView {

namespace {
    /// The phase as the fraction of the radius stays below a whole pixel
    constexpr float PHASE_SHARE = 0.999f;
} // namespace

float packRadiusAndPhase(const float radiusPx, const float phase)
{
    return std::floor(radiusPx) + (std::clamp(phase, 0.f, 1.f) * PHASE_SHARE);
}

} // namespace graphicsMod::farView
