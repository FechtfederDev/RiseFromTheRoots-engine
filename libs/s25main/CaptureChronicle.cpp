// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CaptureChronicle.h"
#include "RoadSegment.h"
#include "RttrForeachPt.h"
#include "buildings/noBaseBuilding.h"
#include "figures/nofCarrier.h"
#include "helpers/EnumRange.h"
#include "world/World.h"
#include "nodeObjs/noFlag.h"
#include "gameTypes/GO_Type.h"

namespace capture {

namespace {
    bool isBuilding(GO_Type type)
    {
        switch(type)
        {
            case GO_Type::NobHq:
            case GO_Type::NobMilitary:
            case GO_Type::NobStorehouse:
            case GO_Type::NobUsual:
            case GO_Type::NobShipyard:
            case GO_Type::NobHarborbuilding:
            case GO_Type::Buildingsite: return true;
            default: return false;
        }
    }

    void addRoads(const World& world, const noFlag& flag, ChronicleSnapshot& snapshot)
    {
        for(const auto dir : helpers::EnumRange<Direction>{})
        {
            const RoadSegment* road = flag.getRoute(dir);
            // Each road once, from its first flag
            if(!road || road->getF1() != &flag)
                continue;
            std::vector<MapPoint> points{flag.getPos()};
            for(unsigned i = 0; i < road->getLength(); i++)
                points.push_back(world.getNeighbour(points.back(), road->getRoute(i)));
            snapshot.roads.push_back(std::move(points));
            for(unsigned char i = 0; i < 2; i++)
            {
                if(const nofCarrier* carrier = road->getCarrier(i))
                    snapshot.carriers.push_back(carrier->getPos());
            }
        }
    }

    bool isAtBorder(const World& world, MapPoint pt, unsigned char owner)
    {
        for(const auto dir : helpers::EnumRange<Direction>{})
        {
            if(world.getNeighbourNode(pt, dir).owner != owner)
                return true;
        }
        return false;
    }
} // namespace

ChronicleSnapshot takeChronicleSnapshot(const World& world, const unsigned char player)
{
    ChronicleSnapshot snapshot;
    // The owner of a node is the index of the player + 1
    const unsigned char owner = player + 1;
    RTTR_FOREACH_PT(MapPoint, world.getSize())
    {
        if(world.getNode(pt).owner == owner && isAtBorder(world, pt, owner))
            snapshot.border.push_back(pt);
        const noBase* object = world.getNO(pt);
        if(!object)
            continue;
        const GO_Type type = object->getGOT();
        if(isBuilding(type))
        {
            const auto& building = static_cast<const noBaseBuilding&>(*object);
            if(building.getPlayer() == player)
                snapshot.buildings.push_back({pt, building.getBuildingType(), type == GO_Type::Buildingsite});
        } else if(type == GO_Type::Flag)
        {
            const auto& flag = static_cast<const noFlag&>(*object);
            if(flag.getPlayer() != player)
                continue;
            snapshot.flags.push_back(pt);
            addRoads(world, flag, snapshot);
        }
    }
    return snapshot;
}

} // namespace capture
