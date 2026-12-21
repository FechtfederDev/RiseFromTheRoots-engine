// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewMilitaryZones.h"
#include "GamePlayer.h"
#include "RTTR_Assert.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobMilitary.h"
#include "enum_cast.hpp"
#include "graphicsMod/farview/FarViewMode.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include "gameTypes/FoWNode.h"
#include "gameData/MaxPlayers.h"
#include <limits>

namespace graphicsMod::farView::militaryZones {

namespace {
    /// The building nearest to a node of all holding land round it: its distance in nodes and its zone
    struct Holder
    {
        unsigned distance = std::numeric_limits<unsigned>::max();
        Zone zone = Zone::Inland;
    };

    /// The nodes within radius of pos (as the game counts it) are held by a building of the zone where it is the
    /// nearest; of two as near the higher zone wins
    void hold(const GameWorldBase& world, const MapPoint pos, const unsigned radius, const Zone zone,
              std::vector<Holder>& holders)
    {
        world.checkPointsInRadius(
          pos, radius,
          [&](const MapPoint pt, const unsigned distance) {
              Holder& holder = holders[world.getIdx(pt)];
              if(distance < holder.distance || (distance == holder.distance && zone > holder.zone))
                  holder = Holder{distance, zone};
              return false;
          },
          true);
    }

    /// For every node of the map the nearest of the buildings of the player holding land round it
    std::vector<Holder> getHolders(const GameWorldBase& world, const unsigned playerId)
    {
        std::vector<Holder> holders(world.getWidth() * static_cast<size_t>(world.getHeight()));
        const BuildingRegister& buildings = world.getPlayer(playerId).getBuildingRegister();
        // (a military building no soldier has entered yet holds no land)
        for(const nobMilitary* building : buildings.getMilitaryBuildings())
        {
            if(!building->isNewBuilt())
                hold(world, building->getPos(), building->getMilitaryRadius(), getZone(building->getFrontierDistance()),
                     holders);
        }
        for(const nobBaseWarehouse* warehouse : buildings.getStorehouses())
        {
            if(warehouse->getMilitaryRadius() > 0u)
                hold(world, warehouse->getPos(), warehouse->getMilitaryRadius(), Zone::Inland, holders);
        }
        return holders;
    }

    /// The owner of the node pt as the viewer sees it (a player number plus one, 0 nobody or not seen)
    unsigned getSeenOwnerPlusOne(const GameWorldViewer& viewer, const MapPoint pt)
    {
        switch(viewer.getVisibility(pt))
        {
            case Visibility::Invisible: return 0u;
            case Visibility::FogOfWar: return viewer.getYoungestFOWNode(pt).owner;
            case Visibility::Visible: return viewer.getWorld().getNode(pt).owner;
        }
        return 0u;
    }

    /// The land of the owner (a player number plus one, 0 nobody) is that of a player the viewer is not allied with
    bool isEnemyLand(const GameWorldBase& world, const unsigned viewerId, const unsigned ownerPlusOne)
    {
        return ownerPlusOne != 0u && !isOwnLand(viewerId, ownerPlusOne)
               && !world.getPlayer(viewerId).isAlly(ownerPlusOne - 1u);
    }
} // namespace

Zone getZone(const FrontierDistance distance)
{
    switch(distance)
    {
        case FrontierDistance::Far: return Zone::Inland;
        case FrontierDistance::Mid:
        case FrontierDistance::Harbor: return Zone::Middle;
        case FrontierDistance::Near: return Zone::Border;
    }
    return Zone::Inland;
}

uint8_t getCode(const Zone zone)
{
    return static_cast<uint8_t>(1u + rttr::enumCast(zone));
}

std::vector<uint8_t> getCodes(const GameWorldViewer& viewer, const std::vector<MapPoint>& pts)
{
    const GameWorldBase& world = viewer.getWorld();
    const unsigned viewerId = viewer.getPlayerId();
    const std::vector<Holder> holders = getHolders(world, viewerId);
    std::vector<uint8_t> codes;
    codes.reserve(pts.size());
    for(const MapPoint pt : pts)
    {
        const unsigned ownerPlusOne = getSeenOwnerPlusOne(viewer, pt);
        if(isOwnLand(viewerId, ownerPlusOne))
            codes.push_back(getCode(holders[world.getIdx(pt)].zone));
        else if(isEnemyLand(world, viewerId, ownerPlusOne))
        {
            RTTR_Assert(ownerPlusOne <= MAX_PLAYERS);
            codes.push_back(static_cast<uint8_t>(ENEMY_CODE + ownerPlusOne - 1u));
        } else
            codes.push_back(NO_CODE);
    }
    return codes;
}

} // namespace graphicsMod::farView::militaryZones
