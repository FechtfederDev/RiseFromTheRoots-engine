// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewWorkshopChain.h"
#include "graphicsMod/farview/FarViewGoods.h"
#include "helpers/EnumRange.h"

namespace graphicsMod::farView::workshopChain {

namespace {
    /// Depth of the chain of a good in which a building needs a good straight on
    constexpr goods::Depth DIRECT{0, 1};
} // namespace

std::vector<GoodType> getInputs(const BuildingType type)
{
    std::vector<GoodType> inputs;
    for(const GoodType good : goods::GOODS)
    {
        const goods::ChainPlace place = goods::getPlace(good, type, DIRECT);
        if(place.role == ChainRole::Consumer && place.stage == 1)
            inputs.push_back(good);
    }
    return inputs;
}

std::vector<GoodType> getOutputs(const BuildingType type)
{
    std::vector<GoodType> outputs;
    for(const GoodType good : goods::GOODS)
    {
        if(goods::getPlace(good, type, DIRECT).role == ChainRole::Producer)
            outputs.push_back(good);
    }
    return outputs;
}

std::vector<BuildingType> getProducers(const GoodType good)
{
    std::vector<BuildingType> types;
    for(const BuildingType type : helpers::EnumRange<BuildingType>{})
    {
        if(goods::getPlace(good, type, DIRECT).role == ChainRole::Producer)
            types.push_back(type);
    }
    return types;
}

std::vector<BuildingType> getConsumers(const GoodType good)
{
    std::vector<BuildingType> types;
    for(const BuildingType type : helpers::EnumRange<BuildingType>{})
    {
        const goods::ChainPlace place = goods::getPlace(good, type, DIRECT);
        if(place.role == ChainRole::Consumer && place.stage == 1)
            types.push_back(type);
    }
    return types;
}

} // namespace graphicsMod::farView::workshopChain
