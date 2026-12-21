// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "CaptureMask.h"
#include "TerrainRenderer.h"
#include "graphicsMod/LavaSurface.h"
#include "graphicsMod/SoftRoads.h"
#include "graphicsMod/TerrainSurface.h"
#include "graphicsMod/WaterSurface.h"
#include "graphicsMod/core/FrameProfile.h"
#include "graphicsMod/terrain/MapView.h"
#include "graphicsMod/terrain/TerrainLayer.h"
#include <array>
#include <memory>
#include <optional>
#include <vector>

class GameWorldViewer;
struct WorldDescription;

namespace graphicsMod {

class LavaLayer;
class RoadsLayer;

/// The graphics mod in the TerrainRenderer: the layers of the mask pass (captureMask) and the distributor of the layers
/// of the terrain (graphicsMod::TerrainLayer, one per family: water, ground with its soft transitions and the coast,
/// snow, lava, ground decoration, plants at the water, tall grass, soft roads, cast shadow of the terrain;
/// TerrainHook.layers.h). It builds the layers for the map, builds a layer again when its invalidation key changed, and
/// calls them at the points the renderer names: the start of the frame, each visible node, the draw scopes of the
/// terrains, edges and roads, the overlays after the triangles and after the roads. The renderer keeps drawing as the
/// original; without the shaders built in or shown only the mask layers are set. Friend of TerrainRenderer: it and its
/// layers read the map data of the renderer (terrain, edges, vertices), but never change it.
class TerrainHook
{
public:
    /// After TerrainRenderer::generateOpenGL (numTriangles: including the edge triangles). nullptr without any shader
    /// of the graphics mod built in.
    static std::unique_ptr<TerrainHook> create(const TerrainRenderer& renderer, const WorldDescription& desc,
                                               unsigned numTriangles, float textureColorDivisor);
    ~TerrainHook();
    TerrainHook(const TerrainHook&) = delete;
    TerrainHook& operator=(const TerrainHook&) = delete;

    /// Start of TerrainRenderer::Draw: decides what the shaders draw in this frame (FrameScope)
    void beginFrame();
    /// Both triangles of a visible node (index of the first) at the offset they are drawn with
    void addNode(unsigned firstTriangle, const Position& posOffset);
    /// The edge triangle at this offset is replaced by a soft transition in this frame (not drawn)
    bool isEdgeReplaced(unsigned offset) const;
    /// After the terrain triangles (alpha blending on): the overlays of the soft transitions, the ground decoration,
    /// the water layer of the coast and the seam next to the lava. Then the vertex arrays of the renderer are set again
    /// for the edges.
    void drawOverlays(const WorldDescription& desc);
    /// After the roads: the swash of the surf (water_surf) on the coast, which runs over the roads at the shore (the
    /// water layer of drawOverlays leaves it out while the surf is on). Nothing without the surf. Then the cast shadow
    /// of the terrain (terrain_shadow) over all of the ground drawn so far.
    void drawOverWays(const WorldDescription& desc);
    /// TerrainRenderer::altitudeChanged (the leveller at construction sites): the shadow heights behind this node are
    /// computed again before the next frame (graphicsMod::terrainShadow)
    void altitudeChanged(MapPoint pt);
    /// TerrainRenderer::UpdateTriangle*: the renderer changed the triangles of this node
    /// (TerrainLayer::trianglesChanged)
    void trianglesChanged(MapPoint pt);
    /// After the ground (TerrainRenderer::Draw, in the mask pass with the G-buffer): the absolute height of the terrain
    /// of the view and its margin (graphicsMod::gbuffer) into the G-buffer, before the objects. Nothing otherwise.
    void drawGBufferHeights(const Position& firstPt, const Position& lastPt);

    /// What the viewer sees of the node in the frame drawn now (graphicsMod::viewVisibility, cached per frame)
    static Visibility getVisibility(const GameWorldViewer& gwv, MapPoint pt);
    /// In the mask pass: the shading of the corners of the triangles (MapView::Live::colors), so that the triangles the
    /// player never explored stay out of the mask and no pass learns of the ground there. nullptr otherwise or without
    /// a hook: all triangles are drawn
    static const float* getMaskShading(const TerrainHook* hook);

    /// TerrainRenderer::Draw from its start to its end; hook may be null. It begins the frame of the layers, times
    /// the parts of the terrain for the frame profiler and passes the visible nodes and the edges they replace. The
    /// mask pass of the world look draws right after its image with the same view: it takes the roads the image
    /// prepared (roads: the roads of the renderer, filled here or kept for the mask pass at the end).
    class FrameScope
    {
    public:
        FrameScope(TerrainHook* hook, const GameWorldViewer& gwv, const Position& firstPt, const Position& lastPt,
                   TerrainRenderer::PreparedRoads& roads);
        ~FrameScope();
        FrameScope(const FrameScope&) = delete;
        FrameScope& operator=(const FrameScope&) = delete;

        /// True if the roads were taken from the image: the renderer does not prepare them again
        bool hasRoads() const { return hasRoads_; }
        /// Both triangles of a visible node (index of the first) at the offset they are drawn with
        void addNode(unsigned firstTriangle, const Position& posOffset);
        /// The edge triangle at this offset is replaced by a soft transition in this frame (not drawn)
        bool isEdgeReplaced(unsigned offset) const;
        /// Before the terrain triangles
        void beginTerrains();
        /// After the terrain triangles, before the edges (TerrainHook::drawOverlays)
        void drawOverlays(const WorldDescription& desc);
        /// Before the roads
        void beginRoads();
        /// After the roads (TerrainHook::drawOverWays, then the heights of the G-buffer)
        void drawOverRoads(const WorldDescription& desc);

    private:
        TerrainHook* hook_;
        const GameWorldViewer& gwv_;
        Position firstPt_, lastPt_;
        TerrainRenderer::PreparedRoads& roads_;
        bool isImagePass_;
        bool hasRoads_ = false;
        std::optional<frameProfile::Scope> profile_;
    };

    /// While drawing the triangles of one terrain: its mask layer, the water or the terrain surface shader. The
    /// triangles go through drawTriangles instead of glDrawArrays (captureMask::SurfaceBatch).
    class TerrainScope
    {
    public:
        TerrainScope(const TerrainRenderer& renderer, const TerrainHook* hook, const WorldDescription& desc,
                     DescIdx<TerrainDesc> t);

        /// In the mask pass without the triangles the player never explored (getMaskShading)
        void drawTriangles(GLint first, GLsizei count);
        /// Before the matrix changes
        void flush() { batch_.flush(); }

    private:
        captureMask::ScopedLayer maskLayer_;
        std::optional<waterSurface::DrawScope> water_;
        std::optional<terrainSurface::DrawScope> terrain_;
        std::optional<terrainDetail::CalmScope> calm_;
        std::optional<terrainMountain::AttributeScope> mount_;
        std::optional<lavaSurface::DrawScope> lava_;
        const float* maskShading_;
        captureMask::SurfaceBatch batch_{GL_TRIANGLES};
    };

    /// While drawing the edges of one edge type: the mask layer of its terrain, the terrain or the water surface shader
    class EdgeScope
    {
    public:
        EdgeScope(const TerrainRenderer& renderer, const TerrainHook* hook, const WorldDescription& desc,
                  DescIdx<EdgeDesc> edge);

        /// In the mask pass without the triangles the player never explored (getMaskShading)
        void drawTriangles(GLint first, GLsizei count);
        /// Before the matrix changes
        void flush() { batch_.flush(); }

    private:
        captureMask::ScopedLayer maskLayer_;
        std::optional<terrainSurface::DrawScope> terrain_;
        std::optional<waterSurface::DrawScope> water_;
        const float* maskShading_;
        captureMask::SurfaceBatch batch_{GL_TRIANGLES};
    };

    /// While drawing the roads: their mask layer; waterways are collected and drawn as a line on the water surface
    /// shader at the end, the other roads as soft roads before them
    class WaysScope
    {
    public:
        explicit WaysScope(const TerrainHook* hook);
        /// True if the roads of this index (TerrainRenderer: [landscape][road type]) are drawn by the graphics mod
        /// (waterways as a line, land roads as soft roads), then the renderer skips them
        template<class T_Road>
        bool takeWaterways(unsigned index, const std::vector<T_Road>& roads)
        {
            if(isWaterway(index))
            {
                if(!lines_)
                    return false;
                for(const auto& it : roads)
                    waterways_.push_back({{{float(it.pos.x), float(it.pos.y)}},
                                          {{float(it.pos2.x), float(it.pos2.y)}},
                                          it.color1,
                                          it.color2});
                return true;
            }
            if(!soft_ || index >= numRoadGroups_)
                return false;
            for(const auto& it : roads)
                roads_.push_back({{{float(it.pos.x), float(it.pos.y)}},
                                  {{float(it.pos2.x), float(it.pos2.y)}},
                                  it.color1,
                                  it.color2,
                                  index});
            return true;
        }
        /// The roads of one index the renderer draws itself, as quads (instead of glDrawArrays)
        void drawQuads(GLsizei count) const { captureMask::drawSurface(GL_QUADS, 0, count); }
        /// After all roads
        void finish() const;
        /// True if the roads of this index are waterways
        static bool isWaterway(unsigned index);

    private:
        captureMask::ScopedLayer maskLayer_;
        const TerrainHook* hook_;
        bool lines_;
        std::vector<waterSurface::WaterwaySegment> waterways_;
        /// Soft roads shown in this frame, looks known for this many indices
        bool soft_;
        unsigned numRoadGroups_;
        std::vector<softRoads::Segment> roads_;
    };

private:
    // The layers (TerrainHook.layers.h), one per family, and what they share
    struct Map;
    class Game;
    class Layer;
    class Water;
    class Ground;
    class Plants;
    class Shadow;

    TerrainHook(const TerrainRenderer& renderer, const WorldDescription& desc, unsigned numTriangles,
                float textureColorDivisor);
    /// Adds a layer: built at once, called in the order of adding; its times go into this section of the profiler
    template<class T_Layer, class... T_Args>
    T_Layer* addLayer(frameProfile::Section section, T_Args&&... args);
    /// Height of each node in world pixels (from the vertices of the renderer, TerrainHookShadow.cpp)
    static std::vector<float> getNodeHeights(const MapView& view);
    /// The view of the map for the layers from the renderer and the description (terrain/MapView); live: only the
    /// addresses of the arrays of the renderer
    static void fillView(MapView& view, const TerrainRenderer& renderer, const WorldDescription& desc,
                         unsigned numTriangles);
    static void setLive(MapView& view, const TerrainRenderer& renderer);
    /// Texture of a terrain in the renderer (animation frame, 0 the first)
    static unsigned getTexture(const TerrainRenderer& renderer, MapIdx<MapTerrain> t, unsigned frame = 0);
    static unsigned getNumTerrains(const TerrainRenderer& renderer);

    const TerrainRenderer& renderer_;
    std::unique_ptr<Map> map_;
    /// The roads prepared by the image of the world look for the view between these points (FrameScope)
    struct ImageRoads
    {
        Position firstPt, lastPt;
        TerrainRenderer::PreparedRoads roads;
    };
    std::optional<ImageRoads> imageRoads_;
    /// A layer with the invalidation key of its last build, its section of the profiler and the time of its nodes in
    /// this frame (only while the profiler records)
    struct Entry
    {
        std::unique_ptr<TerrainLayer> layer;
        unsigned key;
        frameProfile::Section section;
        double nodeMs = 0.;
    };
    /// The layers in the order they are built and called
    std::vector<Entry> layers_;
    /// The layers by family (nullptr: the shader of the family is not built in)
    Water* water_ = nullptr;
    Ground* ground_ = nullptr;
    LavaLayer* lava_ = nullptr;
    RoadsLayer* roads_ = nullptr;
    Shadow* shadow_ = nullptr;
    /// This frame: the layers taking the visible nodes; the edge triangles replaced by the soft transitions and by the
    /// lava (index - first edge), nullptr: none
    std::vector<Entry*> nodeLayers_;
    /// The profiler times the layers in this frame (t_prep, PROFILE_LAYERS), the nodes one in NODE_SAMPLE
    bool profiling_ = false;
    unsigned nodeSample_ = 0;
    const std::vector<bool>* softEdges_ = nullptr;
    unsigned softFirstEdge_ = 0;
    const std::vector<bool>* lavaEdges_ = nullptr;
    unsigned lavaFirstEdge_ = 0;
    /// G-buffer: height of the terrain per vertex of the triangles of the nodes (as gl_vertices, 2 per node), empty:
    /// to be built (again after a change of the altitude)
    std::vector<float> gbufferHeights_;
    /// G-buffer with the extras of the water reflections: height and swamp mark per vertex (built with the heights)
    std::vector<float> gbufferSwamp_;
    /// G-buffer with the extras: nodes whose figures can mirror in the water or the swamp
    /// (gbuffer::buildReflectingNodes, built once from the triangles)
    std::vector<bool> reflectingNodes_;
};

} // namespace graphicsMod
