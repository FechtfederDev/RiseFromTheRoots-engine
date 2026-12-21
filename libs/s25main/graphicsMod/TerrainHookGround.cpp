// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CaptureMask.h"
#include "RttrForeachPt.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/TerrainHook.layers.h"
#include "graphicsMod/TerrainLavaGround.h"
#include "graphicsMod/TerrainSnow.h"
#include "graphicsMod/WorldLook.h"
#include "graphicsMod/core/ColorMatrix.h"
#include "graphicsMod/core/TriangleBorder.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/lavaglow/LavaGlow.h"
#include "graphicsMod/terrain/MountainLook.h"
#include "graphicsMod/terrain/NodeCache.h"
#include "hd/HdAssets.h"
#include "hd/HdPackages.h"
#include "hd/HdPng.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "world/GameWorldViewer.h"
#include "world/MapGeometry.h"
#include "s25util/Log.h"
#include <algorithm>

// The ground layer of the terrain hook: the terrain surface shader for land, mountains and snow
// (graphicsMod/TerrainSurface: variation, materials, fine detail and its calm zone), the soft transitions between the
// terrains and the coast (soft beaches, the water layer on the land, its swash over the roads).

namespace graphicsMod {

using terrainKinds::getWaterLandscape;
using terrainKinds::isFloeTerrain;
using terrainKinds::isIceTerrain;
using terrainKinds::isRockTerrain;
using terrainKinds::isSwampTerrain;
using terrainKinds::isWalkOnly;

using terrainSurface::SoftLayer;

namespace {
    constexpr uint8_t orderOf(SoftLayer layer) { return static_cast<uint8_t>(layer); }
} // namespace

/// Data of the terrain surface shader (graphicsMod/TerrainSurface)
struct TerrainSurfaceData
{
    /// Material per terrain, nullopt: drawn without the shader (water, lava, animated terrain)
    std::vector<std::optional<terrainSurface::Material>> materials;
    /// Kind of fine detail of the ground per terrain (terrainDetail)
    std::vector<terrainDetail::Kind> details;
    /// Per terrain: the cobble ground at the lava (terrainLavaGround)
    std::vector<bool> lavaGround;
    /// Per terrain: the palette of the mountain meadow of the greenland (terrainMountainMeadow), nullopt: not it
    std::vector<std::optional<terrainMountainMeadow::Palette>> meadow;
    /// Largest texture coordinates of each terrain (its region in its texture) for the smooth magnification
    std::vector<std::array<float, 2>> textureExtents;
    /// Soft transitions without (terrain_blend 1) and with the beaches (terrain_blend 2, coast), the latter also with
    /// the swamp as water (waterSurface::getSwamp)
    std::array<terrainSurface::Transitions, 3> transitions;
    /// Per edge triangle (index - firstEdge): edge between two soft terrains, replaced by the soft transition (without
    /// and with the beaches, with the swamp as water)
    std::array<std::vector<bool>, 3> softEdges;
    unsigned firstEdge = 0;
    /// Overlay triangles of the visible soft transitions per terrain on top, rebuilt every frame
    std::vector<std::vector<terrainSurface::OverlayVertex>> overlays;
    /// Terrain ids in the order their overlays are drawn (by family, then by id, as Transitions orders the layers)
    std::vector<uint16_t> drawOrder;
    /// Per terrain: ground only walked on that blends softly by terrainSurface::getDesertEdge (its narrower border)
    std::vector<bool> walkOnly;
    /// Coast (transitions[1], needs the water surface): all water but ice floes is one layer with this id, drawn with
    /// the water surface on top of the others; share of ice among the land around each node; the vertices of the
    /// visible water layers rebuilt every frame
    /// (these per set of the coast: without and with the swamp as water)
    std::optional<uint16_t> coastWater;
    std::array<std::vector<bool>, 2> coastWaterTriangle;
    /// Coast: per node the edges between water and other triangles (triangleBorder::getRays, the edge of ice)
    std::array<std::vector<uint8_t>, 2> shoreRays;
    std::array<std::vector<float>, 2> iceShare;
    /// Share of sand of the land around each node (the kind of shore of the coast)
    std::array<std::vector<float>, 2> sandShare;
    /// Coast: per node 1 where beach and land meet close to water (the border gets wider with tufts, appendOverlay)
    std::vector<float> beachBorder;
    /// Per node 1 where rock and other land meet and next to it (mountainLook::getBorder): the border of the rock with
    /// patches and flecks
    std::vector<float> rockBorder;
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
    /// Per terrain the mean color of the snow texture and whether it is rock; the map has snow terrain built with the
    /// snow look (soft, the top layer: the snow layer builds the field of the heights for it, TerrainHook::Snow)
    std::vector<terrainMountain::Look> mountainLooks;
    bool hasSnow = false;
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
    buildSurface(view_, view_.numTriangles);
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
        swampShown_ = swamp_;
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

namespace {
    hdGround::Image decodePng(const std::string& path)
    {
        const libsiedler2::PixelBufferBGRA buffer = hdAssets::loadPng(path);
        hdGround::Image image;
        image.width = buffer.getWidth();
        image.height = buffer.getHeight();
        const uint8_t* pixels = buffer.getPixelPtr();
        if(pixels)
            image.bgra.assign(pixels, pixels + (static_cast<size_t>(image.width) * image.height * 4u));
        return image;
    }

    /// What the HD ground is drawn from: the switch is looked up by its key, without it the materials
    hdGround::Source getHdSource()
    {
        static const reg::Entry* const entry = reg::find("terrain_hd_materials");
        return entry && reg::value(reg::keyOf(*entry)) == 0 ? hdGround::Source::Texture : hdGround::Source::Materials;
    }
} // namespace

void TerrainHook::Ground::updateHdPaints()
{
    const unsigned numTerrains = view_.getNumTerrains();
    hdPaints_.assign(numTerrains, hdGround::Paint{});
    hdTones_.clear();
    hdLavaStones_.clear();
    if(!surface_)
        return;
    const hdAssets::PackageInfo* const package = hdAssets::getGroundPackage();
    // (the original ground drops the textures of a package chosen before; hidden HD keeps them for showing it again)
    if(package && (!hdAssets::isShown() || !hdAssets::isAreaEnabled(hdAssets::Area::World)))
        return;
    if(terrainNames_.empty())
    {
        for(const auto t : view_.terrainIndices())
            terrainNames_.push_back(view_.get(t).name);
    }
    for(const std::string& message :
        hdGround::sync(package ? package->dir : std::string(), decodePng, terrainNames_, getHdSource()))
        LOG.write("HD ground: %1%\n") % message;
    if(!package)
        return;
    if(originalMeans_.size() != numTerrains)
    {
        originalMeans_.assign(numTerrains, std::nullopt);
        isOriginalMeanRead_.assign(numTerrains, false);
    }
    for(const auto t : view_.terrainIndices())
    {
        if(const hdGround::Tile* stones = hdGround::findLava(view_.get(t).name))
        {
            hdLavaStones_.resize(numTerrains, nullptr);
            hdLavaStones_[t.value] = stones;
        }
        const hdGround::Tile* tile = hdGround::find(view_.get(t).name);
        if(!tile || !surface_->materials[t.value])
            continue;
        hdGround::Paint& paint = hdPaints_[t.value];
        paint.tile = tile;
        if(!isOriginalMeanRead_[t.value])
        {
            originalMeans_[t.value] = lavaSurface::getTextureMeanColor(getTexture(renderer_, t));
            isOriginalMeanRead_[t.value] = true;
        }
        // (the colour world may move the grass closer to the original than the package does)
        const float colorMatch = std::max(tile->colorMatch, worldLook::getGroundColorMatch(view_.get(t).name));
        paint.isTintOnGrassOnly = colorMatch > 0.f && !worldLook::getGrassOnSand(view_.get(t).name).empty();
        if(colorMatch > 0.f && !paint.isTintOnGrassOnly)
            paint.tint = hdGround::getTint(*tile, originalMeans_[t.value], colorMatch);
    }
    // (a ground of sand and grass takes the tint of the terrain of its grass, so that grass matches it and the sand
    // keeps the color of the sand next to it; the whole ground moved to the mean of its original would tint the sand)
    for(const auto t : view_.terrainIndices())
    {
        hdGround::Paint& paint = hdPaints_[t.value];
        if(!paint.isTintOnGrassOnly)
            continue;
        const std::string grass = worldLook::getGrassOnSand(view_.get(t).name);
        for(const auto other : view_.terrainIndices())
        {
            if(view_.get(other).name == grass)
                paint.tint = hdPaints_[other.value].tint;
        }
    }
    for(const auto t : view_.terrainIndices())
    {
        const hdGround::Paint& paint = hdPaints_[t.value];
        if(!paint.tile)
            continue;
        hdTones_.resize(numTerrains, colorMatrix::IDENTITY);
        hdTones_[t.value] = hdGround::getTone(paint, originalMeans_[t.value]);
    }
}

std::array<float, 9> TerrainHook::Ground::getTone(unsigned terrain) const
{
    return terrain < hdTones_.size() ? hdTones_[terrain] : colorMatrix::IDENTITY;
}

const hdGround::Tile* TerrainHook::Ground::getHdLavaStones(unsigned terrain) const
{
    return terrain < hdLavaStones_.size() ? hdLavaStones_[terrain] : nullptr;
}

const hdGround::Paint* TerrainHook::Ground::getHdPaint(MapIdx<MapTerrain> t) const
{
    return t.value < hdPaints_.size() && hdPaints_[t.value].tile ? &hdPaints_[t.value] : nullptr;
}

waterSurface::FloeIce TerrainHook::Ground::getFloeIce() const
{
    waterSurface::FloeIce ice;
    for(const auto t : view_.terrainIndices())
    {
        const hdGround::Paint* paint = getHdPaint(t);
        if(!isIceTerrain(view_, t) || !paint || !paint->tile->texture)
            continue;
        const hdGround::Tile& tile = *paint->tile;
        const std::array<float, 2> groundPeriod = {{period_[0], period_[1] * frame::GROUND_Y_SCALE}};
        ice.texture = tile.texture;
        ice.uv = hdGround::getLattice(tile.pxPerNode, tile.size, groundPeriod).uv;
        ice.tint = paint->tint;
        for(unsigned c = 0; c < ice.mean.size(); c++)
            ice.mean[c] = tile.meanColor[c] * paint->tint[c];
        break;
    }
    return ice;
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

void TerrainHook::Ground::buildSurface(const MapView& desc, unsigned numTriangles)
{
    const MapView& r = view_;
    const MapPt size = r.size;
    const auto& terrain = r.terrain;
    // Land, mountains and snow get the terrain surface shader; water, lava and other animated terrain keep their
    // texture (the water has its own shader) and their edges
    auto data = std::make_unique<TerrainSurfaceData>();
    data->materials.resize(r.getNumTerrains());
    data->details.resize(r.getNumTerrains(), terrainDetail::Kind::None);
    data->lavaGround.assign(r.getNumTerrains(), false);
    data->meadow.resize(r.getNumTerrains());
    data->textureExtents.resize(r.getNumTerrains(), {{0.f, 0.f}});
    data->mountainLooks.resize(r.getNumTerrains());
    std::vector<bool> soft(r.getNumTerrains(), false);
    // Snow look (terrainSnow): the snow blends softly as the top layer, also the snow of the greenland that cannot be
    // built on or mined
    const bool snowLook = terrainSnow::isOn();
    // Soft border of the ground only walked on (the layer above the other land, like the snow)
    const bool desertEdge = terrainSurface::getDesertEdge() > 0;
    data->walkOnly.assign(r.getNumTerrains(), false);
    // (layers: the snow and the ground only walked on above the other land, the ice above all of them)
    std::vector<uint8_t> layerOrder(r.getNumTerrains(), orderOf(SoftLayer::Land));
    for(const auto t : r.terrainIndices())
    {
        if(r.get(t).numFrames != 1u)
            continue;
        switch(desc.get(t).kind)
        {
            case MapTerrainKind::Land:
                if(isIceTerrain(desc, t))
                    data->materials[t.value] = terrainSurface::Material::Ice;
                else if(isWalkOnly(desc.get(t)))
                    data->materials[t.value] = terrainSurface::Material::Sand;
                else
                    data->materials[t.value] = terrainSurface::Material::Land;
                break;
            case MapTerrainKind::Mountain: data->materials[t.value] = terrainSurface::Material::Mountain; break;
            case MapTerrainKind::Snow: data->materials[t.value] = terrainSurface::Material::Snow; break;
            case MapTerrainKind::Water:
            case MapTerrainKind::Lava: break;
        }
        // Only ground that can be built on or mined blends softly: the borders of desert, ice, swamp etc. (walkable at
        // most) show where the player can build, so they keep their edges. With terrain_desert_edge the ground only
        // walked on (desert, the walkable wasteland, ice) blends softly too, with a narrower border on top of the
        // others (the game shows where to build with the space key)
        const MapTerrain& td = desc.get(t);
        // Fine detail of the ground by the landscape data of the game (not by the color); none on ice
        if(data->materials[t.value] && data->materials[t.value] != terrainSurface::Material::Ice)
        {
            const MapLandscape& ls = desc.get(td.landscape);
            data->details[t.value] = terrainDetail::getKind(ls.s2Id, ls.isWinter, td.s2Id);
            data->lavaGround[t.value] = terrainLavaGround::isGroundTerrain(ls.isWinter, ls.s2Id, td.s2Id);
            // Mountain meadow: the colors and shares of the materials of its texture
            if(terrainMountainMeadow::isMeadowTerrain(ls.isWinter, ls.s2Id, td.s2Id))
                data->meadow[t.value] = terrainMountainMeadow::readPalette(getTexture(renderer_, t));
            // Rock (not the mountain meadow): its share around the nodes damps the field at its border
            if(data->materials[t.value] == terrainSurface::Material::Mountain && isRockTerrain(td.s2Id))
                data->mountainLooks[t.value].rock = true;
            // Snow: the mean color of its texture
            if(snowLook && data->materials[t.value] == terrainSurface::Material::Snow)
            {
                if(const auto mean = lavaSurface::getTextureMeanColor(getTexture(renderer_, t)))
                    data->mountainLooks[t.value].meanColor = *mean;
                data->hasSnow = true;
                layerOrder[t.value] = orderOf(SoftLayer::AboveLand);
            }
            for(const auto* coords : {&r.get(t).rsuCoords, &r.get(t).usdCoords})
            {
                for(const auto& c : *coords)
                {
                    data->textureExtents[t.value][0] = std::max(data->textureExtents[t.value][0], c.x);
                    data->textureExtents[t.value][1] = std::max(data->textureExtents[t.value][1], c.y);
                }
            }
        }
        soft[t.value] = data->materials[t.value].has_value()
                        && (td.is(MapTerrainFlag::Buildable) || td.is(MapTerrainFlag::Mineable)
                            || (snowLook && data->materials[t.value] == terrainSurface::Material::Snow));
        if(desertEdge && data->materials[t.value] && isWalkOnly(td))
        {
            soft[t.value] = true;
            data->walkOnly[t.value] = true;
            layerOrder[t.value] = isIceTerrain(desc, t) ? orderOf(SoftLayer::Ice) : orderOf(SoftLayer::AboveLand);
        }
    }
    // Cobble ground at the lava (terrainLavaGround): closeness to the lava per node, from the nodes touching a lava
    // triangle; only if the map has this ground and lava
    {
        std::vector<bool> lavaNode(static_cast<size_t>(size.x) * size.y, false);
        bool anyLava = false;
        GRAPHICS_MOD_FOREACH_NODE(size)
        {
            const MapPt w = r.neighbour(pt, MapDir::West), nw = r.neighbour(pt, MapDir::NorthWest),
                        ne = r.neighbour(pt, MapDir::NorthEast);
            const std::array<MapIdx<MapTerrain>, 6> around = {
              {terrain[r.vertexIdx(pt)][0], terrain[r.vertexIdx(pt)][1], terrain[r.vertexIdx(w)][1],
               terrain[r.vertexIdx(nw)][0], terrain[r.vertexIdx(nw)][1], terrain[r.vertexIdx(ne)][0]}};
            const bool lava = std::any_of(around.begin(), around.end(), [&](MapIdx<MapTerrain> t) {
                return desc.get(t).kind == MapTerrainKind::Lava;
            });
            lavaNode[r.vertexIdx(pt)] = lava;
            anyLava = anyLava || lava;
        }
        // Glow of the lava (lavaGlow): the same distance over a longer reach, also without the cobble ground
        if(anyLava)
            lavaGlow::setField(size.x, size.y,
                               terrainLavaGround::makeNearField(size.x, size.y, lavaNode, lavaGlow::MAX_REACH_NODES));
        else
            lavaGlow::setField(0, 0, {});
        const bool anyGround =
          std::find(data->lavaGround.begin(), data->lavaGround.end(), true) != data->lavaGround.end();
        if(anyLava && anyGround)
            terrainLavaGround::setNearField(size.x, size.y, terrainLavaGround::makeNearField(size.x, size.y, lavaNode));
        else
            terrainLavaGround::setNearField(0, 0, {});
    }
    std::vector<uint16_t> ids(terrain.size() * 2);
    for(unsigned i = 0; i < terrain.size(); i++)
    {
        for(unsigned j = 0; j < 2; j++)
            ids[i * 2 + j] = static_cast<uint16_t>(terrain[i][j].value);
    }
    // Beach: ground that can only be walked on (desert) close to water blends softly with the land next to it. Further
    // inland its border keeps the edges, it shows where the player can build (desert). Ice close to water blends softly
    // with the water.
    std::vector<bool> beach(ids.size(), false);
    constexpr unsigned BEACH_NODES = 2;
    // (the border of the beach to the land behind it counts further, see beachBorder)
    constexpr unsigned BEACH_BORDER_NODES = 4;
    std::vector<unsigned> nodeDist(size.x * size.y, BEACH_BORDER_NODES + 1);
    {
        std::vector<MapPt> front;
        GRAPHICS_MOD_FOREACH_NODE(size)
        {
            // (the 6 triangles around a node: its own two, 1 of W, 0 and 1 of NW, 0 of NE)
            const MapPt w = r.neighbour(pt, MapDir::West), nw = r.neighbour(pt, MapDir::NorthWest),
                        ne = r.neighbour(pt, MapDir::NorthEast);
            const std::array<MapIdx<MapTerrain>, 6> around = {
              {terrain[r.vertexIdx(pt)][0], terrain[r.vertexIdx(pt)][1], terrain[r.vertexIdx(w)][1],
               terrain[r.vertexIdx(nw)][0], terrain[r.vertexIdx(nw)][1], terrain[r.vertexIdx(ne)][0]}};
            if(std::any_of(around.begin(), around.end(),
                           [&](MapIdx<MapTerrain> t) { return desc.get(t).kind == MapTerrainKind::Water; }))
            {
                nodeDist[r.vertexIdx(pt)] = 0;
                front.push_back(pt);
            }
        }
        for(unsigned d = 1; d <= BEACH_BORDER_NODES; d++)
        {
            std::vector<MapPt> next;
            for(const MapPt pt : front)
            {
                for(const MapDir dir : MAP_DIRS)
                {
                    const MapPt nb = r.neighbour(pt, dir);
                    if(nodeDist[r.vertexIdx(nb)] > d)
                    {
                        nodeDist[r.vertexIdx(nb)] = d;
                        next.push_back(nb);
                    }
                }
            }
            front = std::move(next);
        }
        GRAPHICS_MOD_FOREACH_NODE(size)
        {
            const unsigned pos = r.vertexIdx(pt);
            const MapPt sw = r.neighbour(pt, MapDir::SouthWest), se = r.neighbour(pt, MapDir::SouthEast),
                        e = r.neighbour(pt, MapDir::East);
            for(unsigned j = 0; j < 2; j++)
            {
                const MapTerrain& td = desc.get(terrain[pos][j]);
                // (ice of the winter next to water: soft towards the water, the edge of the water meanders onto it; its
                // border to the land stays sharp and keeps its edge textures, see below)
                const bool ice = isIceTerrain(desc, terrain[pos][j]);
                const bool beachGround = ice
                                         || (data->materials[terrain[pos][j].value] && td.kind == MapTerrainKind::Land
                                             && td.is(MapTerrainFlag::Walkable) && !td.is(MapTerrainFlag::Buildable)
                                             && !td.is(MapTerrainFlag::Mineable));
                if(!beachGround)
                    continue;
                const unsigned d =
                  std::min({nodeDist[pos], nodeDist[r.vertexIdx(se)], nodeDist[r.vertexIdx(j == 0 ? sw : e)]});
                beach[pos * 2 + j] = d <= BEACH_NODES;
            }
        }
    }
    // Families: terrains that look alike (the same edges in the original) and can be used alike (built on, mined, only
    // walked on) share linearly, so several meadows around a node do not lose against one other terrain
    std::vector<uint16_t> family(soft.size());
    for(const auto t : r.terrainIndices())
    {
        family[t.value] = static_cast<uint16_t>(t.value);
        const MapTerrain& td = desc.get(t);
        if(!data->materials[t.value] || !td.edgeType)
            continue;
        const int use = td.is(MapTerrainFlag::Buildable) ? 0 : (td.is(MapTerrainFlag::Mineable) ? 1 : 2);
        for(const auto u : r.terrainIndices())
        {
            if(u.value >= t.value)
                break;
            const MapTerrain& ud = desc.get(u);
            const int useU = ud.is(MapTerrainFlag::Buildable) ? 0 : (ud.is(MapTerrainFlag::Mineable) ? 1 : 2);
            if(data->materials[u.value] && ud.edgeType == td.edgeType && useU == use
               && isIceTerrain(desc, u) == isIceTerrain(desc, t))
            {
                family[t.value] = family[u.value];
                break;
            }
        }
    }
    // (the overlays are drawn by family, then by id, as Transitions orders the layers)
    data->drawOrder.clear();
    for(const auto t : r.terrainIndices())
        data->drawOrder.push_back(static_cast<uint16_t>(t.value));
    // (the snow on top of the other terrains)
    std::sort(data->drawOrder.begin(), data->drawOrder.end(), [&](uint16_t a, uint16_t b) {
        if(layerOrder[a] != layerOrder[b])
            return layerOrder[a] < layerOrder[b];
        return family[a] != family[b] ? family[a] < family[b] : a < b;
    });
    // Border of the rock to the land around it (mountainLook seam: wider, with tufts)
    if(helpers::containsIf(data->mountainLooks, [](const terrainMountain::Look& look) { return look.rock; }))
        data->rockBorder = mountainLook::getBorder(r, mountainLook::getRockTriangles(r));
    data->transitions[0].build(size.x, size.y, ids, soft, std::vector<bool>(),
                               (snowLook || desertEdge) ? layerOrder : std::vector<uint8_t>(), std::vector<uint8_t>(),
                               family);
    // Coast: the water (all water terrains as one, not the ice floes) is a soft terrain drawn on top, so the edge of
    // the water meanders like the other transitions (waterSurface::ShoreEdgeVertex)
    std::vector<uint16_t> coastIds = ids;
    std::vector<bool> coastSoft = soft;
    // (layers: land, then ice with a sharp border on top of it, then the water)
    std::vector<uint8_t> coastOrder(layerOrder);
    // (groups: ice and land do not blend into each other's triangles, their border stays on the triangle edges with
    // its edge textures; both blend with the water)
    std::vector<uint8_t> coastGroup(soft.size(), 1);
    for(const auto t : r.terrainIndices())
    {
        if(isIceTerrain(desc, t))
        {
            coastOrder[t.value] = orderOf(SoftLayer::Ice);
            // (with the soft border of the ground only walked on, ice and land blend like the other ground)
            coastGroup[t.value] = desertEdge ? 1 : 2;
        } else if(desc.get(t).kind == MapTerrainKind::Water)
            coastGroup[t.value] = 0;
    }
    if(water_ && water_->getWaterShore())
    {
        for(const auto t : r.terrainIndices())
        {
            if(desc.get(t).kind == MapTerrainKind::Water && r.get(t).numFrames > 1u)
            {
                data->coastWater = static_cast<uint16_t>(t.value);
                break;
            }
        }
    }
    if(data->coastWater)
    {
        coastSoft[*data->coastWater] = true;
        coastOrder[*data->coastWater] = orderOf(SoftLayer::Water);
        coastGroup[*data->coastWater] = 0;
        for(unsigned i = 0; i < ids.size(); i++)
        {
            const MapIdx<MapTerrain> t(ids[i]);
            if(desc.get(t).kind == MapTerrainKind::Water && !isFloeTerrain(desc, t))
                coastIds[i] = *data->coastWater;
        }
        // Kind of shore per node (the water meets sand, other land and ice differently, waterSurface::CoastProfile):
        // sandy is land with the edges of a beach (ground only walked on, e.g. desert, savannah, steppe)
        const std::vector<bool> sandy = terrainKinds::getSandyTerrains(desc);
        // (per set: the swamp is land, or water)
        for(unsigned cs = 0; cs < 2; cs++)
        {
            data->iceShare[cs].assign(size.x * size.y, 0.f);
            data->sandShare[cs].assign(size.x * size.y, 0.f);
            GRAPHICS_MOD_FOREACH_NODE(size)
            {
                const MapPt w = r.neighbour(pt, MapDir::West), nw = r.neighbour(pt, MapDir::NorthWest),
                            ne = r.neighbour(pt, MapDir::NorthEast);
                unsigned ice = 0, sand = 0, land = 0;
                for(const MapIdx<MapTerrain> t :
                    {terrain[r.vertexIdx(pt)][0], terrain[r.vertexIdx(pt)][1], terrain[r.vertexIdx(w)][1],
                     terrain[r.vertexIdx(nw)][0], terrain[r.vertexIdx(nw)][1], terrain[r.vertexIdx(ne)][0]})
                {
                    if(desc.get(t).kind == MapTerrainKind::Water || (cs == 1 && isSwampTerrain(desc, t)))
                        continue;
                    land++;
                    ice += isIceTerrain(desc, t) ? 1u : 0u;
                    sand += sandy[t.value] ? 1u : 0u;
                }
                data->iceShare[cs][r.vertexIdx(pt)] = land ? float(ice) / float(land) : 0.f;
                data->sandShare[cs][r.vertexIdx(pt)] = land ? float(sand) / float(land) : 0.f;
            }
        }
        // Border of the beach and the land behind it: nodes up to BEACH_BORDER_NODES from water with sandy ground (or
        // beach) and another family of land around, and their neighbours
        std::vector<bool> border(size.x * size.y, false);
        GRAPHICS_MOD_FOREACH_NODE(size)
        {
            if(nodeDist[r.vertexIdx(pt)] > BEACH_BORDER_NODES)
                continue;
            const MapPt w = r.neighbour(pt, MapDir::West), nw = r.neighbour(pt, MapDir::NorthWest),
                        ne = r.neighbour(pt, MapDir::NorthEast);
            bool onBeach = false;
            int firstFamily = -1;
            bool twoFamilies = false;
            for(const unsigned t : {r.vertexIdx(pt) * 2, r.vertexIdx(pt) * 2 + 1, r.vertexIdx(w) * 2 + 1,
                                    r.vertexIdx(nw) * 2, r.vertexIdx(nw) * 2 + 1, r.vertexIdx(ne) * 2})
            {
                const MapIdx<MapTerrain> tt = terrain[t / 2][t % 2];
                if(desc.get(tt).kind != MapTerrainKind::Land || isIceTerrain(desc, tt))
                    continue;
                onBeach = onBeach || beach[t] || sandy[tt.value];
                const int fam = family[tt.value];
                if(firstFamily < 0)
                    firstFamily = fam;
                else if(fam != firstFamily)
                    twoFamilies = true;
            }
            border[r.vertexIdx(pt)] = onBeach && twoFamilies;
        }
        data->beachBorder.assign(size.x * size.y, 0.f);
        GRAPHICS_MOD_FOREACH_NODE(size)
        {
            bool nearBorder = border[r.vertexIdx(pt)];
            for(const MapDir dir : MAP_DIRS)
                nearBorder = nearBorder || border[r.vertexIdx(r.neighbour(pt, dir))];
            data->beachBorder[r.vertexIdx(pt)] = nearBorder ? 1.f : 0.f;
        }
    }
    data->transitions[1].build(size.x, size.y, coastIds, coastSoft, beach, coastOrder, coastGroup, family);
    // The coast with the swamp as water (the swamp joins the water layer, its edges to the land get soft as those of
    // the water)
    std::vector<uint16_t> swampIds;
    if(data->coastWater && water_ && water_->getSwampShore())
    {
        swampIds = coastIds;
        for(unsigned i = 0; i < ids.size(); i++)
        {
            if(isSwampTerrain(desc, MapIdx<MapTerrain>(ids[i])))
                swampIds[i] = *data->coastWater;
        }
        data->transitions[2].build(size.x, size.y, swampIds, coastSoft, beach, coastOrder, coastGroup, family);
    }
    if(data->coastWater)
    {
        for(unsigned cs = 0; cs < 2; cs++)
        {
            const std::vector<uint16_t>& setIds = cs == 0 ? coastIds : swampIds;
            if(setIds.empty())
                continue;
            data->coastWaterTriangle[cs].resize(setIds.size());
            for(unsigned i = 0; i < setIds.size(); i++)
                data->coastWaterTriangle[cs][i] = setIds[i] == *data->coastWater;
            data->shoreRays[cs].assign(size.x * size.y, 0);
            GRAPHICS_MOD_FOREACH_NODE(size)
            {
                data->shoreRays[cs][r.vertexIdx(pt)] = static_cast<uint8_t>(
                  triangleBorder::getRays(size.x, size.y, data->coastWaterTriangle[cs], pt.x, pt.y));
            }
        }
    }
    data->firstEdge = size.x * size.y * 2;
    for(auto& edges : data->softEdges)
        edges.assign(numTriangles - data->firstEdge, false);
    const auto markEdges = [&](const std::array<MapIdx<MapEdgeType>, 2>& types, const std::array<unsigned, 2>& offsets,
                               unsigned a, unsigned b) {
        for(unsigned j = 0; j < 2; j++)
        {
            if(!types[j])
                continue;
            for(unsigned k = 0; k < data->transitions.size(); k++)
            {
                if(data->transitions[k].isSoftEdge(a, b))
                    data->softEdges[k][offsets[j] - data->firstEdge] = true;
            }
            // (with the swamp as water: no edges between swamp and water, they are one surface)
            if(!swampIds.empty() && swampIds[a] == *data->coastWater && swampIds[b] == *data->coastWater
               && swampIds[a] == swampIds[b] && (ids[a] != swampIds[a] || ids[b] != swampIds[b])
               && (isSwampTerrain(desc, terrain[a / 2][a % 2]) || isSwampTerrain(desc, terrain[b / 2][b % 2])))
                data->softEdges[2][offsets[j] - data->firstEdge] = true;
            // (ice keeps its edges towards the land: that border shows where the land ends)
            const bool iceA = isIceTerrain(desc, terrain[a / 2][a % 2]),
                       iceB = isIceTerrain(desc, terrain[b / 2][b % 2]);
            const bool waterA = desc.get(terrain[a / 2][a % 2]).kind == MapTerrainKind::Water,
                       waterB = desc.get(terrain[b / 2][b % 2]).kind == MapTerrainKind::Water;
            if(iceA != iceB && !waterA && !waterB && !desertEdge)
            {
                data->softEdges[1][offsets[j] - data->firstEdge] = false;
                data->softEdges[2][offsets[j] - data->firstEdge] = false;
            }
        }
    };
    GRAPHICS_MOD_FOREACH_NODE(size)
    {
        const unsigned pos = r.vertexIdx(pt);
        const MapEdges& b = r.borders[pos];
        const unsigned t1 = pos * 2, t2 = pos * 2 + 1;
        const unsigned t3 = r.vertexIdx(r.neighbour(pt, MapDir::East)) * 2;
        const unsigned t4 = r.vertexIdx(r.neighbour(pt, MapDir::SouthWest)) * 2 + 1;
        markEdges(b.left_right, b.left_right_offset, t1, t2);
        markEdges(b.right_left, b.right_left_offset, t2, t3);
        markEdges(b.top_down, b.top_down_offset, t1, t4);
    }
    data->overlays.resize(r.getNumTerrains());
    data->calm.assign(r.numTriangles * 3u, 0.f);
    data->calmNodes.assign(r.size.x * r.size.y, TerrainSurfaceData::CalmNode());
    data->builtCalm.assign(r.size.x * r.size.y * 6u, 0.f);
    data->overlayCache =
      std::make_unique<nodeCache::NodeCache>(size.x, size.y, sizeof(terrainSurface::OverlayVertex), r.getNumTerrains());
    data->shoreCache = std::make_unique<nodeCache::NodeCache>(size.x, size.y, sizeof(waterSurface::ShoreEdgeVertex), 1);
    surfaceData_ = std::move(data);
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
