// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewEconomy.h"
#include "RTTR_Assert.h"
#include "graphicsMod/farview/FarViewMilitary.h"
#include "helpers/containerUtils.h"
#include "ingameWindows/iwBuildingProductivities.h"
#include <algorithm>
#include <cmath>

namespace graphicsMod::farView {

unsigned getProductivityColor(const unsigned productivity)
{
    constexpr unsigned MAX_PER_CENT = 100;
    const float share = static_cast<float>(std::min(productivity, MAX_PER_CENT)) / static_cast<float>(MAX_PER_CENT);
    unsigned color = 0xFF000000;
    for(unsigned shift = 0; shift <= 16; shift += 8)
    {
        const auto bad = static_cast<float>((PRODUCTIVITY_BAD_COLOR >> shift) & 0xFF);
        const auto good = static_cast<float>((PRODUCTIVITY_GOOD_COLOR >> shift) & 0xFF);
        color |= static_cast<unsigned>(std::lround(bad + (good - bad) * share)) << shift;
    }
    return color;
}

bool isWorkshop(const BuildingType type)
{
    const auto& types = iwBuildingProductivities::allIcons;
    return std::find(types.begin(), types.end(), type) != types.end();
}

namespace {
    std::vector<BuildingType>& chosenWorkshops()
    {
        static std::vector<BuildingType> chosen;
        return chosen;
    }
} // namespace

const std::vector<BuildingType>& getChosenWorkshops()
{
    return chosenWorkshops();
}

bool hasChosenWorkshops()
{
    return !chosenWorkshops().empty();
}

bool isChosenWorkshop(const BuildingType type)
{
    return helpers::contains(chosenWorkshops(), type);
}

void chooseWorkshop(const BuildingType type)
{
    RTTR_Assert(isWorkshop(type));
    std::vector<BuildingType>& chosen = chosenWorkshops();
    const auto it = std::find(chosen.begin(), chosen.end(), type);
    if(it == chosen.end())
        chosen.push_back(type);
    else
        chosen.erase(it);
}

void clearChosenWorkshops()
{
    chosenWorkshops().clear();
}

bool isHighlightedWorkshop(const BuildingType type)
{
    return isWorkshop(type) && (!hasChosenWorkshops() || isChosenWorkshop(type));
}

bool hasProductivitySpot(const BuildingType type)
{
    return !hasChosenWorkshops() || isChosenWorkshop(type);
}

std::vector<Spot> EconomyRenderer::getSpots(const BuildingFacts& building) const
{
    if(building.kind != BuildingFacts::Kind::Production)
        return {};
    return {Spot{building.x, building.y - BUILDING_CENTRE_UP, spotRadiusNodes_ * NODE_WIDTH, opacity_,
                 getProductivityColor(building.productivity)}};
}

} // namespace graphicsMod::farView
