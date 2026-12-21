// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/Register.h"
#include "graphicsMod/TerrainHook.layers.h"
#include "graphicsMod/core/FrameProfile.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/terrain/ClumpOrder.h"
#include "graphicsMod/terrain/DecoClusters.h"
#include <glad/glad.h>
#include <algorithm>
#include <chrono>

// The layer of the plants at the water of the terrain hook (graphicsMod/GroundDecoration): the plants in the swamp and
// at the coast, from the distance to the shore of the water layer. Left out where the game shows something on the
// ground (terrainGround::isOccupied).

namespace graphicsMod {

using terrainKinds::isFloeTerrain;
using terrainKinds::isSwampTerrain;

/// Data of the swamp plants (groundDecoration::addSwampClumps)
struct SwampPlantsData
{
    /// Clumps of all triangles in the order of the triangles: those of triangle t are firstClump[t] to
    /// firstClump[t + 1]
    std::vector<groundDecoration::SwampClump> clumps;
    std::vector<unsigned> firstClump;
    /// This frame: the visible triangles with clumps and the offset they are drawn at
    std::vector<std::pair<unsigned, MapPos>> visible;
    /// Built for these visible triangles and this stage: the clumps drawn, back to front, with their offset (kept over
    /// the frames, clumpOrder), and the nodes of their triangles
    std::vector<std::pair<unsigned, MapPos>> builtFor;
    unsigned builtStage = 0;
    /// Density factor the order was built for (the far zoom simplification thins the plants out)
    float builtFactor = -1.f;
    std::unique_ptr<clumpOrder::ClumpOrder> order;
    /// The groups the order was built with: off, or the factor per node of the shape in clusterParams
    bool builtClusters = false;
    std::vector<float> clusterField;
    decoClusters::Params clusterParams{};
    std::vector<unsigned> nodes;
    std::vector<unsigned> nodeStamp;
    std::vector<groundDecoration::SwampVertex> vertices;
    /// Per node: blocked by the game, known at all (as DecorationData)
    std::vector<bool> blocked;
    std::vector<bool> blockedKnown;
    /// Per node: the object the game shows there (only asked while the plants keep off the decoration of the map)
    std::vector<tallGrass::Obstacle> obstacles;
    unsigned stamp = 0;
};

TerrainHook::Plants::Plants(Map& map, const Water* water, const Ground* ground)
    : Layer(map), water_(water), ground_(ground)
{}

TerrainHook::Plants::~Plants() = default;

void TerrainHook::Plants::build()
{
    buildSwampPlants(view_);
    buildCoastPlants(view_);
}

void TerrainHook::Plants::beginFrame(const frame::FrameContext& context)
{
    // Swamp plants in and at the swamp drawn as water (they belong to the decoration of the greenland)
    // (thinned out far out and left out with the far zoom simplification of the first level, far_zoom_lod)
    const bool greenland =
      groundDecoration::isLandscapeEnabled(groundDecoration::Landscape::Greenland) && context.farZoomKeep(1) > 0.f;
    swampPlants_ = ground_ && ground_->isSwamp() && swampData_ && groundDecoration::isSwampShown(context) && greenland ?
                     swampData_.get() :
                     nullptr;
    // Reeds at the green coasts of lakes and seas (own switch deco_coast, with the coast and the water)
    coastPlants_ = ground_ && ground_->isCoast() && coastData_ && groundDecoration::isCoastShown(context) && greenland ?
                     coastData_.get() :
                     nullptr;
    for(SwampPlantsData* sp : {swampPlants_, coastPlants_})
    {
        if(!sp)
            continue;
        sp->visible.clear();
        if(++sp->stamp == 0)
        {
            std::fill(sp->nodeStamp.begin(), sp->nodeStamp.end(), 0u);
            sp->builtFor.clear();
            sp->stamp = 1;
        }
    }
}

void TerrainHook::Plants::addNode(unsigned firstTriangle, const MapPos& posOffset)
{
    for(SwampPlantsData* sp : {swampPlants_, coastPlants_})
    {
        if(sp)
            addClumpTriangles(sp->visible, sp->firstClump, firstTriangle, posOffset);
    }
}

void TerrainHook::Plants::trianglesChanged(unsigned node)
{
    for(SwampPlantsData* sp : {swampData_.get(), coastData_.get()})
    {
        if(sp)
            sp->order->trianglesChanged(node);
    }
}

bool TerrainHook::Plants::hasOverlays() const
{
    return (swampPlants_ && !swampPlants_->visible.empty()) || (coastPlants_ && !coastPlants_->visible.empty());
}

void TerrainHook::Plants::draw(Stage stage)
{
    if(stage != Stage::Plants)
        return;
    // The plants at the coast and on the swamp and its rim, over the water layer of the coast
    if(coastPlants_ && !coastPlants_->visible.empty())
    {
        const unsigned level = groundDecoration::getCoast();
        drawSwampPlants(*coastPlants_, level, groundDecoration::getCoastDensityFactor(level) * frame().farZoomKeep(1));
    }
    if(swampPlants_ && !swampPlants_->visible.empty())
    {
        const unsigned level = groundDecoration::getSwamp();
        drawSwampPlants(*swampPlants_, level, groundDecoration::getSwampDensityFactor(level) * frame().farZoomKeep(1));
    }
}

void TerrainHook::Plants::buildSwampPlants(const MapView& desc)
{
    if(water_ && water_->getSwampShore())
        swampData_ = buildPlants(desc, *water_->getSwampShore(), false);
}

void TerrainHook::Plants::buildCoastPlants(const MapView& desc)
{
    if(water_ && water_->getWaterShore())
        coastData_ = buildPlants(desc, *water_->getWaterShore(), true);
    if(coastData_)
    {
        std::array<unsigned, 5> counts{};
        for(unsigned stage = 0; stage < counts.size(); stage++)
            counts[stage] = groundDecoration::countCoastClumps(coastData_->clumps, stage);
        groundDecoration::reportCoastStats(counts, coastShoreNodes_);
    }
}

std::unique_ptr<SwampPlantsData> TerrainHook::Plants::buildPlants(const MapView& desc,
                                                                  const waterSurface::ShoreDistance& shore, bool coast)
{
    const MapView& r = view_;
    const MapPt size = r.size;
    const auto& terrain = r.terrain;
    // Water as the shore with the swamp sees it: water, ice floes and the swamp. The coast (reeds at lakes and seas):
    // water only, and only where the ground at the shore is meadow of the greenland (not sand, not the swamp)
    std::vector<bool> water(terrain.size() * 2), greenGround(terrain.size() * 2, false);
    for(unsigned i = 0; i < water.size(); i++)
    {
        const MapIdx<MapTerrain> t = terrain[i / 2][i % 2];
        const MapTerrain& td = desc.get(t);
        water[i] = coast ? (td.kind == MapTerrainKind::Water && !isFloeTerrain(desc, t)) :
                           (td.kind == MapTerrainKind::Water || isFloeTerrain(desc, t) || isSwampTerrain(desc, t));
        const MapLandscape& ls = desc.get(td.landscape);
        greenGround[i] = td.kind == MapTerrainKind::Land && ls.s2Id == 0 && !ls.isWinter
                         && td.is(MapTerrainFlag::Buildable) && !isSwampTerrain(desc, t);
    }
    const unsigned numNodes = static_cast<unsigned>(size.x) * size.y;
    std::vector<groundDecoration::SwampPlace> place(numNodes, groundDecoration::SwampPlace::Land);
    GRAPHICS_MOD_FOREACH_NODE(size)
    {
        const unsigned idx = r.vertexIdx(pt);
        const auto tri = [&](MapDir dir, unsigned j) { return r.vertexIdx(r.neighbour(pt, dir)) * 2 + j; };
        // (the 6 triangles around the node, as in buildDecoration)
        const std::array<unsigned, 6> around = {{idx * 2 + 1, idx * 2, tri(MapDir::West, 1), tri(MapDir::NorthWest, 0),
                                                 tri(MapDir::NorthWest, 1), tri(MapDir::NorthEast, 0)}};
        unsigned wet = 0;
        for(const unsigned t : around)
            wet += water[t] ? 1u : 0u;
        place[idx] = wet == 0 ? groundDecoration::SwampPlace::Land :
                                wet == 6 ? groundDecoration::SwampPlace::Water : groundDecoration::SwampPlace::Shore;
    }
    // Plants per node by its place, the distance to the land (in nodes) and the share of swamp. Water triangles take
    // the profiles of their corners, land triangles only the wet rim of their shore corners (land corners: nothing),
    // so the plants on land fade out within the triangles next to the water.
    // Coast: the nodes at a shore with only meadow around, and the water next to them (up to two nodes away)
    std::vector<bool> greenNear;
    // Coast: hops from a green shore node (0 at the shore, 1 and 2 on the next nodes), 255 elsewhere
    std::vector<uint8_t> ring(numNodes, 255);
    if(coast)
    {
        std::vector<bool> greenShore(numNodes, false);
        GRAPHICS_MOD_FOREACH_NODE(size)
        {
            const unsigned idx = r.vertexIdx(pt);
            if(place[idx] != groundDecoration::SwampPlace::Shore)
                continue;
            const auto tri = [&](MapDir dir, unsigned j) { return r.vertexIdx(r.neighbour(pt, dir)) * 2 + j; };
            const std::array<unsigned, 6> around = {{idx * 2 + 1, idx * 2, tri(MapDir::West, 1),
                                                     tri(MapDir::NorthWest, 0), tri(MapDir::NorthWest, 1),
                                                     tri(MapDir::NorthEast, 0)}};
            bool any = false, other = false;
            for(const unsigned t : around)
            {
                if(water[t])
                    continue;
                (greenGround[t] ? any : other) = true;
            }
            greenShore[idx] = any && !other;
        }
        greenNear = greenShore;
        for(unsigned i = 0; i < numNodes; i++)
            if(greenShore[i])
                ring[i] = 0;
        for(unsigned pass = 0; pass < 2; pass++)
        {
            std::vector<bool> grown = greenNear;
            GRAPHICS_MOD_FOREACH_NODE(size)
            {
                const unsigned idx = r.vertexIdx(pt);
                if(grown[idx])
                    continue;
                for(const MapDir dir : MAP_DIRS)
                {
                    if(greenNear[r.vertexIdx(r.neighbour(pt, dir))])
                    {
                        grown[idx] = true;
                        ring[idx] = static_cast<uint8_t>(pass + 1);
                        break;
                    }
                }
            }
            greenNear = std::move(grown);
        }
    }
    std::vector<std::array<float, groundDecoration::SWAMP_FLOATS>> nodes(numNodes), rim(numNodes);
    GRAPHICS_MOD_FOREACH_NODE(size)
    {
        const unsigned idx = r.vertexIdx(pt);
        if(place[idx] == groundDecoration::SwampPlace::Land)
            continue;
        if(coast && !greenNear[idx])
            continue;
        const float share = coast ? 1.f : shore.getNodeSwamp(pt.x, pt.y);
        const auto field = groundDecoration::getVariationField(pt.x, pt.y, size.x, size.y);
        const float dist = shore.getSmoothLandDistance(pt.x, pt.y);
        const auto profile = [&](groundDecoration::SwampPlace p, float d) {
            return coast ? groundDecoration::getCoastNodeProfile(p, d, field) :
                           groundDecoration::getSwampNodeProfile(p, d, share, field);
        };
        nodes[idx] = profile(place[idx], dist);
        if(place[idx] == groundDecoration::SwampPlace::Shore)
            rim[idx] = profile(groundDecoration::SwampPlace::Land, 0.f);
    }
    // Coast: the lake scale per node (the water bodies are the connected sets of nodes that are not land, the length of
    // the shore of a body is its number of shore nodes) and the tufts on the rim of the land
    std::vector<float> lakeScale;
    std::vector<std::array<float, groundDecoration::SWAMP_FLOATS>> edge;
    if(coast)
    {
        coastShoreNodes_ = 0;
        for(unsigned i = 0; i < numNodes; i++)
            coastShoreNodes_ += place[i] == groundDecoration::SwampPlace::Shore ? 1u : 0u;
        lakeScale.assign(numNodes, 1.f);
        std::vector<int> body(numNodes, -1);
        std::vector<unsigned> stack;
        for(unsigned start = 0; start < numNodes; start++)
        {
            if(place[start] == groundDecoration::SwampPlace::Land || body[start] >= 0)
                continue;
            std::vector<unsigned> members;
            unsigned shoreNodes = 0;
            body[start] = static_cast<int>(start);
            stack.push_back(start);
            while(!stack.empty())
            {
                const unsigned cur = stack.back();
                stack.pop_back();
                members.push_back(cur);
                shoreNodes += place[cur] == groundDecoration::SwampPlace::Shore ? 1u : 0u;
                const MapPt cp(static_cast<uint16_t>(cur % size.x), static_cast<uint16_t>(cur / size.x));
                for(const MapDir dir : MAP_DIRS)
                {
                    const unsigned nb = r.vertexIdx(r.neighbour(cp, dir));
                    if(place[nb] != groundDecoration::SwampPlace::Land && body[nb] < 0)
                    {
                        body[nb] = body[start];
                        stack.push_back(nb);
                    }
                }
            }
            const float scale = groundDecoration::getCoastLakeScale(shoreNodes);
            for(const unsigned m : members)
                lakeScale[m] = scale;
        }
        edge.assign(numNodes, {});
        GRAPHICS_MOD_FOREACH_NODE(size)
        {
            const unsigned idx = r.vertexIdx(pt);
            if(ring[idx] > 2)
                continue;
            const auto field = groundDecoration::getVariationField(pt.x, pt.y, size.x, size.y);
            edge[idx] = groundDecoration::getCoastRimNodeProfile(ring[idx], field);
        }
    }
    auto data = std::make_unique<SwampPlantsData>();
    data->firstClump.resize(terrain.size() * 2 + 1);
    for(unsigned t = 0; t < terrain.size() * 2; t++)
    {
        data->firstClump[t] = static_cast<unsigned>(data->clumps.size());
        const auto corners = terrainSurface::getCorners(size.x, size.y, t);
        const auto& from = water[t] ? nodes : rim;
        groundDecoration::addSwampClumps(data->clumps, t, {{from[corners[0]], from[corners[1]], from[corners[2]]}});
        if(coast)
        {
            // (the scale of the triangle: the largest of its corners that belong to a lake)
            float scale = 0.f;
            for(const unsigned c : corners)
                if(place[c] != groundDecoration::SwampPlace::Land)
                    scale = std::max(scale, lakeScale[c]);
            for(unsigned c = data->firstClump[t]; c < data->clumps.size(); c++)
                data->clumps[c].lake = scale > 0.f ? scale : 1.f;
            // Tufts on the rim of the land, on land triangles only
            if(!water[t])
            {
                const unsigned first = static_cast<unsigned>(data->clumps.size());
                groundDecoration::addSwampClumps(data->clumps, t,
                                                 {{edge[corners[0]], edge[corners[1]], edge[corners[2]]}}, 4000u);
                for(unsigned c = first; c < data->clumps.size(); c++)
                {
                    data->clumps[c].rim = true;
                    data->clumps[c].lake = scale > 0.f ? scale : 1.f;
                }
            }
        }
    }
    data->firstClump.back() = static_cast<unsigned>(data->clumps.size());
    if(data->clumps.empty())
        return nullptr;
    data->order = std::make_unique<clumpOrder::ClumpOrder>(size.x, static_cast<unsigned>(terrain.size() * 2));
    data->nodeStamp.assign(numNodes, 0u);
    data->blocked.assign(numNodes, false);
    data->blockedKnown.assign(numNodes, false);
    data->obstacles.assign(numNodes, tallGrass::Obstacle::None);
    return data;
}

void TerrainHook::Plants::drawSwampPlants(SwampPlantsData& sp, unsigned stage, float factor)
{
    const frameProfile::Scope profile(frameProfile::Plants);
    const MapView& r = view_;
    const auto start = std::chrono::steady_clock::now();
    // In a few small groups instead of evenly spread: the factor of the groups per node (made anew when their shape
    // changes)
    const bool clusters = decoClusters::isEnabled();
    bool clustersChanged = clusters != sp.builtClusters;
    if(clusters)
    {
        const decoClusters::Params params = decoClusters::getParams();
        if(sp.clusterField.empty() || params != sp.clusterParams)
        {
            sp.clusterField = decoClusters::makeField(r.size.x, r.size.y, params);
            sp.clusterParams = params;
            clustersChanged = true;
        }
    }
    // The clumps of the visible triangles back to front (by the height of the root on the screen), kept while the same
    // triangles are visible and over the frames for those that stay visible (clumpOrder)
    if(sp.visible != sp.builtFor || stage != sp.builtStage || factor != sp.builtFactor || clustersChanged) //-V550
    {
        sp.nodes.clear();
        for(const auto& it : sp.visible)
        {
            for(const unsigned node : terrainSurface::getCorners(r.size.x, r.size.y, it.first))
            {
                if(sp.nodeStamp[node] != sp.stamp)
                {
                    sp.nodeStamp[node] = sp.stamp;
                    sp.nodes.push_back(node);
                }
            }
        }
        if(stage != sp.builtStage || factor != sp.builtFactor || clustersChanged) //-V550
            sp.order->clear();
        sp.order->update(sp.visible, [&](unsigned tri, const MapPos& offset, clumpOrder::Clumps& out) {
            for(unsigned c = sp.firstClump[tri]; c < sp.firstClump[tri + 1]; c++)
            {
                const groundDecoration::SwampClump& clump = sp.clumps[c];
                // (the coast from its third stage on: scaled by the size of the lake, the tufts on the rim of the land
                // only at the fourth; the swamp has neither and stages up to 2)
                if(clump.rim && stage < groundDecoration::COAST_RIM)
                    continue;
                const float b2 = 1.f - clump.b0 - clump.b1;
                float gain = 1.f;
                if(clusters)
                {
                    const auto corners = terrainSurface::getCorners(r.size.x, r.size.y, tri);
                    gain = clump.b0 * sp.clusterField[corners[0]] + clump.b1 * sp.clusterField[corners[1]]
                           + b2 * sp.clusterField[corners[2]];
                }
                if(clump.presence >= factor * gain * (stage >= groundDecoration::COAST_SCALED ? clump.lake : 1.f))
                    continue;
                const float y = clump.b0 * r.corner(tri, 0).y + clump.b1 * r.corner(tri, 1).y + b2 * r.corner(tri, 2).y
                                + static_cast<float>(offset.y);
                out.emplace_back(y, c);
            }
        });
        sp.builtFor = sp.visible;
        sp.builtStage = stage;
        sp.builtFactor = factor;
        sp.builtClusters = clusters;
    }
    const std::vector<std::pair<unsigned, MapPos>>& order = sp.order->getOrder();
    // Left out where the game shows something on the ground (as the grass), with the groups also next to the
    // decoration placed on the map (its bushes, reeds and stones stay readable)
    const bool keepOff = clusters && reg::value(reg::Key::deco_clusters_keep_off) != 0;
    game_.refreshBlocked(sp.nodes, sp.blocked, sp.blockedKnown, nullptr, keepOff ? &sp.obstacles : nullptr);
    const auto isFree = [&sp, keepOff](unsigned node) {
        return !sp.blocked[node] && (!keepOff || sp.obstacles[node] != tallGrass::Obstacle::Small);
    };
    // Four vertices per clump around its root on its triangle (positions, shading and the free share of the corners
    // weighted at the root: follows the heights and the shading of the map)
    sp.vertices.resize(order.size() * 4);
    for(unsigned k = 0; k < order.size(); k++)
    {
        const groundDecoration::SwampClump& clump = sp.clumps[order[k].first];
        const MapPos& offset = order[k].second;
        const unsigned tri = clump.triangle;
        const auto corners = terrainSurface::getCorners(r.size.x, r.size.y, tri);
        const std::array<float, 3> b = {{clump.b0, clump.b1, 1.f - clump.b0 - clump.b1}};
        float x = static_cast<float>(offset.x), y = static_cast<float>(offset.y), shade = 0.f, free = 0.f;
        for(unsigned i = 0; i < 3; i++)
        {
            x += b[i] * r.corner(tri, i).x;
            y += b[i] * r.corner(tri, i).y;
            shade += b[i] * r.shade(tri, i);
            free += isFree(corners[i]) ? b[i] : 0.f;
        }
        const std::array<float, 3> ext = groundDecoration::getSwampClumpExtent(clump.kind, clump.height);
        const float kind = static_cast<float>(static_cast<unsigned>(clump.kind));
        for(unsigned v = 0; v < 4; v++)
        {
            groundDecoration::SwampVertex& out = sp.vertices[k * 4 + v];
            out.x = x + ((v & 1) ? ext[0] : -ext[0]);
            out.y = y + ((v & 2) ? ext[2] : -ext[1]);
            out.r = shade;
            out.g = free;
            out.b = 0.f;
            out.rootX = x;
            out.rootY = y;
            out.height = clump.height;
            out.kind = kind;
            out.random = clump.random;
        }
    }
    groundDecoration::reportSwampFrame(
      static_cast<unsigned>(order.size()),
      std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
    groundDecoration::drawSwamp(frame(), sp.vertices, textureColorDivisor_);
}
} // namespace graphicsMod
