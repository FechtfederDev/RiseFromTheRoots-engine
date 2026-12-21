// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CaptureMask.h"
#include "RttrForeachPt.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/TerrainHook.layers.h"
#include "graphicsMod/TerrainSnow.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/terrain/GroundSurface.h"
#include "graphicsMod/terrain/MountainLook.h"
#include "graphicsMod/terrain/NodeCache.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "world/GameWorldViewer.h"
#include "world/MapGeometry.h"
#include <algorithm>

// The ground layer of the terrain hook: the terrain surface shader for land, mountains and snow
// (graphicsMod/TerrainSurface: variation, materials, fine detail and its calm zone), the soft transitions between the
// terrains and the coast (soft beaches, the water layer on the land, its swash over the roads).

namespace graphicsMod {

using terrainKinds::getWaterLandscape;
using terrainKinds::isIceTerrain;

/// Data of the terrain surface shader (graphicsMod/TerrainSurface): the ground built per map and what the frames build
/// from it
struct TerrainSurfaceData : GroundSurface
{
    explicit TerrainSurfaceData(GroundSurface surface) : GroundSurface(std::move(surface)) {}

    /// Overlay triangles of the visible soft transitions per terrain on top, rebuilt every frame
    std::vector<std::vector<terrainSurface::OverlayVertex>> overlays;
    /// Coast: the vertices of the visible water layers rebuilt every frame
    std::vector<waterSurface::ShoreEdgeVertex> shoreVertices;
    /// Calm zone of the fine detail (terrainDetail::getCalmZone): per vertex of the arrays of the renderer (3 per
    /// triangle, the edges stay 0) the calm attribute and per node its state (calmNodes) in the frame calmStamp
    std::vector<float> calm;
    struct CalmNode
    {
        /// Calm of the node (from what the game shows on the ground around it, Map::occupancy), valid in the frame
        /// calmStamp
        float calm = 0.f;
        unsigned calmStamp = 0;
    };
    std::vector<CalmNode> calmNodes;
    unsigned calmStamp = 0;
    /// Vertices of the overlays (groups: the terrains) and of the water layer of the coast (one group) kept over the
    /// frames (nodeCache), the calm per vertex of the triangles they were built with and the inputs that are the same
    /// for all nodes (set of transitions, calm zone, snow look and its version)
    std::unique_ptr<nodeCache::NodeCache> overlayCache, shoreCache;
    std::vector<float> builtCalm;
    std::array<unsigned, 5> cacheKey = {};
};

TerrainHook::Ground::Ground(Map& map, const Water* water) : Layer(map), water_(water) {}

TerrainHook::Ground::~Ground()
{
    // The ground of this map is no longer drawn
    frame::detail::edit().world.hdGround = false;
    frame::detail::edit().world.sandPaint = nullptr;
}

unsigned TerrainHook::Ground::getKey() const
{
    // The snow blends softly only with the snow look, the ground only walked on only with its soft border
    return (terrainSnow::isOn() ? 1u : 0u) | (terrainSurface::getDesertEdge() > 0 ? 2u : 0u);
}

bool TerrainHook::Ground::isRebuildDue() const
{
    return terrainSurface::isShown(frame());
}

void TerrainHook::Ground::build()
{
    const MapView& r = view_;
    auto data = std::make_unique<TerrainSurfaceData>(
      groundSurface::build(r, game_, {water_ && water_->getWaterShore(), water_ && water_->getSwampShore()}));
    groundSurface::setLavaFields(r, data->lavaGround);
    data->overlays.resize(r.getNumTerrains());
    data->calm.assign(r.numTriangles * 3u, 0.f);
    data->calmNodes.assign(r.size.x * r.size.y, TerrainSurfaceData::CalmNode());
    data->builtCalm.assign(r.size.x * r.size.y * 6u, 0.f);
    data->overlayCache = std::make_unique<nodeCache::NodeCache>(
      r.size.x, r.size.y, sizeof(terrainSurface::OverlayVertex), r.getNumTerrains());
    data->shoreCache =
      std::make_unique<nodeCache::NodeCache>(r.size.x, r.size.y, sizeof(waterSurface::ShoreEdgeVertex), 1);
    surfaceData_ = std::move(data);
    generation_++;
}

void TerrainHook::Ground::beginFrame(const frame::FrameContext& context)
{
    // Soft transitions of the terrain surface shader instead of the edges between soft terrains
    surface_ = terrainSurface::isShown(context) ? surfaceData_.get() : nullptr;
    updateHdPaints();
    // (the sprites draw their ground parts in the color of the HD ground under them, spriteHook)
    frame::detail::edit().world.hdGround =
      helpers::containsIf(hdPaints_, [](const hdGround::Paint& paint) { return paint.tile != nullptr; });
    // (the ground patches of the objects in the sand of the landscape)
    frame::detail::edit().world.sandPaint = getSandPaint();
    frame::detail::edit().world.groundPeriodPx = {{period_[0], period_[1] * frame::GROUND_Y_SCALE}};
    softTransitions_ = surface_ && terrainSurface::isBlendShown(context);
    // (and the coast: soft beaches, edge of the water on the land)
    coast_ = softTransitions_ && terrainSurface::isCoastShown(context) && surface_->coastWater && water_
             && water_->getWaterShore() && waterSurface::isShown(context);
    // (and the swamp as water: only with the coast, which makes its edges soft)
    swamp_ = coast_ && water_->getSwampShore() && waterSurface::getSwamp() > 0;
    // (and the ice floes drawn by the water shader: also only with the coast)
    floes_ = coast_ && !swamp_ && water_->getFloeShore() && waterSurface::getFloes() > 0;
    rockSeam_ = softTransitions_ && mountainLook::hasSeam() && !surface_->rockBorder.empty();
    map_.swamp = swamp_;
    map_.floes = floes_;
    map_.floeIce = floes_ ? getFloeIce() : waterSurface::FloeIce();
    // (the mask pass shows no water surface: the G-buffer marks the swamp as the frame drawn in colour showed it)
    if(!captureMask::isActive())
        map_.swampShown = swamp_;
    blendSet_ = coast_ ? (swamp_ ? 2 : 1) : 0;
    // The fine detail fades out far out with the far zoom simplification of the second level (far_zoom_lod)
    terrainDetail::setFarKeep(context.farZoomKeep(2));
    // Calm zone of the fine detail around objects on the ground (a new stamp: the calm of the nodes is new)
    calmZone_ = surface_ && viewer_ && terrainDetail::isOn() && terrainDetail::getFarKeep() > 0.f
                && terrainDetail::getCalmZone(terrainDetail::getStyle()) > 0.f;
    if(calmZone_ && ++surface_->calmStamp == 0)
    {
        for(auto& node : surface_->calmNodes)
            node.calmStamp = 0;
        surface_->calmStamp = 1;
    }
    // (the vertices of the visible nodes kept over the frames, or built again in each)
    cached_ = softTransitions_ && nodeCache::isOn();
    prepared_ = false;
    if(cached_)
    {
        surface_->overlayCache->beginFrame();
        surface_->shoreCache->beginFrame();
    } else if(softTransitions_)
    {
        for(auto& overlays : surface_->overlays)
            overlays.clear();
        surface_->shoreVertices.clear();
    }
}

void TerrainHook::Ground::addNode(unsigned firstTriangle, const MapPos& posOffset)
{
    const unsigned width = view_.size.x, height = view_.size.y;
    const unsigned x = firstTriangle / 2 % width, y = firstTriangle / 2 / width;
    if(calmZone_)
    {
        // The corners of both triangles (terrainSurface::getCorners): the node, its neighbours SW and SE, the node, SE
        // and E
        const bool odd = (y & 1u) != 0;
        const unsigned south = y + 1 == height ? 0 : y + 1;
        const unsigned west = (x == 0 ? width : x) - 1, east = x + 1 == width ? 0 : x + 1;
        // (most of them are known in this frame already, from the nodes before)
        const auto calmOf = [&](const unsigned cx, const unsigned cy) {
            const TerrainSurfaceData::CalmNode& it = surface_->calmNodes[cy * width + cx];
            return it.calmStamp == surface_->calmStamp ? it.calm : getNodeCalm(cx, cy);
        };
        const float node = calmOf(x, y), sw = calmOf(odd ? x : west, south), se = calmOf(odd ? east : x, south),
                    e = calmOf(east, y);
        float* calm = &surface_->calm[firstTriangle * 3];
        calm[0] = node;
        calm[1] = sw;
        calm[2] = se;
        calm[3] = node;
        calm[4] = se;
        calm[5] = e;
        // (the kept overlays were built with another calm)
        if(cached_ && !std::equal(calm, calm + 6, &surface_->builtCalm[firstTriangle * 3]))
            surface_->overlayCache->invalidate(x, y);
    }
    if(cached_)
    {
        surface_->overlayCache->addNode(x, y, posOffset.x, posOffset.y);
        if(coast_)
            surface_->shoreCache->addNode(x, y, posOffset.x, posOffset.y);
    } else if(softTransitions_)
    {
        for(const unsigned tri : {firstTriangle, firstTriangle + 1})
            addOverlays(tri, posOffset, &surface_->overlays, &surface_->shoreVertices);
    }
}

void TerrainHook::Ground::trianglesChanged(unsigned node)
{
    if(!surfaceData_)
        return;
    const unsigned x = node % view_.size.x, y = node / view_.size.x;
    surfaceData_->overlayCache->invalidate(x, y);
    surfaceData_->shoreCache->invalidate(x, y);
}

void TerrainHook::Ground::prepareCaches()
{
    if(prepared_)
        return;
    prepared_ = true;
    TerrainSurfaceData& s = *surface_;
    const MapView& r = view_;
    const unsigned width = r.size.x;
    // The inputs that are the same for all nodes changed: all vertices again (room in the buffer objects for those of
    // the whole map in this set of transitions, at most 64 MB each)
    const bool field = snow_ && (snow_->isShown() || snow_->isRockShown());
    const std::array<unsigned, 5> key = {{blendSet_ + 1u, calmZone_ ? 1u : 0u,
                                          snow_ ? (snow_->isShown() ? 1u : 0u) | (snow_->isRockShown() ? 2u : 0u) : 0u,
                                          field ? snow_->getVersion() : 0u,
                                          (rockSeam_ ? 1u : 0u) | (floes_ ? 2u : 0u)}};
    if(key != s.cacheKey)
    {
        s.cacheKey = key;
        s.overlayCache->clear();
        s.shoreCache->clear();
        std::size_t overlays = 0, shore = 0;
        for(unsigned tri = 0; tri < 2u * r.size.x * r.size.y; tri++)
        {
            const auto range = s.transitions[blendSet_].getOverlays(tri);
            for(auto* overlay = range.first; overlay != range.second; ++overlay)
                (coast_ && overlay->terrain == *s.coastWater ? shore : overlays)++;
        }
        constexpr std::size_t MAX_BYTES = std::size_t(64) << 20;
        s.overlayCache->setCapacity(std::min(MAX_BYTES, overlays * 3 * sizeof(terrainSurface::OverlayVertex) * 5 / 4));
        s.shoreCache->setCapacity(std::min(MAX_BYTES, shore * 3 * sizeof(waterSurface::ShoreEdgeVertex) * 5 / 4));
    }
    // Overlays per terrain of both triangles of a node (in the vectors of every frame, which stay empty otherwise)
    s.overlayCache->prepare([&](unsigned x, unsigned y, int offsetX, int offsetY, nodeCache::Sink& sink) {
        const unsigned first = (y * width + x) * 2;
        bool calmChanged = false;
        for(const unsigned tri : {first, first + 1})
        {
            for(unsigned i = 0; i < 3; i++)
            {
                const float calm = calmZone_ ? s.calm[tri * 3 + i] : 0.f;
                calmChanged = calmChanged || calm != s.builtCalm[tri * 3 + i];
                if(!nodeCache::isCheckBuild())
                    s.builtCalm[tri * 3 + i] = calm;
            }
            addOverlays(tri, MapPos(offsetX, offsetY), &s.overlays, nullptr);
        }
        // (the node at another offset was built with the calm before: built again there, this entry stays valid)
        if(calmChanged && !nodeCache::isCheckBuild())
            s.overlayCache->invalidate(x, y);
        for(unsigned t = 0; t < s.overlays.size(); t++)
        {
            if(s.overlays[t].empty())
                continue;
            sink.add(t, s.overlays[t].data(), static_cast<unsigned>(s.overlays[t].size()));
            s.overlays[t].clear();
        }
    });
    if(coast_)
    {
        s.shoreCache->prepare([&](unsigned x, unsigned y, int offsetX, int offsetY, nodeCache::Sink& sink) {
            const unsigned first = (y * width + x) * 2;
            for(const unsigned tri : {first, first + 1})
                addOverlays(tri, MapPos(offsetX, offsetY), nullptr, &s.shoreVertices);
            if(!s.shoreVertices.empty())
                sink.add(0, s.shoreVertices.data(), static_cast<unsigned>(s.shoreVertices.size()));
            s.shoreVertices.clear();
        });
    }
}

bool TerrainHook::Ground::hasShoreVertices()
{
    if(!cached_)
        return !surface_->shoreVertices.empty();
    prepareCaches();
    return surface_->shoreCache->hasRuns(0);
}

void TerrainHook::Ground::draw(Stage stage)
{
    switch(stage)
    {
        case Stage::Transitions:
            if(softTransitions_)
            {
                if(cached_)
                    prepareCaches();
                drawTransitions();
            }
            break;
        // The water layer of the coast on top, drawn with the water of the landscape
        case Stage::CoastWater:
            if(coast_ && hasShoreVertices())
                drawCoastWater(false);
            break;
        case Stage::Swash:
            if(coast_ && surface_ && hasShoreVertices() && waterSurface::getSurf() != 0)
                drawCoastWater(true);
            break;
        default: break;
    }
}

bool TerrainHook::Ground::hasSnow() const
{
    return surfaceData_ && surfaceData_->hasSnow;
}

bool TerrainHook::Ground::hasRock() const
{
    return surfaceData_ && helpers::containsIf(surfaceData_->mountainLooks, [](const terrainMountain::Look& look) {
               return look.rock;
           });
}

const std::vector<terrainMountain::Look>& TerrainHook::Ground::getMountainLooks() const
{
    return surfaceData_->mountainLooks;
}

bool TerrainHook::Ground::isLavaGround(unsigned terrain) const
{
    return surfaceData_ && terrain < surfaceData_->lavaGround.size() && surfaceData_->lavaGround[terrain];
}

const std::vector<bool>* TerrainHook::Ground::getReplacedEdges(unsigned& firstEdge) const
{
    // (the mask of the look: no edges between the swamp and the water, as the image shows them)
    if(!softTransitions_ && frame().isMaskPass() && map_.swampShown && surfaceData_)
    {
        firstEdge = surfaceData_->firstEdge;
        return &surfaceData_->swampWaterEdges;
    }
    if(!softTransitions_)
        return nullptr;
    firstEdge = surface_->firstEdge;
    return &surface_->softEdges[blendSet_];
}

void TerrainHook::Ground::openScope(std::optional<terrainSurface::DrawScope>& terrain,
                                    std::optional<terrainDetail::CalmScope>& calm,
                                    std::optional<terrainMountain::AttributeScope>& mount, MapIdx<MapTerrain> t,
                                    bool waterActive) const
{
    // Terrain surface shader (large scale variation) for land, mountains and snow
    const TerrainSurfaceData* surface = surface_;
    if(surface && surface->materials[t.value] && !waterActive)
    {
        const terrainMountain::Look look = getMountainLook(t);
        terrain.emplace(frame(), *surface->materials[t.value], period_, textureColorDivisor_, false,
                        surface->details[t.value], surface->textureExtents[t.value], look, surface->lavaGround[t.value],
                        surface->meadow[t.value] ? &*surface->meadow[t.value] : nullptr, getHdPaint(t));
        if(calmZone_)
            calm.emplace(surface->calm.data());
        if(snow_ && snow_->isShown() && *surface->materials[t.value] == terrainSurface::Material::Snow)
            mount.emplace(snow_->getAttributes().data());
        else if(look.rock)
            mount.emplace(snow_->getRockAttributes().data());
    }
}

void TerrainHook::Ground::openEdgeScope(std::optional<terrainSurface::DrawScope>& terrain,
                                        MapIdx<MapEdgeType> edge) const
{
    // Edges of land, mountains and snow with the variation of the terrain surface shader and the HD ground
    const TerrainSurfaceData* surface = surface_;
    if(!surface)
        return;
    const auto look = terrainKinds::getEdgeLook(
      view_, edge, [surface](MapIdx<MapTerrain> t) { return surface->materials[t.value].has_value(); },
      [this](MapIdx<MapTerrain> t) { return getHdPaint(t) != nullptr; });
    if(!look)
        return;
    const MapIdx<MapTerrain> t = look->terrain;
    // (the edges of the rock get the colour of the mountains, not the field of its material)
    terrainMountain::Look mountain;
    mountain.isRockTerrain = surface->mountainLooks[t.value].rock;
    // (the edge textures of the cobble ground get its tone and scorch, not the contrast and the relief)
    terrain.emplace(frame(), *surface->materials[t.value], period_, textureColorDivisor_, true,
                    surface->details[t.value], std::array<float, 2>{{0.f, 0.f}}, mountain, surface->lavaGround[t.value],
                    nullptr, look->isHd ? getHdPaint(t) : nullptr);
}

void TerrainHook::Ground::drawTransitions()
{
    const MapView& desc = view_;
    TerrainSurfaceData* const surface = surface_;
    // Overlays of the soft transitions (positions include the offsets): land first, then the ice with a sharp border
    // to the land, as the layers of the coast
    for(const bool ice : {false, true})
    {
        for(const uint16_t id : surface->drawOrder)
        {
            const MapIdx<MapTerrain> t(id);
            const auto& overlays = surface->overlays[t.value];
            const bool empty = cached_ ? !surface->overlayCache->hasRuns(t.value) : overlays.empty();
            if(empty || !surface->materials[t.value] || isIceTerrain(desc, t) != ice)
                continue;
            VIDEODRIVER.bindTexture(getTexture(renderer_, t));
            const terrainSurface::DrawScope terrainScope(
              frame(), *surface->materials[t.value], period_, textureColorDivisor_, false, surface->details[t.value],
              surface->textureExtents[t.value], getMountainLook(t), surface->lavaGround[t.value],
              surface->meadow[t.value] ? &*surface->meadow[t.value] : nullptr, getHdPaint(t));
            // (the ground only walked on with its narrower border; ice then blends with the land, otherwise its border
            // stays sharp)
            const auto drawOverlays = [&](bool sharp, float narrowing) {
                if(cached_)
                {
                    const nodeCache::NodeCache& cache = *surface->overlayCache;
                    terrainScope.drawOverlays(cache.getBuffer(), cache.getFirsts(t.value), cache.getCounts(t.value),
                                              sharp, narrowing);
                } else
                    terrainScope.drawOverlays(overlays, sharp, narrowing);
            };
            if(surface->walkOnly[t.value])
                drawOverlays(false, terrainSurface::getDesertEdgeNarrowing(terrainSurface::getDesertEdge()));
            else
                drawOverlays(ice && coast_, 1.f);
        }
    }
}

void TerrainHook::Ground::drawCoastWater(bool swashOnly)
{
    // (positions include the offsets; the swash: the same water layer of the coast as in the overlays, only its swash)
    TerrainSurfaceData* const surface = surface_;
    const MapIdx<MapTerrain> w(*surface->coastWater);
    const waterSurface::DrawScope waterScope(frame(), *shore(), getTexture(renderer_, w), period_, textureColorDivisor_,
                                             getWaterLandscape(view_, w), false, &map_.floeIce);
    const auto drawShore = [&](bool swash) {
        if(cached_)
        {
            const nodeCache::NodeCache& cache = *surface->shoreCache;
            waterScope.drawShoreEdge(cache.getBuffer(), cache.getFirsts(0), cache.getCounts(0), swash);
        } else
            waterScope.drawShoreEdge(surface->shoreVertices, swash);
    };
    if(!swashOnly)
        drawShore(false);
    else if(waterScope.hasSurf())
        drawShore(true);
}

float TerrainHook::Ground::getNodeCalm(const unsigned x, const unsigned y)
{
    TerrainSurfaceData& s = *surface_;
    const unsigned width = view_.size.x, height = view_.size.y;
    const unsigned node = y * width + x;
    const unsigned stamp = s.calmStamp;
    TerrainSurfaceData::CalmNode* nodes = s.calmNodes.data();
    if(nodes[node].calmStamp == stamp)
        return nodes[node].calm;
    // Occupied by the game (asked again as the other layers ask, Map::occupancy)
    const GroundOccupancy& occupancy = map_.occupancy;
    const auto occupied = [&](const unsigned n) {
        if(occupancy.isDue(n))
            map_.gameView.askOccupied(n);
        return occupancy.get(n).occupied ? 1u : 0u;
    };
    // The six neighbours (MapView::neighbour: every second row is shifted by half a triangle to the left)
    const bool odd = (y & 1u) != 0;
    const unsigned row = y * width, north = ((y == 0 ? height : y) - 1) * width,
                   south = (y + 1 == height ? 0 : y + 1) * width;
    const unsigned west = (x == 0 ? width : x) - 1, east = x + 1 == width ? 0 : x + 1;
    const unsigned left = odd ? x : west, right = odd ? east : x;
    const unsigned neighbours = occupied(row + west) + occupied(north + left) + occupied(north + right)
                                + occupied(row + east) + occupied(south + right) + occupied(south + left);
    const float calm = terrainDetail::getNodeCalm(occupied(node) != 0, neighbours);
    nodes[node].calm = calm;
    nodes[node].calmStamp = stamp;
    return calm;
}

bool TerrainHook::Ground::hasMaterial(MapIdx<MapTerrain> t) const
{
    return surface_ && surface_->materials[t.value].has_value();
}

terrainMountain::Look TerrainHook::Ground::getMountainLook(MapIdx<MapTerrain> t) const
{
    if(!surface_)
        return terrainMountain::Look();
    const terrainMountain::Look& look = surface_->mountainLooks[t.value];
    // Snow: only the mean color of its texture; below 0 for snow that is not shown (the snow look off)
    if(surface_->materials[t.value] == terrainSurface::Material::Snow)
    {
        terrainMountain::Look snow;
        snow.meanColor = snow_ && snow_->isShown() ? look.meanColor : std::array<float, 3>{{-1.f, -1.f, -1.f}};
        return snow;
    }
    // Rock with its material: the field of the heights is bound for it
    terrainMountain::Look rock;
    rock.rock = look.rock && snow_ && snow_->isRockShown();
    rock.isRockTerrain = look.rock;
    return rock;
}

void TerrainHook::Ground::addOverlays(unsigned triangle, const MapPos& posOffset,
                                      std::vector<std::vector<terrainSurface::OverlayVertex>>* overlays,
                                      std::vector<waterSurface::ShoreEdgeVertex>* shoreVertices)
{
    const MapView& r = view_;
    TerrainSurfaceData* const surface = surface_;
    const auto range = surface->transitions[blendSet_].getOverlays(triangle);
    std::array<std::array<float, 2>, 3> pos, tex;
    std::array<std::array<float, 3>, 3> color;
    for(auto* overlay = range.first; overlay != range.second; ++overlay)
    {
        if(coast_ && overlay->terrain == *surface->coastWater)
        {
            if(!shoreVertices)
                continue;
            // The water layer of the coast, drawn with the water surface
            const auto corners = terrainSurface::getCorners(r.size.x, r.size.y, triangle);
            const unsigned cs = swamp_ ? 1 : 0;
            waterSurface::ShoreEdgeLayer layer;
            std::array<float, 3> shade;
            for(unsigned i = 0; i < 3; i++)
            {
                pos[i] = {{r.corner(triangle, i).x + posOffset.x, r.corner(triangle, i).y + posOffset.y}};
                shade[i] = r.shade(triangle, i);
                layer.value[i] = overlay->value[i];
                layer.below[i] = overlay->total[i];
                layer.ice[i] = surface->iceShare[cs][corners[i]];
                layer.sand[i] = surface->sandShare[cs][corners[i]];
                layer.rays[i] = surface->shoreRays[cs][corners[i]];
            }
            layer.keep = overlay->keep;
            // Neighbour across the edge opposite corner i (triangle 0: SW-SE, node-SE, node-SW; triangle 1: SE-E,
            // node-E, node-SE)
            const MapPt pt(static_cast<uint16_t>(triangle / 2 % r.size.x),
                           static_cast<uint16_t>(triangle / 2 / r.size.x));
            const auto idx = [&](MapDir dir) { return r.vertexIdx(r.neighbour(pt, dir)); };
            const std::array<unsigned, 3> across =
              triangle % 2u == 0 ?
                std::array<unsigned, 3>{{idx(MapDir::SouthWest) * 2 + 1, triangle + 1, idx(MapDir::West) * 2 + 1}} :
                std::array<unsigned, 3>{{idx(MapDir::East) * 2, idx(MapDir::NorthEast) * 2, triangle - 1}};
            const bool water = surface->coastWaterTriangle[cs][triangle];
            layer.water = water;
            for(unsigned i = 0; i < 3; i++)
            {
                const bool other = surface->coastWaterTriangle[cs][across[i]];
                layer.edges[i] = water && other ? 1 : (!water && !other ? -1 : 0);
            }
            waterSurface::appendShoreEdge(*shoreVertices, *shore(), triangle, layer, pos, shade);
            continue;
        }
        if(!overlays)
            continue;
        const MapTerrain& other = r.get(MapIdx<MapTerrain>(overlay->terrain));
        const auto& coords = triangle % 2u == 0 ? other.rsuCoords : other.usdCoords;
        for(unsigned i = 0; i < 3; i++)
        {
            pos[i] = {{r.corner(triangle, i).x + posOffset.x, r.corner(triangle, i).y + posOffset.y}};
            tex[i] = {{coords[i].x, coords[i].y}};
            color[i] = r.color(triangle, i);
        }
        std::array<float, 3> beachBorder = {{0.f, 0.f, 0.f}}, rockBorder = {{0.f, 0.f, 0.f}};
        if(coast_ || rockSeam_)
        {
            const auto corners = terrainSurface::getCorners(r.size.x, r.size.y, triangle);
            for(unsigned i = 0; i < 3; i++)
            {
                beachBorder[i] = coast_ ? surface->beachBorder[corners[i]] : 0.f;
                rockBorder[i] = rockSeam_ ? surface->rockBorder[corners[i]] : 0.f;
            }
        }
        std::array<float, 3> calm = {{0.f, 0.f, 0.f}};
        if(calmZone_)
            calm = {{surface->calm[triangle * 3], surface->calm[triangle * 3 + 1], surface->calm[triangle * 3 + 2]}};
        std::array<std::array<float, 4>, 3> mount = {};
        if(snow_ && (snow_->isShown() || snow_->isRockShown()))
        {
            // (rock with its material: the field of the rock, see SnowLayer::getRockAttributes)
            const std::vector<float>& field = snow_->isRockShown() && surface->mountainLooks[overlay->terrain].rock ?
                                                snow_->getRockAttributes() :
                                                snow_->getAttributes();
            for(unsigned i = 0; i < 3; i++)
                std::copy_n(&field[(triangle * 3 + i) * 4], 4, mount[i].begin());
        }
        terrainSurface::appendOverlay((*overlays)[overlay->terrain], *overlay, pos, tex, color, beachBorder, calm,
                                      mount, rockBorder);
    }
}
} // namespace graphicsMod
