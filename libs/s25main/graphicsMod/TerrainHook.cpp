// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/TerrainHook.h"
#include "CaptureMask.h"
#include "RTTR_Assert.h"
#include "graphicsMod/TerrainHook.layers.h"
#include "graphicsMod/ViewVisibility.h"
#include "graphicsMod/core/DevConfig.h"
#include "graphicsMod/farview/FarViewRoadLooks.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/maplook/MapLook.h"
#include "helpers/MaxEnumValue.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "world/GameWorldViewer.h"
#include "gameData/MapConsts.h"
#include <glad/glad.h>
#include <chrono>

namespace graphicsMod {

namespace {
    /// Vertices per triangle and floats per vertex in the shading of the renderer (TerrainRenderer::gl_colors: r, g, b)
    constexpr GLint VERTICES_PER_TRIANGLE = 3;
    constexpr size_t SHADING_FLOATS = 3;

    /// The triangles in [first, first + count) (vertices) to the batch, without those the player never explored: the
    /// renderer shades all three corners of such a triangle 0 (TerrainRenderer::updateVertexColor)
    void addExplored(captureMask::SurfaceBatch& batch, const float* shading, const GLint first, const GLsizei count)
    {
        RTTR_Assert(count % VERTICES_PER_TRIANGLE == 0);
        GLint run = first;
        for(GLint v = first; v < first + count; v += VERTICES_PER_TRIANGLE)
        {
            const float* corners = shading + static_cast<size_t>(v) * SHADING_FLOATS;
            if(corners[0] > 0.f || corners[SHADING_FLOATS] > 0.f || corners[2 * SHADING_FLOATS] > 0.f)
                continue;
            if(v > run)
                batch.add(run, v - run);
            run = v + VERTICES_PER_TRIANGLE;
        }
        if(first + count > run)
            batch.add(run, first + count - run);
    }
} // namespace

TerrainHook::TerrainHook(const TerrainRenderer& renderer, const WorldDescription& desc, unsigned numTriangles,
                         float textureColorDivisor)
    : renderer_(renderer), map_(new Map(renderer, desc, textureColorDivisor,
                                        {{float(renderer.size_.x * TR_W), float(renderer.size_.y * TR_H)}}))
{
    fillView(map_->view, renderer, desc, numTriangles);
}

void TerrainHook::fillView(MapView& view, const TerrainRenderer& renderer, const WorldDescription& desc,
                           unsigned numTriangles)
{
    // What does not change while the map is shown: copied
    view.size = MapPt(renderer.size_.x, renderer.size_.y);
    view.numTriangles = numTriangles;
    view.terrain.resize(renderer.terrain.size());
    for(unsigned i = 0; i < renderer.terrain.size(); i++)
    {
        for(unsigned j = 0; j < 2; j++)
            view.terrain[i][j] = MapIdx<MapTerrain>(renderer.terrain[i][j].value);
    }
    view.landscapes.clear();
    for(unsigned l = 0; l < desc.landscapes.size(); l++)
    {
        const LandscapeDesc& ls = desc.get(DescIdx<LandscapeDesc>(static_cast<uint8_t>(l)));
        view.landscapes.push_back(MapLandscape{ls.s2Id, ls.isWinter});
    }
    view.terrains.clear();
    for(const auto t : renderer.terrainTextures.indices())
    {
        const TerrainDesc& td = desc.get(t);
        MapTerrain mt;
        mt.kind = static_cast<MapTerrainKind>(td.kind);
        mt.name = td.name;
        mt.s2Id = td.s2Id;
        mt.landscape = MapIdx<MapLandscape>(td.landscape.value);
        mt.edgeType = MapIdx<MapEdgeType>(td.edgeType.value);
        mt.flags = static_cast<uint8_t>(td.flags);
        const auto& tex = renderer.terrainTextures[t];
        mt.numFrames = static_cast<unsigned>(tex.textures.size());
        for(unsigned k = 0; k < 3; k++)
        {
            mt.rsuCoords[k] = MapPosF(tex.rsuCoords[k].x, tex.rsuCoords[k].y);
            mt.usdCoords[k] = MapPosF(tex.usdCoords[k].x, tex.usdCoords[k].y);
        }
        view.terrains.push_back(mt);
    }
    const auto toEdges = [](const std::array<DescIdx<EdgeDesc>, 2>& e) {
        return std::array<MapIdx<MapEdgeType>, 2>{{MapIdx<MapEdgeType>(e[0].value), MapIdx<MapEdgeType>(e[1].value)}};
    };
    view.borders.resize(renderer.borders.size());
    for(unsigned i = 0; i < renderer.borders.size(); i++)
    {
        const TerrainRenderer::Borders& b = renderer.borders[i];
        MapEdges& e = view.borders[i];
        e.left_right = toEdges(b.left_right);
        e.right_left = toEdges(b.right_left);
        e.top_down = toEdges(b.top_down);
        e.left_right_offset = b.left_right_offset;
        e.right_left_offset = b.right_left_offset;
        e.top_down_offset = b.top_down_offset;
    }
    constexpr unsigned numRoadTypes = helpers::NumEnumValues_v<LandRoadType>;
    view.roads.resize(renderer.roadTextures.size());
    for(unsigned i = 0; i < renderer.roadTextures.size(); i++)
    {
        view.roads[i].texture = renderer.roadTextures[i] != nullptr;
        view.roads[i].type = static_cast<MapRoadType>(i % numRoadTypes);
        view.roads[i].landscape = MapIdx<MapLandscape>(static_cast<uint8_t>(i / numRoadTypes));
    }
    setLive(view, renderer);
}

void TerrainHook::setLive(MapView& view, const TerrainRenderer& renderer)
{
    // What the game changes (heights, shading): read from the arrays of the renderer
    static_assert(sizeof(TerrainRenderer::Vertex) % sizeof(float) == 0, "Vertex of floats");
    static_assert(sizeof(TerrainRenderer::Triangle) == 6 * sizeof(float), "Triangle of 3 points");
    static_assert(sizeof(TerrainRenderer::ColorTriangle) == 9 * sizeof(float), "Colors of 3 points");
    view.live.corners = renderer.gl_vertices.empty() ? nullptr : &renderer.gl_vertices.front()[0].x;
    view.live.colors = renderer.gl_colors.empty() ? nullptr : &renderer.gl_colors.front()[0].r;
    view.live.nodes = renderer.vertices.empty() ? nullptr : &renderer.vertices.front().pos.x;
    view.live.nodeStride = sizeof(TerrainRenderer::Vertex) / sizeof(float);
}

TerrainHook::~TerrainHook() = default;

namespace {
    /// The profiler times the layers at one in this many visible nodes (and counts the time this many times): timing
    /// each node would cost more than the layers themselves
    constexpr unsigned NODE_SAMPLE = 8;
} // namespace

template<class T_Layer, class... T_Args>
T_Layer* TerrainHook::addLayer(const frameProfile::Section section, T_Args&&... args)
{
    auto layer = std::make_unique<T_Layer>(*map_, std::forward<T_Args>(args)...);
    T_Layer* result = layer.get();
    layer->setFrame(frame::current());
    const unsigned key = layer->getKey();
    layer->build();
    layers_.push_back(Entry{std::move(layer), key, section});
    return result;
}

std::unique_ptr<TerrainHook> TerrainHook::create(const TerrainRenderer& renderer, const WorldDescription& desc,
                                                 unsigned numTriangles, float textureColorDivisor)
{
    if(!waterSurface::isAvailable() && !terrainSurface::isAvailable() && !lavaSurface::isAvailable()
       && !groundDecoration::isAvailable() && !softRoads::isAvailable())
        return nullptr;
    waterSurface::forgetTextureColors();
    std::unique_ptr<TerrainHook> hook(new TerrainHook(renderer, desc, numTriangles, textureColorDivisor));
    // The layers in the order they are built and called in each frame: those that read another layer after it
    TerrainHook& h = *hook;
    if(waterSurface::isAvailable())
        h.water_ = h.addLayer<Water>(frameProfile::TerrainLayerWater);
    if(terrainSurface::isAvailable())
    {
        h.ground_ = h.addLayer<Ground>(frameProfile::TerrainLayerGround, h.water_);
        h.ground_->setSnow(h.addLayer<SnowLayer>(frameProfile::TerrainLayerSnow, *h.ground_));
    }
    if(lavaSurface::isAvailable())
        h.lava_ = h.addLayer<LavaLayer>(frameProfile::TerrainLayerLava, h.ground_);
    if(groundDecoration::isAvailable())
    {
        DecorationLayer* decoration = h.addLayer<DecorationLayer>(frameProfile::TerrainLayerDeco);
        h.addLayer<Plants>(frameProfile::TerrainLayerPlants, h.water_, h.ground_);
        h.addLayer<GrassLayer>(frameProfile::TerrainLayerGrass, *decoration, h.ground_);
    }
    if(softRoads::isAvailable())
        h.roads_ = h.addLayer<RoadsLayer>(frameProfile::TerrainLayerRoads);
    h.shadow_ = h.addLayer<Shadow>(frameProfile::TerrainLayerShadow);
    return hook;
}

unsigned TerrainHook::getTexture(const TerrainRenderer& renderer, MapIdx<MapTerrain> t, unsigned frame)
{
    RTTR_Assert(t.value < renderer.terrainTextures.size());
    const auto& textures = renderer.terrainTextures[DescIdx<TerrainDesc>(t.value)].textures;
    RTTR_Assert(frame < textures.size());
    return textures[frame].getTextureNoCreate();
}

unsigned TerrainHook::getNumTerrains(const TerrainRenderer& renderer)
{
    return renderer.terrainTextures.size();
}

void TerrainHook::beginFrame()
{
    const frame::FrameContext& context = frame::current();
    setLive(map_->view, renderer_);
    // The viewer of the world drawn now (worldLook::DrawScope), if it draws this terrain
    const GameWorldViewer* viewer = context.world.viewer;
    if(viewer && &viewer->getTerrainRenderer() == &renderer_)
        map_->viewer = viewer;
    // (a new frame for what the game shows on the ground, the mask pass asks nothing: with reproducible frames all of
    //  it again)
    if(!captureMask::isActive())
    {
        map_->occupancy.beginFrame(renderer_.size_.x * renderer_.size_.y, devConfig::isReproducible());
        map_->allVisible = map_->viewer && map_->viewer->isAllVisible();
    }
    // Each layer in its order: its data again if its key changed, then what it draws in this frame
    nodeLayers_.clear();
    profiling_ = frameProfile::isLayerTiming();
    double beginMs = 0.;
    for(Entry& it : layers_)
    {
        TerrainLayer& layer = *it.layer;
        const auto start = profiling_ ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point();
        layer.setFrame(context);
        if(layer.isRebuildDue())
        {
            const unsigned key = layer.getKey();
            if(key != it.key)
            {
                layer.build();
                it.key = key;
            }
        }
        layer.beginFrame(context);
        if(layer.wantsNodes())
            nodeLayers_.push_back(&it);
        it.nodeMs = 0.;
        if(profiling_)
        {
            const double ms = msSince(start);
            frameProfile::addCpu(it.section, ms);
            beginMs += ms;
        }
    }
    if(profiling_)
        frameProfile::addCpu(frameProfile::TerrainLayersBegin, beginMs);
    softEdges_ = ground_ ? ground_->getReplacedEdges(softFirstEdge_) : nullptr;
    lavaEdges_ = lava_ ? lava_->getReplacedEdges(lavaFirstEdge_) : nullptr;
}

void TerrainHook::addNode(unsigned firstTriangle, const Position& gamePosOffset)
{
    RTTR_Assert(firstTriangle / 2 < map_->view.numNodes()); // the triangles of a node, not an edge
    const MapPos posOffset(gamePosOffset.x, gamePosOffset.y);
    if(profiling_ && ++nodeSample_ >= NODE_SAMPLE)
    {
        nodeSample_ = 0;
        for(Entry* it : nodeLayers_)
        {
            const auto start = std::chrono::steady_clock::now();
            it->layer->addNode(firstTriangle, posOffset);
            it->nodeMs += msSince(start) * NODE_SAMPLE;
        }
        return;
    }
    for(Entry* it : nodeLayers_)
        it->layer->addNode(firstTriangle, posOffset);
}

bool TerrainHook::isEdgeReplaced(unsigned offset) const
{
    // (an edge triangle: the offset lies in the edges of each layer, unsigned also below the first)
    RTTR_Assert(!softEdges_ || offset - softFirstEdge_ < softEdges_->size());
    RTTR_Assert(!lavaEdges_ || offset - lavaFirstEdge_ < lavaEdges_->size());
    return (softEdges_ && (*softEdges_)[offset - softFirstEdge_])
           || (lavaEdges_ && (*lavaEdges_)[offset - lavaFirstEdge_]);
}

void TerrainHook::trianglesChanged(const MapPoint pt)
{
    const unsigned node = renderer_.getVertexIdx(pt);
    RTTR_Assert(node < map_->view.numNodes());
    for(Entry& it : layers_)
        it.layer->trianglesChanged(node);
}

void TerrainHook::altitudeChanged(const MapPoint pt)
{
    RTTR_Assert(renderer_.getVertexIdx(pt) < map_->view.numNodes());
    if(shadow_)
        shadow_->altitudeChanged(renderer_.getVertexIdx(pt));
    gbufferHeights_.clear();
    gbufferSwamp_.clear();
}

void TerrainHook::drawOverlays(const WorldDescription& /*desc*/)
{
    // (the nodes of this frame are all added: their times for the profiler)
    if(profiling_)
    {
        double nodesMs = 0.;
        for(const Entry* it : nodeLayers_)
        {
            frameProfile::addCpu(it->section, it->nodeMs);
            nodesMs += it->nodeMs;
        }
        frameProfile::addCpu(frameProfile::TerrainLayersNodes, nodesMs);
        profiling_ = false;
    }
    bool any = false;
    for(const auto& it : layers_)
        any = any || it.layer->hasOverlays();
    if(!any)
        return;
    // The overlay stages in their order (TerrainLayer::Stage): soft transitions, ground decoration, the water layer of
    // the coast, the fish, the plants at the water, the tall grass, the seam of the lava
    for(unsigned stage = 0; stage < TerrainLayer::NUM_OVERLAY_STAGES; stage++)
    {
        for(const auto& it : layers_)
            it.layer->draw(static_cast<TerrainLayer::Stage>(stage));
    }
    // Then the vertex arrays of the renderer again for the edges
    const TerrainRenderer& r = renderer_;
    if(r.vbo_vertices.isValid())
    {
        r.vbo_vertices.bind();
        glVertexPointer(2, GL_FLOAT, 0, nullptr);
        r.vbo_texcoords.bind();
        glTexCoordPointer(2, GL_FLOAT, 0, nullptr);
        r.vbo_colors.bind();
        glColorPointer(3, GL_FLOAT, 0, nullptr);
    } else
    {
        glVertexPointer(2, GL_FLOAT, 0, &r.gl_vertices.front());
        glTexCoordPointer(2, GL_FLOAT, 0, &r.gl_texcoords.front());
        glColorPointer(3, GL_FLOAT, 0, &r.gl_colors.front());
    }
}

void TerrainHook::drawOverWays(const WorldDescription& /*desc*/)
{
    // The swash of the surf on the coast over the roads at the shore, then the cast shadow of the terrain
    for(const TerrainLayer::Stage stage : {TerrainLayer::Stage::Swash, TerrainLayer::Stage::Shadow})
    {
        for(const auto& it : layers_)
            it.layer->draw(stage);
    }
}

Visibility TerrainHook::getVisibility(const GameWorldViewer& gwv, const MapPoint pt)
{
    return viewVisibility::get(gwv, pt);
}

const float* TerrainHook::getMaskShading(const TerrainHook* hook)
{
    return hook && captureMask::isActive() ? hook->map_->view.live.colors : nullptr;
}

TerrainHook::FrameScope::FrameScope(TerrainHook* hook, const GameWorldViewer& gwv, const Position& firstPt,
                                    const Position& lastPt, TerrainRenderer::PreparedRoads& roads)
    : hook_(hook), gwv_(gwv), firstPt_(firstPt), lastPt_(lastPt), roads_(roads),
      isImagePass_(frame::current().isImageBeforeMaskPass())
{
    profile_.emplace(frameProfile::TerrainPrep);
    viewVisibility::beginFrame(gwv);
    if(!hook_)
        return;
    hook_->beginFrame();
    std::optional<ImageRoads>& imageRoads = hook_->imageRoads_;
    hasRoads_ =
      imageRoads && frame::current().isMaskPass() && imageRoads->firstPt == firstPt_ && imageRoads->lastPt == lastPt_;
    if(hasRoads_)
        roads_ = std::move(imageRoads->roads);
    imageRoads.reset();
}

TerrainHook::FrameScope::~FrameScope()
{
    if(hook_ && isImagePass_)
        hook_->imageRoads_ = ImageRoads{firstPt_, lastPt_, std::move(roads_)};
}

void TerrainHook::FrameScope::addNode(unsigned firstTriangle, const Position& posOffset)
{
    if(hook_)
        hook_->addNode(firstTriangle, posOffset);
}

bool TerrainHook::FrameScope::isEdgeReplaced(unsigned offset) const
{
    return hook_ && hook_->isEdgeReplaced(offset);
}

void TerrainHook::FrameScope::beginTerrains()
{
    RTTR_Assert(profile_); // in the frame
    profile_.emplace(frameProfile::TerrainDraw);
}

void TerrainHook::FrameScope::drawOverlays(const WorldDescription& desc)
{
    profile_.emplace(frameProfile::Overlays);
    if(hook_)
        hook_->drawOverlays(desc);
    profile_.emplace(frameProfile::Edges);
}

void TerrainHook::FrameScope::beginRoads()
{
    RTTR_Assert(profile_); // before drawOverRoads
    profile_.emplace(frameProfile::Roads);
}

void TerrainHook::FrameScope::drawOverRoads(const WorldDescription& desc)
{
    RTTR_Assert(profile_); // after beginRoads
    // The roads keep most of their colours in the map look of the far view, their light follows their traffic
    if(mapLook::beginRoads(frame::current()))
    {
        farView::roads::FrameLooks looks(gwv_);
        for(unsigned i = 0; i < roads_.size(); i++)
        {
            const bool isWaterway = WaysScope::isWaterway(i);
            if(isWaterway && !looks.hasWaterways())
                continue;
            const mapLook::RoadBed bed = isWaterway ? mapLook::RoadBed::Water : mapLook::RoadBed::Ground;
            for(const auto& road : roads_[i])
            {
                const farView::roads::Look look = looks.getLook(road.pt, road.dir);
                mapLook::addRoad(static_cast<float>(road.pos.x), static_cast<float>(road.pos.y),
                                 static_cast<float>(road.pos2.x), static_cast<float>(road.pos2.y), look.light,
                                 look.width, bed);
            }
        }
    }
    if(hook_)
    {
        hook_->drawOverWays(desc);
        hook_->drawGBufferHeights(firstPt_, lastPt_);
    }
    profile_.reset();
}

TerrainHook::TerrainScope::TerrainScope(const TerrainRenderer& renderer, const TerrainHook* hook,
                                        const WorldDescription& desc, DescIdx<TerrainDesc> t)
    : maskLayer_(captureMask::layerOf(desc.get(t).kind)), maskShading_(getMaskShading(hook))
{
    RTTR_Assert(t.value < getNumTerrains(renderer));
    if(!hook)
        return;
    // Water surface shader instead of the animated texture, else the terrain surface shader, the lava surface shader
    if(hook->water_)
        hook->water_->openScope(water_, MapIdx<MapTerrain>(t.value));
    if(hook->ground_)
        hook->ground_->openScope(terrain_, calm_, mount_, MapIdx<MapTerrain>(t.value), water_ && water_->isActive());
    if(hook->lava_)
        hook->lava_->openScope(lava_, MapIdx<MapTerrain>(t.value));
}

TerrainHook::EdgeScope::EdgeScope(const TerrainRenderer& renderer, const TerrainHook* hook,
                                  const WorldDescription& desc, DescIdx<EdgeDesc> edge)
    : maskLayer_([&] {
          // An edge shows the terrain it belongs to
          captureMask::Layer layer = captureMask::Layer::Terrain;
          for(unsigned i = 0; i < getNumTerrains(renderer); i++)
          {
              const DescIdx<TerrainDesc> t(i);
              if(desc.get(t).edgeType == edge)
                  layer = captureMask::layerOf(desc.get(t).kind);
          }
          return layer;
      }()),
      maskShading_(getMaskShading(hook))
{
    if(!hook)
        return;
    // Edges of land, mountains and snow with the variation of the terrain surface shader, edges of the water with the
    // water surface shader
    if(hook->ground_)
        hook->ground_->openEdgeScope(terrain_, MapIdx<MapEdgeType>(edge.value));
    if(hook->water_)
        hook->water_->openEdgeScope(water_, MapIdx<MapEdgeType>(edge.value));
}

void TerrainHook::TerrainScope::drawTriangles(const GLint first, const GLsizei count)
{
    if(maskShading_)
        addExplored(batch_, maskShading_, first, count);
    else
        batch_.add(first, count);
}

void TerrainHook::EdgeScope::drawTriangles(const GLint first, const GLsizei count)
{
    if(maskShading_)
        addExplored(batch_, maskShading_, first, count);
    else
        batch_.add(first, count);
}

TerrainHook::WaysScope::WaysScope(const TerrainHook* hook)
    : maskLayer_(captureMask::Layer::Road), hook_(hook), lines_(hook && hook->water_ && hook->water_->getWaterShore()
                                                                && waterSurface::isWaterwayLineShown(frame::current())),
      soft_(hook && hook->roads_ && hook->roads_->isShown()),
      numRoadGroups_(soft_ ? static_cast<unsigned>(hook->roads_->getGroups().size()) : 0u)
{}

bool TerrainHook::WaysScope::isWaterway(unsigned index)
{
    return index % helpers::NumEnumValues_v<LandRoadType> == rttr::enumCast(LandRoadType::Boat);
}

void TerrainHook::WaysScope::finish() const
{
    RTTR_Assert(waterways_.empty() || hook_); // taken only with a hook
    if(soft_)
        softRoads::draw(frame::current(), roads_, hook_->roads_->getFlags(), hook_->roads_->getGroups(),
                        hook_->map_->period, hook_->map_->textureColorDivisor);
    if(!waterways_.empty())
        waterSurface::drawWaterwayLines(waterways_, hook_->map_->textureColorDivisor);
}

} // namespace graphicsMod
