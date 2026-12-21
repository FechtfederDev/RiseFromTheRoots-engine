// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/farview/FarViewRenderer.h"

namespace graphicsMod::farView {

/// Weight of a soldier of a rank (0 private to 4 general) in the strength of a building
constexpr std::array<float, NUM_RANKS> RANK_WEIGHT = {1.f, 2.f, 3.f, 4.f, 6.f};
/// Weighted soldiers of a building with the full strength: 6 generals
constexpr float FULL_STRENGTH = 36.f;
/// Height of the centre of a building above its foot in world pixels
constexpr float BUILDING_CENTRE_UP = 20.f;

/// Strength of the soldiers of a building from 0 to 1: their weights by rank added, relative to FULL_STRENGTH, the
/// square root of it so a few soldiers still show (a fortress full of generals is the strongest)
float getMilitaryStrength(const std::array<unsigned, NUM_RANKS>& soldiersByRank);

} // namespace graphicsMod::farView
