// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CaptureMask.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "RttrForeachPt.h"
#include "graphicsMod/TerrainHook.layers.h"
#include "graphicsMod/WaterFish.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/stonespray/StoneSpray.h"
#include "helpers/EnumArray.h"
#include "helpers/EnumRange.h"
#include "ogl/glSmartBitmap.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include "nodeObjs/noBase.h"
#include "nodeObjs/noGranite.h"
#include "nodeObjs/noStaticObject.h"
#include "gameTypes/FoWNode.h"
#include "gameData/MapConsts.h"
#include <algorithm>
#include <array>
#include <chrono>

// The water layer of the terrain hook: the distance to the shore for the water surface shader, the flow of the rivers
// (graphicsMod::riverFlow, it only reads the heights of the renderer and the shore distance) and the fish under the
// water surface (graphicsMod::waterFish).

namespace graphicsMod {

using terrainKinds::getWaterLandscape;
using terrainKinds::isFloeTerrain;
using terrainKinds::isIceTerrain;
using terrainKinds::isRockTerrain;
using terrainKinds::isSwampTerrain;

/// Steps from the shore up to which a stone counts for the waves (the swash runs less than a node onto the land)
constexpr unsigned STONE_SHORE_STEPS = 3;
/// Least radius of the foot of a border stone in world pixels: it is small and thin, the foot follows its sprite
constexpr float BORDER_STONE_REACH_PX = 5.f;
/// Where a border stone between two nodes stands: half the step to the neighbour, in node spacings along x and in rows
/// along y (East, South-East, South-West of BorderStonePos)
constexpr helpers::EnumArray<std::array<float, 2>, BorderStonePos> BORDER_HALF_STEP = {
  {{{0.f, 0.f}}, {{0.5f, 0.f}}, {{0.25f, 0.5f}}, {{-0.25f, 0.5f}}}};

TerrainHook::Water::~Water()
{
    // The field of this map is no longer drawn
    frame::World& world = frame::detail::edit().world;
    if(world.riverField && world.riverField == waterRiver_.get())
        world.riverField = nullptr;
}

void TerrainHook::Water::build()
{
    buildShore(view_, view_.numTriangles);
}

void TerrainHook::Water::beginFrame(const frame::FrameContext& context)
{
    // Fish under the water surface on the visible water nodes
    fish_ = viewer_ && waterFish::beginFrame(context);
    beginRiverFrame();
    // Stones at the shore: the nodes with a stone (granite, decoration) of the visible nodes; the shores take the set
    // anew when it changed (display only, the world is only read)
    if(!captureMask::isActive())
        stoneSpray::beginFrame();
    stones_ = viewer_ && waterSurface::getStoneShore().on && context.isLookActive() && !captureMask::isActive();
    if(stones_ && stoneNodes_.size() != view_.numNodes())
    {
        stoneNodes_.assign(view_.numNodes(), waterSurface::Footprint{});
        borderNodes_.assign(view_.numNodes(), BorderStones{});
        stonesDirty_ = true;
    }
    if(stones_ && waterSurface::getStoneShore().border != borderShare_)
    {
        borderShare_ = waterSurface::getStoneShore().border;
        stonesDirty_ = true;
    }
    if(stones_ && stonesDirty_)
    {
        // (the stones are the first source of obstacles in the water: one per node with a foot, at the node on the
        // ground plane)
        std::vector<waterSurface::Obstacle> obstacles;
        const unsigned width = view_.size.x;
        for(unsigned node = 0; node < stoneNodes_.size(); ++node)
        {
            if(stoneNodes_[node] == waterSurface::Footprint{})
                continue;
            const unsigned nx = node % width, ny = node / width;
            obstacles.push_back({static_cast<float>(nx) + 0.5f * static_cast<float>(ny & 1u),
                                 static_cast<float>(ny) * waterSurface::ShoreDistance::SURF_ROW, stoneNodes_[node],
                                 1.f});
        }
        // (the border stones in the water are the second source: weaker, they reach the waves over a shorter
        // distance, one per position drawn, halfway to the neighbour for the positions between the nodes)
        for(unsigned node = 0; node < borderNodes_.size() && borderShare_ > 0.f; ++node)
        {
            const BorderStones& border = borderNodes_[node];
            for(const auto bPos : helpers::EnumRange<BorderStonePos>{})
            {
                if(!(border.positions & (1u << static_cast<unsigned>(bPos))))
                    continue;
                const unsigned nx = node % width, ny = node / width;
                const std::array<float, 2> half = BORDER_HALF_STEP[bPos];
                obstacles.push_back({static_cast<float>(nx) + 0.5f * static_cast<float>(ny & 1u) + half[0],
                                     (static_cast<float>(ny) + half[1]) * waterSurface::ShoreDistance::SURF_ROW,
                                     border.foot, borderShare_});
            }
        }
        for(waterSurface::ShoreDistance* shore : {waterShore_.get(), swampShore_.get(), floeShore_.get()})
        {
            if(shore)
                shore->setObstacles(obstacles);
        }
        stonesDirty_ = false;
    }
}

namespace {
    /// Extent of the sprite of a stone from its node in world pixels: to the left, to the right and below (the front of
    /// its foot), all 0 if not loaded. Granite: the widest of its types at its size
    stoneSpray::Sprite getStoneSprite(const noBase& object)
    {
        stoneSpray::Sprite sprite;
        const auto add = [&sprite](const ITexture* bmp) {
            if(!bmp)
                return;
            const Position origin = bmp->getOrigin();
            const Extent size = bmp->getSize();
            sprite.left = std::max(sprite.left, static_cast<float>(std::max(origin.x, 0)));
            sprite.right = std::max(sprite.right, static_cast<float>(std::max(static_cast<int>(size.x) - origin.x, 0)));
            sprite.below = std::max(sprite.below, static_cast<float>(std::max(static_cast<int>(size.y) - origin.y, 0)));
        };
        if(object.getGOT() == GO_Type::Granite)
        {
            const unsigned size = static_cast<const noGranite&>(object).getSize();
            for(const auto& sizes : LOADER.granite_cache)
                add(&sizes[size]);
            return sprite;
        }
        const auto& decoration = static_cast<const noStaticObject&>(object);
        add(noStaticObject::getTextures(decoration.getItemFile(), decoration.getItemID()).bmp);
        return sprite;
    }

    /// The side of the water at a node: whether it or a neighbour is water and the mean direction to the water nodes
    /// around it in world pixels, x to the right and y down (0, 0 in the open water), the waves hit it from there
    struct WaterSide
    {
        bool atWater;
        float x, y;
    };
    WaterSide getWaterSide(const GameWorldBase& world, const MapPoint mp)
    {
        // (in the order of the Direction enumeration)
        static constexpr std::array<std::array<float, 2>, 6> NEIGHBOUR_DIR = {
          {{-1.f, 0.f}, {-0.5f, -0.5f}, {0.5f, -0.5f}, {1.f, 0.f}, {0.5f, 0.5f}, {-0.5f, 0.5f}}};
        WaterSide side{world.isWaterPoint(mp), 0.f, 0.f};
        unsigned i = 0;
        for(const MapPoint nb : world.getNeighbours(mp))
        {
            if(world.isWaterPoint(nb))
            {
                side.atWater = true;
                side.x += NEIGHBOUR_DIR[i][0];
                side.y += NEIGHBOUR_DIR[i][1];
            }
            ++i;
        }
        return side;
    }
} // namespace

void TerrainHook::Water::addBorderStones(const MapPt& pt, const MapPos& posOffset, const Visibility vis)
{
    // (where they are drawn: the visible nodes with the stones of the world, in the fog of war the last ones seen;
    // see GameWorldView::drawBoundaryStone)
    const MapPoint mp(pt.x, pt.y);
    const unsigned node = static_cast<unsigned>(pt.y) * view_.size.x + pt.x;
    RTTR_Assert(node < borderNodes_.size());
    BorderStones border;
    const waterSurface::ShoreDistance* const shoreNear = shore();
    if(vis != Visibility::Invisible && shoreNear && borderShare_ > 0.f)
    {
        const GameWorldBase& world = viewer_->getWorld();
        const BoundaryStones& stones = vis == Visibility::FogOfWar ? viewer_->getYoungestFOWNode(mp).boundary_stones :
                                                                     world.getNode(mp).boundary_stones;
        const unsigned char owner = stones[BorderStonePos::OnPoint];
        const bool nodeInWater = world.isWaterPoint(mp);
        for(const auto bPos : helpers::EnumRange<BorderStonePos>{})
        {
            if(!owner || !stones[bPos])
                continue;
            // (in the water: the node, or between two nodes one of them)
            const bool inWater =
              nodeInWater
              || (bPos != BorderStonePos::OnPoint && world.isWaterPoint(world.getNeighbour(mp, toDirection(bPos))));
            if(inWater)
                border.positions |= static_cast<uint8_t>(1u << static_cast<unsigned>(bPos));
        }
        if(border.positions)
        {
            const glSmartBitmap& bmp = LOADER.boundary_stone_cache[world.getPlayer(owner - 1).nation];
            const Position origin = bmp.getOrigin();
            const Extent size = bmp.getSize();
            const stoneSpray::Sprite sprite{static_cast<float>(std::max(origin.x, 0)),
                                            static_cast<float>(std::max(static_cast<int>(size.x) - origin.x, 0)),
                                            static_cast<float>(std::max(static_cast<int>(size.y) - origin.y, 0))};
            border.foot = stoneSpray::getFoot(sprite, BORDER_STONE_REACH_PX);
            // (the spray: as at a stone, weaker, its waves against the swell in the open water)
            const MapPosF at = view_.vertexPos(pt) + MapPosF(posOffset);
            const std::array<float, 2> surf = shoreNear->getNodeSurf(pt.x, pt.y);
            const WaterSide side = getWaterSide(world, mp);
            for(const auto bPos : helpers::EnumRange<BorderStonePos>{})
            {
                if(!(border.positions & (1u << static_cast<unsigned>(bPos))))
                    continue;
                const std::array<float, 2> half = BORDER_HALF_STEP[bPos];
                stoneSpray::addObstacle({at.x + half[0] * static_cast<float>(TR_W),
                                         at.y + half[1] * static_cast<float>(TR_H),
                                         node * 4u + static_cast<unsigned>(bPos), side.x, side.y,
                                         stoneSpray::getExposure(surf[0], surf[1]), border.foot, borderShare_});
            }
        }
    }
    if(borderNodes_[node] != border)
    {
        borderNodes_[node] = border;
        stonesDirty_ = true;
    }
}

void TerrainHook::Water::addNode(unsigned firstTriangle, const MapPos& posOffset)
{
    const MapView& r = view_;
    const unsigned node = firstTriangle / 2;
    const MapPt pt(static_cast<uint16_t>(node % r.size.x), static_cast<uint16_t>(node / r.size.x));
    // (asked once per node, for the stones and the border stones)
    const Visibility vis = stones_ ? viewer_->getVisibility(MapPoint(pt.x, pt.y)) : Visibility::Invisible;
    if(vis == Visibility::Visible)
    {
        // (only at the water: a stone in or at the water gets the breaking wave and the spray, a stone further inland,
        // like a block of granite behind the beach, gets neither)
        const waterSurface::ShoreDistance* const shoreNear = shore();
        const GameWorldBase& world = viewer_->getWorld();
        const MapPoint mp(pt.x, pt.y);
        waterSurface::Footprint stone;
        // (a real stone only: granite and the stone decorations by object type and graphic, see stoneSpray::isStone;
        // the Nature layer also holds cacti, bushes and grass, which never throw spray)
        const noBase& object = *world.getNO(mp);
        const GO_Type got = object.getGOT();
        bool isStone = got == GO_Type::Granite;
        if(got == GO_Type::Envobject || got == GO_Type::Staticobject)
        {
            const auto& decoration = static_cast<const noStaticObject&>(object);
            isStone = stoneSpray::isStone(false, decoration.getItemFile(), decoration.getItemID());
        }
        // (a stone standing in the water counts however far it is from the shore)
        if(shoreNear && isStone
           && (world.isWaterPoint(mp) || shoreNear->getNodeDistance(pt.x, pt.y) <= STONE_SHORE_STEPS))
        {
            const WaterSide side = getWaterSide(world, mp);
            const float waterX = side.x, waterY = side.y;
            if(side.atWater)
            {
                // (the ground it stands on after its sprite: the swash and the breakers end there, the spray starts
                // there)
                stone = stoneSpray::getFoot(getStoneSprite(object), waterSurface::getStoneShore().reachPx);
                // (strong at a beach facing open water, a small splash at a pond or a lake: after the surf in front)
                const MapPosF foot = r.vertexPos(pt) + MapPosF(posOffset);
                const std::array<float, 2> surf = shoreNear->getNodeSurf(pt.x, pt.y);
                // (nearer to the shore: stronger)
                const unsigned steps = shoreNear->getNodeDistance(pt.x, pt.y);
                const float strength = steps <= 1 || world.isWaterPoint(mp) ? 1.f : (steps == 2 ? 0.65f : 0.35f);
                stoneSpray::addObstacle(
                  {foot.x, foot.y, node, waterX, waterY, stoneSpray::getExposure(surf[0], surf[1]), stone, strength});
            }
        }
        if(stoneNodes_[node] != stone)
        {
            stoneNodes_[node] = stone;
            stonesDirty_ = true;
        }
    }
    if(stones_)
        addBorderStones(pt, posOffset, vis);
    if(!fish_)
        return;
    const MapPosF pos = r.vertexPos(pt) + MapPosF(posOffset);
    waterFish::addNode(*viewer_, MapPoint(pt.x, pt.y), PointF(pos.x, pos.y));
}

void TerrainHook::Water::draw(Stage stage)
{
    // The fish under the water surface (they darken the water drawn so far, foam stays bright), under the edges, the
    // roads and everything drawn later
    if(stage == Stage::Fish && fish_)
        waterFish::draw();
}

void TerrainHook::Water::openScope(std::optional<waterSurface::DrawScope>& scope, MapIdx<MapTerrain> t) const
{
    const MapView& renderer = view_;
    const MapView& desc = view_;
    const waterSurface::ShoreDistance* const shore = this->shore();
    const unsigned numFrames = renderer.get(t).numFrames;
    // Water surface shader instead of the animated texture while the new look is shown
    // (animated water; ice floes keep their floes and get the water of their landscape between them)
    if(shore && desc.get(t).kind == MapTerrainKind::Water && numFrames > 1)
        scope.emplace(frame(), *shore, getTexture(renderer_, t), period_, textureColorDivisor_,
                      getWaterLandscape(desc, t), false, &map_.floeIce);
    else if(shore && waterSurface::isShown(frame())
            && (isFloeTerrain(desc, t) || (map_.swamp && isSwampTerrain(desc, t))))
    {
        // (the swamp as water: the water of its landscape with the colors of the swamp, the share of swamp of the
        // corners mixes them, see waterSurface::setSwamp)
        const bool floes = isFloeTerrain(desc, t);
        for(unsigned i = 0; i < renderer.getNumTerrains(); i++)
        {
            const MapIdx<MapTerrain> w(i);
            if(desc.get(w).kind == MapTerrainKind::Water && renderer.get(w).numFrames > 1
               && desc.get(w).landscape == desc.get(t).landscape)
            {
                scope.emplace(frame(), *shore, getTexture(renderer_, w), period_, textureColorDivisor_,
                              getWaterLandscape(desc, t), floes, &map_.floeIce);
                break;
            }
        }
    }
}

void TerrainHook::Water::openEdgeScope(std::optional<waterSurface::DrawScope>& scope, MapIdx<MapEdgeType> edge) const
{
    const MapView& renderer = view_;
    const MapView& desc = view_;
    // Edges of the water with the water surface shader (see buildShore)
    if(shore() && waterSurface::isShown(frame()))
    {
        for(unsigned i = 0; i < renderer.getNumTerrains(); i++)
        {
            const MapIdx<MapTerrain> t(i);
            if(desc.get(t).edgeType == edge && desc.get(t).kind == MapTerrainKind::Water
               && renderer.get(t).numFrames > 1)
            {
                scope.emplace(frame(), *shore(), getTexture(renderer_, t), period_, textureColorDivisor_,
                              getWaterLandscape(desc, t), false, &map_.floeIce);
                scope->clampEdgeTexture();
                break;
            }
        }
    }
}

void TerrainHook::Water::buildShore(const MapView& desc, unsigned numTriangles)
{
    const MapView& r = view_;
    const MapPt size = r.size;
    const auto& terrain = r.terrain;
    std::vector<bool> isWater(terrain.size() * 2), isIce(terrain.size() * 2), isSwamp(terrain.size() * 2);
    std::vector<bool> isFloe(terrain.size() * 2);
    for(unsigned i = 0; i < terrain.size(); i++)
    {
        for(unsigned j = 0; j < 2; j++)
        {
            // (ice floes count as water: the water goes on between and under them, only their floes are ice)
            const bool floes = isFloeTerrain(desc, terrain[i][j]);
            isWater[i * 2 + j] = desc.get(terrain[i][j]).kind == MapTerrainKind::Water || floes;
            isFloe[i * 2 + j] = floes;
            isIce[i * 2 + j] = isIceTerrain(desc, terrain[i][j]);
            isSwamp[i * 2 + j] = isSwampTerrain(desc, terrain[i][j]);
        }
    }
    // Edges drawn with the water: over land they are the shore (0), between two water terrains they are not drawn (-1),
    // the surface below continues
    const unsigned firstEdge = size.x * size.y * 2;
    RTTR_Assert(numTriangles >= firstEdge);
    // Share of sand among the land triangles around each node (the surf breaks on beaches, waterSurface::setSurf)
    const std::vector<bool> sandy = terrainKinds::getSandyTerrains(desc);
    // The same for the rock of the mountains (the surf at rocky shores, waterSurface::setSurfRock)
    std::vector<bool> rocky(r.getNumTerrains(), false);
    for(const auto t : r.terrainIndices())
        rocky[t.value] = desc.get(t).kind == MapTerrainKind::Mountain && isRockTerrain(desc.get(t).s2Id);
    const auto nodeShare = [&](const std::vector<bool>& water, const std::vector<bool>& kind) {
        std::vector<float> share(terrain.size(), 0.f);
        GRAPHICS_MOD_FOREACH_NODE(size)
        {
            const unsigned w = r.vertexIdx(r.neighbour(pt, MapDir::West)),
                           nw = r.vertexIdx(r.neighbour(pt, MapDir::NorthWest)),
                           ne = r.vertexIdx(r.neighbour(pt, MapDir::NorthEast)), i = r.vertexIdx(pt);
            unsigned land = 0, count = 0;
            for(const unsigned tri : {i * 2, i * 2 + 1, w * 2 + 1, nw * 2, nw * 2 + 1, ne * 2})
            {
                if(water[tri])
                    continue;
                land++;
                count += kind[terrain[tri / 2][tri % 2].value] ? 1u : 0u;
            }
            share[i] = land ? float(count) / float(land) : 0.f;
        }
        return share;
    };
    const auto nodeSand = [&](const std::vector<bool>& water) {
        std::vector<float> sand(terrain.size(), 0.f);
        GRAPHICS_MOD_FOREACH_NODE(size)
        {
            const unsigned w = r.vertexIdx(r.neighbour(pt, MapDir::West)),
                           nw = r.vertexIdx(r.neighbour(pt, MapDir::NorthWest)),
                           ne = r.vertexIdx(r.neighbour(pt, MapDir::NorthEast)), i = r.vertexIdx(pt);
            unsigned land = 0, sandCount = 0;
            for(const unsigned tri : {i * 2, i * 2 + 1, w * 2 + 1, nw * 2, nw * 2 + 1, ne * 2})
            {
                if(water[tri])
                    continue;
                land++;
                sandCount += sandy[terrain[tri / 2][tri % 2].value] ? 1u : 0u;
            }
            sand[i] = land ? float(sandCount) / float(land) : 0.f;
        }
        return sand;
    };
    const auto build = [&](const std::vector<bool>& water, const std::vector<bool>& swamp) {
        auto shore = std::make_unique<waterSurface::ShoreDistance>();
        shore->build(size.x, size.y, water, isIce, swamp, nodeSand(water), nodeShare(water, rocky));
        std::vector<float> edgeShore((numTriangles - firstEdge) * 3, 0.f);
        // Distance to land for the colors: 0 at a land or beach shore, over ice that of the two nodes of the border
        std::vector<float> edgeLand((numTriangles - firstEdge) * 3, 0.f);
        // Share of swamp: the mean of the two nodes of the border
        std::vector<float> edgeSwamp(shore->hasSwamp() ? (numTriangles - firstEdge) * 3 : 0, 0.f);
        // Surf: the mean of the two nodes of the border, at the first of them (on the border: surf distance 0)
        constexpr unsigned SF = waterSurface::ShoreDistance::SURF_FLOATS;
        std::vector<float> edgeSurf((numTriangles - firstEdge) * 3 * SF, 0.f);
        const auto markEdges = [&](const std::array<MapIdx<MapEdgeType>, 2>& types,
                                   const std::array<unsigned, 2>& offsets, bool bothWater, MapPt n1, MapPt n2) {
            const float land =
              std::min(shore->getSmoothLandDistance(n1.x, n1.y), shore->getSmoothLandDistance(n2.x, n2.y))
              / waterSurface::ShoreDistance::UNIT_DISTANCE;
            const float sw = 0.5f * (shore->getNodeSwamp(n1.x, n1.y) + shore->getNodeSwamp(n2.x, n2.y));
            const std::array<float, 2> surf1 = shore->getNodeSurf(n1.x, n1.y), surf2 = shore->getNodeSurf(n2.x, n2.y);
            for(unsigned j = 0; j < 2; j++)
            {
                if(types[j])
                {
                    for(unsigned c = 0; c < 3; c++)
                    {
                        float* v = &edgeSurf[((offsets[j] - firstEdge) * 3 + c) * SF];
                        v[0] = 0.5f * (surf1[0] + surf2[0]);
                        v[1] = 0.5f * (surf1[1] + surf2[1]);
                        v[2] = static_cast<float>(n1.x) + 0.5f * static_cast<float>(n1.y & 1u);
                        v[3] = static_cast<float>(n1.y) * waterSurface::ShoreDistance::SURF_ROW;
                    }
                }
                if(types[j] && bothWater)
                    std::fill_n(edgeShore.begin() + (offsets[j] - firstEdge) * 3, 3, -1.f);
                else if(types[j])
                    std::fill_n(edgeLand.begin() + (offsets[j] - firstEdge) * 3, 3, land);
                if(types[j] && !edgeSwamp.empty())
                    std::fill_n(edgeSwamp.begin() + (offsets[j] - firstEdge) * 3, 3, sw);
            }
        };
        GRAPHICS_MOD_FOREACH_NODE(size)
        {
            const unsigned pos = r.vertexIdx(pt);
            const MapEdges& b = r.borders[pos];
            const bool w1 = water[pos * 2], w2 = water[pos * 2 + 1];
            const bool w3 = water[r.vertexIdx(r.neighbour(pt, MapDir::East)) * 2];
            const bool w4 = water[r.vertexIdx(r.neighbour(pt, MapDir::SouthWest)) * 2 + 1];
            // (nodes of the border between the two triangles)
            const MapPt se = r.neighbour(pt, MapDir::SouthEast);
            markEdges(b.left_right, b.left_right_offset, w1 && w2, pt, se);
            markEdges(b.right_left, b.right_left_offset, w2 && w3, r.neighbour(pt, MapDir::East), se);
            markEdges(b.top_down, b.top_down_offset, w1 && w4, r.neighbour(pt, MapDir::SouthWest), se);
        }
        shore->appendTriangles(edgeShore, edgeLand, edgeSwamp, edgeSurf);
        return shore;
    };
    waterShore_ = build(isWater, std::vector<bool>());
    waterTriangles_ = isWater;
    swampTriangles_ = isSwamp;
    // With the swamp as water, only if the map has swamp (the coast shows it, see beginFrame)
    if(std::find(isSwamp.begin(), isSwamp.end(), true) != isSwamp.end())
    {
        std::vector<bool> withSwamp(isWater.size());
        for(unsigned i = 0; i < isWater.size(); i++)
            withSwamp[i] = isWater[i] || isSwamp[i];
        swampShore_ = build(withSwamp, isSwamp);
    }
    // With the share of the ice floes, only if the map has ice floes (drawn by the shader, water_floes)
    if(std::find(isFloe.begin(), isFloe.end(), true) != isFloe.end())
    {
        floeShore_ = build(isWater, isFloe);
        floeShore_->setFloeShare(true);
    }
}

void TerrainHook::Water::beginRiverFrame()
{
    if(!riverFlow::isWanted() || !waterShore_)
        return;
    // Built from the water alone, also when the coast shows the swamp as water (the swamp stands, it never flows);
    // both shore distances carry the same field
    waterSurface::ShoreDistance& shore = *waterShore_;
    std::unique_ptr<riverFlow::Field>& field = waterRiver_;
    float ms = frame().world.riverBuildMs;
    if(!field)
    {
        const auto start = std::chrono::steady_clock::now();
        const unsigned w = shore.getWidth(), h = shore.getHeight(), n = w * h;
        // Heights per node (altitude: world pixels of height / HEIGHT_FACTOR), the shore distance and its direction
        const std::vector<float> heights = getNodeHeights();
        std::vector<float> altitude(n), shoreFlow(2 * n);
        std::vector<unsigned char> steps(n);
        for(unsigned y = 0; y < h; y++)
        {
            for(unsigned x = 0; x < w; x++)
            {
                const unsigned i = y * w + x;
                altitude[i] = heights[i] / MapView::HEIGHT_FACTOR;
                steps[i] = static_cast<unsigned char>(shore.getNodeDistance(x, y));
                const std::array<float, 2> f = shore.getNodeFlow(x, y);
                shoreFlow[i * 2] = f[0];
                shoreFlow[i * 2 + 1] = f[1];
            }
        }
        field = std::make_unique<riverFlow::Field>();
        field->setLakes(riverFlow::getLake());
        field->build(w, h, waterTriangles_, altitude, steps, shoreFlow);
        shore.setRiver(field.get());
        if(swampShore_)
            swampShore_->setRiver(field.get());
        if(floeShore_)
            floeShore_->setRiver(field.get());
        ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
    } else
        field->setLakes(riverFlow::getLake()); // (tilted lakes: only the strengths and the texture change)
    // The field of the map shown (for the control channel)
    frame::World& world = frame::detail::edit().world;
    world.riverField = field.get();
    world.riverBuildMs = ms;
}

} // namespace graphicsMod
