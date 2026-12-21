// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewChain.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewEconomy.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewWorkshopChain.h"
#include "helpers/containerUtils.h"
#include "gameData/ShieldConsts.h"
#include <algorithm>
#include <iterator>

namespace graphicsMod::farView::chain {

namespace {
    Tab tab_ = Tab::Goods;

    void addOnce(std::vector<GoodType>& goods, const GoodType good)
    {
        if(!helpers::contains(goods, good))
            goods.push_back(good);
    }
} // namespace

Tab getTab()
{
    return tab_;
}

void setTab(const Tab tab)
{
    tab_ = tab;
}

Choice getChoice(const Tab tab)
{
    switch(tab)
    {
        case Tab::Goods: return Choice{goods::getGoods(), {}, true};
        case Tab::Workshops:
        {
            Choice choice{{}, getChosenWorkshops(), false};
            for(const BuildingType type : choice.middle)
            {
                for(const GoodType good : workshopChain::getOutputs(type))
                    addOnce(choice.goods, good);
            }
            return choice;
        }
    }
    RTTR_Assert(false);
    return Choice{};
}

Choice getChoice()
{
    return getChoice(tab_);
}

goods::Depth getDepth()
{
    return goods::getParams().depth;
}

goods::PlaceTable getPlaces(const Choice& choice, const goods::Depth depth,
                            const std::function<bool(BuildingType)>& has)
{
    goods::PlaceTable places;
    for(const GoodType good : choice.goods)
        goods::mergePlaces(places, goods::getChainPlaces(good, depth, has, choice.middle));
    for(const BuildingType type : choice.middle)
        places[type] = goods::ChainPlace{ChainRole::Producer, type, 0};
    return places;
}

std::vector<goods::ChainPlace> getTypes(const Choice& choice, const goods::Depth depth)
{
    const goods::PlaceTable places = getPlaces(choice, depth, [](BuildingType) { return true; });
    std::vector<goods::ChainPlace> types;
    std::copy_if(places.begin(), places.end(), std::back_inserter(types),
                 [](const goods::ChainPlace& place) { return place.role != ChainRole::None; });
    std::stable_sort(types.begin(), types.end(),
                     [](const goods::ChainPlace& lhs, const goods::ChainPlace& rhs) { return lhs.stage < rhs.stage; });
    return types;
}

std::vector<BuildingType> getMiddleTypes(const Choice& choice)
{
    if(!choice.middle.empty())
        return choice.middle;
    std::vector<BuildingType> types;
    for(const GoodType good : choice.goods)
    {
        for(const BuildingType type : workshopChain::getProducers(good))
        {
            if(!helpers::contains(types, type))
                types.push_back(type);
        }
    }
    return types;
}

std::vector<GoodType> getLitGoods()
{
    switch(tab_)
    {
        case Tab::Goods: return goods::getGoods();
        case Tab::Workshops:
        {
            std::vector<GoodType> lit;
            for(const BuildingType type : getChosenWorkshops())
            {
                for(const GoodType good : workshopChain::getInputs(type))
                    addOnce(lit, good);
                for(const GoodType good : workshopChain::getOutputs(type))
                    addOnce(lit, good);
            }
            return lit;
        }
    }
    RTTR_Assert(false);
    return {};
}

bool isLitGood(const GoodType good)
{
    if(tab_ == Tab::Goods)
        return goods::isChosen(good);
    return helpers::contains(getLitGoods(), convertShields(good));
}

bool isLit(const unsigned viewerId, const unsigned ownerId, const std::optional<GoodType> good)
{
    return good && isOwnLand(viewerId, ownerId + 1u) && isLitGood(*good);
}

void leave()
{
    setAllProductivity(true);
    if(getChoice().isEmpty())
        tab_ = Tab::Goods;
}

void reset()
{
    goods::resetChoice();
    clearChosenWorkshops();
    leave();
}

} // namespace graphicsMod::farView::chain
