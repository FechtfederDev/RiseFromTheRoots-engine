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
/// Radius of the mark of the coins in world pixels
constexpr float COIN_MARK_RADIUS = 9.f;
/// Colours of the mark of the coins: accepted (gold), not accepted (grey)
constexpr unsigned COIN_ON_COLOR = 0xFFE2B45E;
constexpr unsigned COIN_OFF_COLOR = 0xFF8A8F94;
/// Height of the centre of a building above its foot in world pixels
constexpr float BUILDING_CENTRE_UP = 20.f;

/// Strength of the soldiers of a building from 0 to 1: their weights by rank added, relative to FULL_STRENGTH, the
/// square root of it so a few soldiers still show (a fortress full of generals is the strongest)
float getMilitaryStrength(const std::array<unsigned, NUM_RANKS>& soldiersByRank);

/// How the military view shows the strength (register far_view_military_look)
enum class MilitaryLook : unsigned
{
    Tint,  ///< a soft spot in the colour of the owner (as the first prototype, now on the ground only)
    Lines, ///< lines of the strength like contour lines, one per step, the outermost at the reach of the land
    Aura   ///< an aura the size of the reach of the land, its colour the glow of the strength, a bright edge
};
constexpr unsigned NUM_MILITARY_LOOKS = 3;

/// The military view: a heat spot of the strength under every military building in the colour of its owner, a small
/// mark for its coins
class MilitaryRenderer final : public Renderer
{
public:
    /// radius of the heat in nodes, opacity from 0 to 1, the look of the strength
    MilitaryRenderer(float heatRadiusNodes, float opacity, MilitaryLook look = MilitaryLook::Tint)
        : heatRadiusNodes_(heatRadiusNodes), opacity_(opacity), look_(look)
    {}
    std::vector<Spot> getSpots(const BuildingFacts& building) const override;

private:
    float heatRadiusNodes_, opacity_;
    MilitaryLook look_;
};

} // namespace graphicsMod::farView
