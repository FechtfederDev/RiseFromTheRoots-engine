// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewGame.h"
#include "GamePlayer.h"
#include "TerrainRenderer.h"
#include "buildings/noBaseBuilding.h"
#include "buildings/nobMilitary.h"
#include "buildings/nobUsual.h"
#include "figures/nofPassiveSoldier.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewBlueprint.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewOverlay.h"
#include "graphicsMod/farview/FarViewRenderer.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/maplook/MapLook.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include "nodeObjs/noBase.h"
#include "gameTypes/GO_Type.h"
#include "gameData/MapConsts.h"
#include <algorithm>
#include <cmath>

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

    /// Nodes of a reach of the land the aura and the lines of the military look draw (the fortress reaches 11)
    constexpr float AURA_REACH_NODES = 12.f;

    /// How far in pixels the glow of the view shown reaches from a building, 0 if the view has none
    float getGlowReachPx()
    {
        switch(current())
        {
            case View::Military:
                return (reg::value(reg::Key::far_view_military_look) == 0 ?
                          static_cast<float>(reg::value(reg::Key::far_view_heat_radius)) :
                          AURA_REACH_NODES)
                       * NODE_WIDTH;
            case View::Economy: return static_cast<float>(reg::value(reg::Key::far_view_spot_radius)) * NODE_WIDTH;
            default: return 0.f;
        }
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

void observeSurroundings(const frame::FrameContext& context, const GameWorldBase& world,
                         const TerrainRenderer& terrainRenderer, const DrawPoint& offset, const Position& firstPt,
                         const Position& lastPt)
{
    const float reachPx = getGlowReachPx();
    if(reachPx <= 0.f || !context.world.viewer || !mapLook::isGlowing(context))
        return;
    const int columns = static_cast<int>(std::ceil(reachPx / static_cast<float>(TR_W))) + 1;
    const int rows = static_cast<int>(std::ceil(reachPx / static_cast<float>(TR_H))) + 1;
    for(int y = firstPt.y - rows; y <= lastPt.y + rows; y++)
    {
        const bool isInnerRow = y >= firstPt.y && y <= lastPt.y;
        for(int x = firstPt.x - columns; x <= lastPt.x + columns; x++)
        {
            // (the nodes the world view draws add theirs themselves)
            if(isInnerRow && x >= firstPt.x && x <= lastPt.x)
            {
                x = lastPt.x;
                continue;
            }
            Position nodeOffset;
            const MapPoint pt = terrainRenderer.convertCoords(Position(x, y), &nodeOffset);
            const noBase* object = world.getNO(pt);
            if(object->getGOT() != GO_Type::NobMilitary && object->getGOT() != GO_Type::NobUsual)
                continue;
            observeObject(context, world, *object, world.getNodePos(pt) - offset + nodeOffset);
        }
    }
}

} // namespace graphicsMod::farView
