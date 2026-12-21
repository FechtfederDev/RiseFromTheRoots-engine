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
    if(look_ == MilitaryLook::Tint)
    {
        if(strength > 0.f)
            spots.push_back(
              Spot{building.x, centreY, heatRadiusNodes_ * NODE_WIDTH, strength * opacity_, building.color});
    } else
    {
        // The size is the reach of the land of the type, never the number of soldiers: a fortress with one soldier
        // holds all of its land. The strength only gives the colour (Aura) or the number of lines.
        spots.push_back(Spot{building.x, building.y, static_cast<float>(building.reachNodes), strength, 0u,
                             look_ == MilitaryLook::Aura ? SpotKind::Aura : SpotKind::Lines});
    }
    spots.push_back(Spot{building.x, centreY, COIN_MARK_RADIUS, building.coinsAccepted ? 1.f : 0.5f,
                         building.coinsAccepted ? COIN_ON_COLOR : COIN_OFF_COLOR, SpotKind::Mark});
    return spots;
}

} // namespace graphicsMod::farView
