// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CaptureMask.h"
#include "FOWObjects.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/TerrainHook.layers.h"
#include "graphicsMod/ViewVisibility.h"
#include "helpers/EnumRange.h"
#include "helpers/MaxEnumValue.h"
#include "network/GameClient.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include "nodeObjs/noBase.h"
#include "nodeObjs/noStaticObject.h"
#include "libsiedler2/ColorBGRA.h"

// What the game shows on the map for the layers of the terrain (terrain/MapGame): textures of the renderer, what the
// viewer of the frame shows on the ground, the animation of the game client.

namespace graphicsMod {

namespace {
    /// The object on a node as the tall grass grows around it (tallGrass::getScaleAtObstacle)
    tallGrass::Obstacle getObstacle(const noBase& obj)
    {
        using tallGrass::Obstacle;
        switch(obj.getType())
        {
            case NodalObjectType::Tree: return Obstacle::Tree;
            case NodalObjectType::Granite: return Obstacle::Stone;
            case NodalObjectType::Grainfield:
            case NodalObjectType::Grapefield: return Obstacle::Field;
            case NodalObjectType::Environment:
                // (harvested fields are environment objects, as the masks of the capture know them)
                return captureMask::layerOf(obj) == captureMask::Layer::Field ? Obstacle::Field : Obstacle::Small;
            case NodalObjectType::Object:
                switch(static_cast<const noStaticObject&>(obj).getSize())
                {
                    case 0: return Obstacle::Small;
                    case 1: return Obstacle::Medium;
                    default: return Obstacle::Large;
                }
            default: return Obstacle::None;
        }
    }

    /// The ground apron of the buildings is shown (graphicsMod::groundApron)
    bool hasApron() { return reg::value(reg::Key::ground_apron) > 0; }

    bool isBuilding(const noBase& obj)
    {
        const NodalObjectType type = obj.getType();
        return type == NodalObjectType::Building || type == NodalObjectType::Buildingsite
               || type == NodalObjectType::Extension;
    }
} // namespace

namespace terrainGround {
    Ground getGround(const GameWorldViewer& gwv, const MapPoint pt, const bool allVisible)
    {
        Ground ground;
        const GameWorldBase& world = gwv.getWorld();
        const Visibility vis = allVisible ? Visibility::Visible : graphicsMod::viewVisibility::get(gwv, pt, false);
        if(vis == Visibility::Invisible)
            return ground;
        bool blocked = false;
        const MapNode& mapNode = world.getNode(pt);
        if(vis == Visibility::Visible)
        {
            switch(mapNode.obj ? mapNode.obj->getType() : NodalObjectType::Nothing)
            {
                case NodalObjectType::Grainfield:
                case NodalObjectType::Grapefield:
                case NodalObjectType::Building:
                case NodalObjectType::Buildingsite:
                case NodalObjectType::Extension:
                case NodalObjectType::Flag:
                case NodalObjectType::Fire:
                case NodalObjectType::BurnedWarehouse:
                case NodalObjectType::CharburnerPile: blocked = true; break;
                default: break;
            }
            if(mapNode.obj)
                ground.obstacle = getObstacle(*mapNode.obj);
            // (the ground apron keeps the tall grass off the yard of a building and the strip around it)
            if(mapNode.obj && isBuilding(*mapNode.obj) && hasApron())
                ground.obstacle = tallGrass::Obstacle::Building;
        } else if(const FOWObject* fow = gwv.getYoungestFOWObject(pt))
        {
            const FoW_Type type = fow->getType();
            blocked = type == FoW_Type::Building || type == FoW_Type::Buildingsite || type == FoW_Type::Flag;
            ground.obstacle = type == FoW_Type::Tree ?
                                tallGrass::Obstacle::Tree :
                                (type == FoW_Type::Granite ? tallGrass::Obstacle::Stone : tallGrass::Obstacle::None);
            if((type == FoW_Type::Building || type == FoW_Type::Buildingsite) && hasApron())
                ground.obstacle = tallGrass::Obstacle::Building;
        }
        const BoundaryStones& stones =
          vis == Visibility::FogOfWar ? gwv.getYoungestFOWNode(pt).boundary_stones : mapNode.boundary_stones;
        const bool stone = stones[BorderStonePos::OnPoint];
        // Roads from this node and to it
        for(const RoadDir dir : helpers::EnumRange<RoadDir>{})
            blocked = blocked || gwv.getVisibleRoad(pt, dir, vis) != PointRoad::None;
        const std::array<std::pair<Direction, RoadDir>, 3> incoming = {{{Direction::West, RoadDir::East},
                                                                        {Direction::NorthWest, RoadDir::SouthEast},
                                                                        {Direction::NorthEast, RoadDir::SouthWest}}};
        for(const auto& it : incoming)
            blocked = blocked || gwv.getVisibleRoad(world.getNeighbour(pt, it.first), it.second) != PointRoad::None;
        ground.onlyStone = stone && !blocked;
        ground.occupied = blocked || stone;
        return ground;
    }
} // namespace terrainGround

unsigned TerrainHook::Game::getTexture(MapIdx<MapTerrain> t, unsigned frame) const
{
    return TerrainHook::getTexture(map_.renderer, t, frame);
}

std::vector<std::array<uint8_t, 4>> TerrainHook::Game::getRoadPixels(unsigned road) const
{
    std::vector<std::array<uint8_t, 4>> pixels;
    const glArchivItem_Bitmap* texture = map_.renderer.roadTextures[road].get();
    if(!texture)
        return pixels;
    pixels.reserve(static_cast<size_t>(texture->getWidth()) * texture->getHeight());
    for(uint16_t y = 0; y < texture->getHeight(); y++)
    {
        for(uint16_t x = 0; x < texture->getWidth(); x++)
        {
            const libsiedler2::ColorBGRA c = texture->getPixel(x, y);
            pixels.push_back({{c.getRed(), c.getGreen(), c.getBlue(), c.getAlpha()}});
        }
    }
    return pixels;
}

bool TerrainHook::Game::hasViewer() const
{
    return map_.viewer != nullptr;
}

bool TerrainHook::Game::isAllVisible() const
{
    return map_.viewer->isAllVisible();
}

bool TerrainHook::Game::isFlagShown(const MapPt node, const bool allVisible) const
{
    const GameWorldViewer& gwv = *map_.viewer;
    const MapPoint pt(node.x, node.y);
    const Visibility vis = allVisible ? Visibility::Visible : graphicsMod::viewVisibility::get(gwv, pt, false);
    if(vis == Visibility::Visible)
    {
        const noBase* obj = gwv.getWorld().getNode(pt).obj;
        return obj && obj->getType() == NodalObjectType::Flag;
    }
    if(vis == Visibility::FogOfWar)
    {
        const FOWObject* fow = gwv.getYoungestFOWObject(pt);
        return fow && fow->getType() == FoW_Type::Flag;
    }
    return false;
}

void TerrainHook::Game::refreshBlocked(const std::vector<unsigned>& nodes, std::vector<bool>& blocked,
                                       std::vector<bool>& known, std::vector<bool>* onlyStone,
                                       std::vector<tallGrass::Obstacle>* obstacles) const
{
    if(!map_.viewer)
        return;
    for(const unsigned node : nodes)
    {
        if(map_.occupancy.isDue(node))
            askOccupied(node);
        const GroundOccupancy::Node& it = map_.occupancy.get(node);
        blocked[node] = it.occupied;
        known[node] = true;
        if(onlyStone)
            (*onlyStone)[node] = it.onlyStone;
        if(obstacles)
            (*obstacles)[node] = it.obstacle;
    }
}

void TerrainHook::Game::askOccupied(const unsigned node) const
{
    const unsigned width = map_.renderer.size_.x;
    const MapPoint pt(static_cast<MapCoord>(node % width), static_cast<MapCoord>(node / width));
    const terrainGround::Ground ground = terrainGround::getGround(*map_.viewer, pt, map_.allVisible);
    map_.occupancy.set(node, ground.occupied, ground.onlyStone, ground.obstacle);
}

unsigned TerrainHook::Game::getGlobalAnimation(unsigned short max, unsigned char factorNumerator,
                                               unsigned char factorDenumerator, unsigned offset) const
{
    return GAMECLIENT.getGlobalAnimation(max, factorNumerator, factorDenumerator, offset);
}
} // namespace graphicsMod
