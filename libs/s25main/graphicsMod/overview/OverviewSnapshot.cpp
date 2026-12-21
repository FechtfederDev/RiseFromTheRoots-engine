// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/overview/OverviewSnapshot.h"
#include "FOWObjects.h"
#include "RttrForeachPt.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include "nodeObjs/noBase.h"
#include "gameTypes/FoWNode.h"
#include "gameTypes/MapNode.h"
#include <array>

namespace graphicsMod::overview {

namespace {
    struct RoadMark
    {
        RoadDir dir;
        Direction toEnd;
        uint8_t bit;
    };
    constexpr std::array<RoadMark, 3> ROAD_MARKS = {
      {{RoadDir::East, Direction::East, mark::ROAD_EAST},
       {RoadDir::SouthEast, Direction::SouthEast, mark::ROAD_SOUTH_EAST},
       {RoadDir::SouthWest, Direction::SouthWest, mark::ROAD_SOUTH_WEST}}};

    Growth getGrowth(const NodalObjectType type)
    {
        if(type == NodalObjectType::Tree)
            return Growth::Tree;
        return type == NodalObjectType::Granite ? Growth::Granite : Growth::None;
    }
    Growth getGrowth(const FoW_Type type)
    {
        if(type == FoW_Type::Tree)
            return Growth::Tree;
        return type == FoW_Type::Granite ? Growth::Granite : Growth::None;
    }

    NodalObjectType getObjectType(const MapNode& mapNode)
    {
        return mapNode.obj ? mapNode.obj->getType() : NodalObjectType::Nothing;
    }
    Node readVisible(const MapNode& mapNode)
    {
        Node node;
        node.terrain1 = mapNode.t1.value;
        node.terrain2 = mapNode.t2.value;
        node.altitude = mapNode.altitude;
        node.sight = Sight::Visible;
        node.growth = getGrowth(getObjectType(mapNode));
        node.owner = mapNode.owner;
        return node;
    }

    struct KnownNode
    {
        Node node;
        uint8_t marks = 0;
    };
    KnownNode readNode(const GameWorldViewer& viewer, const MapPoint pt)
    {
        KnownNode result;
        const Visibility visibility = viewer.getVisibility(pt);
        if(visibility == Visibility::Invisible)
            return result;

        const MapNode& mapNode = viewer.getNode(pt);
        Node& node = result.node;
        node = readVisible(mapNode);
        bool isBuilding = false;
        if(visibility == Visibility::Visible)
        {
            const NodalObjectType type = getObjectType(mapNode);
            isBuilding = type == NodalObjectType::Building || type == NodalObjectType::Buildingsite;
        } else
        {
            const FoWNode& fowNode = viewer.getYoungestFOWNode(pt);
            node.sight = Sight::Fog;
            node.owner = fowNode.owner;
            const FoW_Type type = fowNode.object ? fowNode.object->getType() : FoW_Type::Nothing;
            node.growth = getGrowth(type);
            isBuilding = type == FoW_Type::Building || type == FoW_Type::Buildingsite;
        }
        if(isBuilding)
            result.marks |= mark::BUILDING;
        for(const RoadMark& road : ROAD_MARKS)
        {
            // A road leads on into the unknown, its piece there is not shown
            if(viewer.getVisibleRoad(pt, road.dir, visibility) != PointRoad::None
               && viewer.getVisibility(viewer.getNeighbour(pt, road.toEnd)) != Visibility::Invisible)
                result.marks |= road.bit;
        }
        return result;
    }
} // namespace

Snapshot::Snapshot(const MapExtent& size)
    : size_(size), nodes_(static_cast<size_t>(size.x) * size.y), marks_(nodes_.size())
{}

bool Snapshot::readRows(const GameWorldViewer& viewer, const unsigned numRows)
{
    for(unsigned i = 0; i < numRows; ++i)
    {
        size_t index = static_cast<size_t>(nextRow_) * size_.x;
        for(unsigned x = 0; x < size_.x; ++x, ++index)
        {
            const KnownNode known = readNode(viewer, MapPoint(x, nextRow_));
            nodes_[index] = known.node;
            marks_[index] = known.marks;
        }
        if(++nextRow_ == size_.y)
        {
            nextRow_ = 0;
            return true;
        }
    }
    return false;
}

void Snapshot::readAll(const GameWorldViewer& viewer)
{
    nextRow_ = 0;
    readRows(viewer, size_.y);
}

std::vector<Node> getUncoveredNodes(const GameWorldBase& world)
{
    std::vector<Node> nodes;
    nodes.reserve(static_cast<size_t>(world.getSize().x) * world.getSize().y);
    RTTR_FOREACH_PT(MapPoint, world.getSize())
        nodes.push_back(readVisible(world.getNode(pt)));
    return nodes;
}

std::vector<uint8_t> getKnownLand(const std::vector<Node>& nodes)
{
    std::vector<uint8_t> land;
    land.reserve(nodes.size());
    for(const Node& node : nodes)
        land.push_back(node.sight == Sight::Unseen ? UNSEEN_OWNER : node.owner);
    return land;
}

} // namespace graphicsMod::overview
