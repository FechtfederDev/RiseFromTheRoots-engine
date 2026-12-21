// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewWareTraffic.h"
#include "EventManager.h"
#include "RTTR_Assert.h"
#include "RoadSegment.h"
#include "Ware.h"
#include "figures/nofCarrier.h"
#include "graphicsMod/roadtraffic/RoadTraffic.h"
#include "helpers/containerUtils.h"
#include "world/GameWorldBase.h"
#include "nodeObjs/noRoadNode.h"
#include "gameData/ShieldConsts.h"
#include <algorithm>
#include <cmath>

namespace graphicsMod::farView::wareTraffic {

namespace {
    /// Smoothed weight of the busiest road of a chain below which the chain carries next to nothing: a carrier that
    /// carries one of the goods a twentieth of the time
    constexpr float MIN_BUSIEST = 0.05f;
    /// Game frames without a frame of the chain after which its traffic is weighed anew: the view was left for a while,
    /// what the roads carried meanwhile is not known
    constexpr unsigned MAX_PAUSE_GF = 2 * static_cast<unsigned>(roadTraffic::TIME_CONSTANT_GF);

    /// The road now, nullptr if it is gone
    const RoadSegment* findRoad(const GameWorldBase& world, const RoadStart& start)
    {
        const auto* node = world.getSpecObj<noRoadNode>(start.pt);
        return node ? node->getRoute(start.dir) : nullptr;
    }
} // namespace

unsigned getNumCarrying(const RoadSegment& road, const std::vector<GoodType>& goods)
{
    unsigned num = 0;
    for(unsigned char i = 0; i < 2; i++)
    {
        const nofCarrier* carrier = road.getCarrier(i);
        const Ware* ware = carrier ? carrier->getCarriedWare() : nullptr;
        if(ware && helpers::contains(goods, convertShields(ware->type)))
            num++;
    }
    return num;
}

float getShare(const float weight, const float busiest)
{
    return std::clamp(weight / std::max(busiest, MIN_BUSIEST), 0.f, 1.f);
}

float getCertainty(const unsigned chosenGF, const unsigned gf)
{
    if(gf <= chosenGF)
        return 0.f;
    return 1.f - std::exp(-static_cast<float>(gf - chosenGF) / roadTraffic::TIME_CONSTANT_GF);
}

FrameShares::FrameShares(const GameWorldBase& world, const std::vector<GoodType>& goods,
                         const std::vector<RoadStart>& roads, History& history)
{
    const unsigned gf = world.getEvMgr().getCurrentGF();
    if(history.world != &world || history.goods != goods || gf < history.gf || gf > history.gf + MAX_PAUSE_GF)
    {
        history.weights.clear();
        history.world = &world;
        history.goods = goods;
        history.chosenGF = gf;
    }
    history.gf = gf;
    shares_.assign(roads.size(), 0.f);
    float busiest = 0.f;
    for(size_t i = 0; i < roads.size(); i++)
    {
        const RoadSegment* road = findRoad(world, roads[i]);
        if(!road)
            continue;
        // (a road starts without traffic: what it carried before it was weighed is not known)
        const unsigned id = road->getObjId();
        if(!history.weights.hasRoad(id))
            history.weights.update(id, 0.f, gf);
        shares_[i] = history.weights.update(id, static_cast<float>(getNumCarrying(*road, goods)), gf);
        busiest = std::max(busiest, shares_[i]);
    }
    for(float& share : shares_)
        share = wareTraffic::getShare(share, busiest);
    certainty_ = wareTraffic::getCertainty(history.chosenGF, gf);
}

float FrameShares::getShare(const size_t road) const
{
    RTTR_Assert(road < shares_.size());
    return shares_[road];
}

} // namespace graphicsMod::farView::wareTraffic
