// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewMilitary.h"
#include <algorithm>
#include <cmath>

namespace graphicsMod::farView {

float getMilitaryStrength(const std::array<unsigned, NUM_RANKS>& soldiersByRank)
{
    float sum = 0.f;
    for(unsigned rank = 0; rank < NUM_RANKS; rank++)
        sum += RANK_WEIGHT[rank] * static_cast<float>(soldiersByRank[rank]);
    return std::sqrt(std::min(sum / FULL_STRENGTH, 1.f));
}

std::vector<Spot> MilitaryRenderer::getSpots(const BuildingFacts& building) const
{
    std::vector<Spot> spots;
    if(building.kind != BuildingFacts::Kind::Military)
        return spots;
    const float centreY = building.y - BUILDING_CENTRE_UP;
    const float strength = getMilitaryStrength(building.soldiersByRank);
    if(strength > 0.f)
        spots.push_back(Spot{building.x, centreY, heatRadiusNodes_ * NODE_WIDTH, strength * opacity_, building.color});
    spots.push_back(Spot{building.x, centreY, COIN_MARK_RADIUS, building.coinsAccepted ? 1.f : 0.5f,
                         building.coinsAccepted ? COIN_ON_COLOR : COIN_OFF_COLOR});
    return spots;
}

} // namespace graphicsMod::farView
