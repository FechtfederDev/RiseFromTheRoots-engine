// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewGame.h"
#include "GamePlayer.h"
#include "buildings/noBaseBuilding.h"
#include "buildings/nobMilitary.h"
#include "buildings/nobUsual.h"
#include "figures/nofPassiveSoldier.h"
#include "graphicsMod/farview/FarViewBlueprint.h"
#include "graphicsMod/farview/FarViewOverlay.h"
#include "graphicsMod/farview/FarViewRenderer.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/maplook/MapLook.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include "nodeObjs/noBase.h"
#include "gameTypes/GO_Type.h"
#include <algorithm>

namespace graphicsMod::farView {

namespace {
    BuildingFacts getMilitaryFacts(const nobMilitary& building)
    {
        BuildingFacts facts;
        facts.kind = BuildingFacts::Kind::Military;
        for(const nofPassiveSoldier& soldier : building.getTroops())
            facts.soldiersByRank[std::min<unsigned>(soldier.getRank(), NUM_RANKS - 1)]++;
        facts.coinsAccepted = !building.isGoldDisabled();
        facts.reachNodes = building.getMilitaryRadius();
        return facts;
    }
} // namespace

HighlightScope::HighlightScope(const frame::FrameContext& context, const noBase& object)
{
    // (called for every object drawn: the cheap tests first)
    if(!showsBlueprint() || !context.world.viewer || !mapLook::isGlowing(context))
        return;
    if(object.getGOT() != GO_Type::NobMilitary && object.getGOT() != GO_Type::NobUsual)
        return;
    const auto& building = static_cast<const noBaseBuilding&>(object);
    isHighlighted_ = blueprint::isHighlighted(context.world.viewer->getPlayerId(), building.getPlayer(),
                                              blueprint::getGroup(), building.getBuildingType());
    if(isHighlighted_)
        mapLook::setHighlight(true);
}

HighlightScope::~HighlightScope()
{
    if(isHighlighted_)
        mapLook::setHighlight(false);
}

void observeObject(const frame::FrameContext& context, const GameWorldBase& world, const noBase& object,
                   const DrawPoint& pos)
{
    // (called for every object drawn: the cheap tests first)
    if(object.getGOT() != GO_Type::NobMilitary && object.getGOT() != GO_Type::NobUsual)
        return;
    const Renderer* renderer = getRenderer(current());
    if(!renderer || !context.world.viewer)
        return;
    BuildingFacts facts;
    unsigned char owner;
    switch(object.getGOT())
    {
        case GO_Type::NobMilitary:
        {
            const auto& building = static_cast<const nobMilitary&>(object);
            owner = building.getPlayer();
            facts = getMilitaryFacts(building);
            break;
        }
        case GO_Type::NobUsual:
        {
            const auto& building = static_cast<const nobUsual&>(object);
            owner = building.getPlayer();
            // (catapults mostly stand about: they only confuse in the view of the workshops)
            if(building.getBuildingType() == BuildingType::Catapult)
                return;
            facts.kind = BuildingFacts::Kind::Production;
            facts.productivity = std::min<unsigned>(building.getProductivity(), 100u);
            break;
        }
        default: return;
    }
    // Only what the viewer owns: the strength and the productivity of others are no business of the viewer
    if(!isOwnLand(context.world.viewer->getPlayerId(), owner + 1u))
        return;
    facts.x = static_cast<float>(pos.x);
    facts.y = static_cast<float>(pos.y);
    facts.color = world.getPlayer(owner).color;
    for(const Spot& spot : renderer->getSpots(facts))
        overlay::add(spot);
}

} // namespace graphicsMod::farView
