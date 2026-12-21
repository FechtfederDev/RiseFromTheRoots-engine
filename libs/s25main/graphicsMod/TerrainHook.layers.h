// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// The layers of the terrain hook (graphicsMod::TerrainLayer), one per family: water, ground, snow, lava, ground
// decoration, plants at the water, tall grass, soft roads, cast shadow of the terrain. Private to the hook: the layers
// are members of TerrainHook and read the map data of the TerrainRenderer as it does (never changing it).

#include "graphicsMod/GroundDecoration.h"
#include "graphicsMod/LavaSurface.h"
#include "graphicsMod/RiverFlow.h"
#include "graphicsMod/SoftRoads.h"
#include "graphicsMod/TallGrass.h"
#include "graphicsMod/TerrainHook.h"
#include "graphicsMod/TerrainShadow.h"
#include "graphicsMod/TerrainSurface.h"
#include "graphicsMod/WaterSurface.h"
#include "graphicsMod/terrain/DecorationLayer.h"
#include "graphicsMod/terrain/GroundOccupancy.h"
#include "graphicsMod/terrain/GroundState.h"
#include "graphicsMod/terrain/HdGround.h"
#include "graphicsMod/terrain/LavaLayer.h"
#include "graphicsMod/terrain/MapGame.h"
#include "graphicsMod/terrain/RoadsLayer.h"
#include "graphicsMod/terrain/SnowLayer.h"
#include "graphicsMod/terrain/TerrainKinds.h"
#include "graphicsMod/terrain/TerrainLayer.h"
#include "gameTypes/MapTypes.h"
#include "gameData/LandscapeDesc.h"
#include "gameData/TerrainDesc.h"
#include "gameData/WorldDescription.h"
#include <array>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

class GameWorldViewer;

namespace graphicsMod {

struct TerrainSurfaceData;
struct SwampPlantsData;

/// What the game shows on the map for the layers (terrain/MapGame), from the renderer, the viewer of the frame and the
/// game client (TerrainHookGame.cpp)
class TerrainHook::Game final : public MapGame
{
public:
    explicit Game(Map& map) : map_(map) {}
    unsigned getTexture(MapIdx<MapTerrain> t, unsigned frame) const override;
    std::vector<std::array<uint8_t, 4>> getRoadPixels(unsigned road) const override;
    bool hasViewer() const override;
    bool isAllVisible() const override;
    bool isFlagShown(MapPt pt, bool allVisible) const override;
    void refreshBlocked(const std::vector<unsigned>& nodes, std::vector<bool>& blocked, std::vector<bool>& known,
                        std::vector<bool>* onlyStone, std::vector<tallGrass::Obstacle>* obstacles) const override;
    /// (with a viewer) Asks the game what it shows on the ground of a due node (Map::occupancy)
    void askOccupied(unsigned node) const;
    unsigned getGlobalAnimation(unsigned short max, unsigned char factorNumerator, unsigned char factorDenumerator,
                                unsigned offset) const override;

private:
    Map& map_;
};

/// What the layers of one map share (TerrainMap: the view of the map, filled from the renderer and the description) and
/// what only the layers of the hook read: the renderer and the description, the viewer of this frame and whether the
/// coast shows the swamp as water in this frame (the ground layer decides it); what the game shows on the ground of the
/// nodes, asked by the layers (Game::refreshBlocked, Game::askOccupied) and whether the viewer sees all of the map
struct TerrainHook::Map : TerrainMap
{
    Map(const TerrainRenderer& renderer, const WorldDescription& desc, float textureColorDivisor,
        std::array<float, 2> period)
        : TerrainMap(textureColorDivisor, period), renderer(renderer), desc(desc), gameView(*this)
    {
        game = &gameView;
    }
    const TerrainRenderer& renderer;
    const WorldDescription& desc;
    /// Viewer of the world drawn now (taken from the frame context in beginFrame if it draws this terrain): what the
    /// game shows on the ground (roads, flags, buildings, fields, boundary stones), as the player sees it. Read only.
    /// nullptr: nothing is left out
    const GameWorldViewer* viewer = nullptr;
    bool swamp = false;
    /// The ice floes are drawn by the water shader (waterSurface::getFloes), not from their texture, of this ice (the
    /// ground layer takes it from the HD ground of the ice)
    bool floes = false;
    waterSurface::FloeIce floeIce;
    GroundOccupancy occupancy;
    bool allVisible = false;
    Game gameView;
};

/// Base of the layers of the hook: the shared data of the map under the names the hook used
class TerrainHook::Layer : public MapLayer
{
protected:
    explicit Layer(Map& map) : MapLayer(map), map_(map), renderer_(map.renderer), viewer_(map.viewer) {}
    std::vector<float> getNodeHeights() const { return TerrainHook::getNodeHeights(view_); }

    Map& map_;
    const TerrainRenderer& renderer_;
    const GameWorldViewer* const& viewer_;
};

/// Water (TerrainHookWater.cpp): the distance of the water to the shore for the water surface shader, with the swamp of
/// the greenland as water or without, the flow of the rivers and the fish under the water surface
class TerrainHook::Water final : public Layer
{
public:
    explicit Water(Map& map) : Layer(map) {}
    ~Water() override;
    void build() override;
    void beginFrame(const frame::FrameContext& context) override;
    bool wantsNodes() const override { return fish_ || stones_; }
    void addNode(unsigned firstTriangle, const MapPos& posOffset) override;
    bool hasOverlays() const override { return fish_; }
    void draw(Stage stage) override;

    /// Distance to the shore drawn in this frame: with the swamp as water or without
    const waterSurface::ShoreDistance* shore() const
    {
        if(map_.swamp)
            return swampShore_.get();
        return map_.floes && floeShore_ ? floeShore_.get() : waterShore_.get();
    }
    const waterSurface::ShoreDistance* getWaterShore() const { return waterShore_.get(); }
    const waterSurface::ShoreDistance* getSwampShore() const { return swampShore_.get(); }
    const waterSurface::ShoreDistance* getFloeShore() const { return floeShore_.get(); }
    /// Per triangle: water without the swamp, the swamp
    const std::vector<bool>& getWaterTriangles() const { return waterTriangles_; }
    const std::vector<bool>& getSwampTriangles() const { return swampTriangles_; }
    /// The water surface shader for the triangles of a terrain (TerrainScope) and for the edges of an edge type
    void openScope(std::optional<waterSurface::DrawScope>& scope, MapIdx<MapTerrain> t) const;
    void openEdgeScope(std::optional<waterSurface::DrawScope>& scope, MapIdx<MapEdgeType> edge) const;

private:
    void buildShore(const MapView& desc, unsigned numTriangles);
    /// Flow of the rivers (graphicsMod::riverFlow): built from the water alone (the swamp never flows) the first time
    /// it is wanted, given to both shores and to the control channel
    void beginRiverFrame();

    /// Distance of water to the shore for the water surface shader
    std::unique_ptr<waterSurface::ShoreDistance> waterShore_;
    /// The same with the swamp of the greenland as water (only if the map has swamp)
    std::unique_ptr<waterSurface::ShoreDistance> swampShore_;
    /// The same as waterShore_ with the share of ice floes of the corners (only if the map has ice floes, water_floes)
    std::unique_ptr<waterSurface::ShoreDistance> floeShore_;
    /// Water per triangle without the swamp (for the flow of the rivers), the triangles of the swamp
    std::vector<bool> waterTriangles_;
    std::vector<bool> swampTriangles_;
    /// Flow of the rivers on the water alone, carried by both shores (only once wanted, riverFlow::isWanted)
    std::unique_ptr<riverFlow::Field> waterRiver_;
    /// This frame: the fish under the water surface are drawn (graphicsMod::waterFish)
    bool fish_ = false;
    /// This frame: the stones near the shore of the visible nodes are noted (water_surf_stone, see addNode)
    bool stones_ = false;
    /// Per node: the foot of a stone that stands there, all 0 if none (as the visible nodes showed it, the fog of war
    /// keeps the last state), and whether the shores have to take the set anew
    std::vector<waterSurface::Footprint> stoneNodes_;
    /// Per node: the border stones in the water drawn there (a bit per BorderStonePos, as drawn, also in the fog of
    /// war) and the foot of one, the second source of obstacles; the strength the shores took them with
    struct BorderStones
    {
        waterSurface::Footprint foot;
        uint8_t positions = 0;
        bool operator==(const BorderStones& o) const { return positions == o.positions && foot == o.foot; }
        bool operator!=(const BorderStones& o) const { return !(*this == o); }
    };
    std::vector<BorderStones> borderNodes_;
    float borderShare_ = 0.f;
    bool stonesDirty_ = false;
    /// Notes the border stones in the water at a node (as drawn, vis: its visibility) and adds them to the spray
    void addBorderStones(const MapPt& pt, const MapPos& posOffset, Visibility vis);
};

/// Ground (TerrainHookGround.cpp): the terrain surface shader for land, mountains and snow (variation, materials, fine
/// detail and its calm zone), the soft transitions between the terrains and the coast (soft beaches, the water layer on
/// the land and its swash over the roads)
class TerrainHook::Ground final : public Layer, public GroundState
{
public:
    Ground(Map& map, const Water* water);
    ~Ground() override;
    void setSnow(const SnowLayer* snow) { snow_ = snow; }
    /// The snow look (the snow blends softly only with it) and the soft border of the ground only walked on
    unsigned getKey() const override;
    /// (built again only while the terrain surface is shown)
    bool isRebuildDue() const override;
    void build() override;
    void beginFrame(const frame::FrameContext& context) override;
    bool wantsNodes() const override { return calmZone_ || softTransitions_; }
    void addNode(unsigned firstTriangle, const MapPos& posOffset) override;
    /// (the kept vertices of the node are built again)
    void trianglesChanged(unsigned node) override;
    bool hasOverlays() const override { return softTransitions_; }
    void draw(Stage stage) override;

    /// Counts the builds of the data (the snow builds its field again with each)
    unsigned getGeneration() const override { return generation_; }
    /// This frame: the terrain surface is shown
    bool isShown() const override { return surface_ != nullptr; }
    /// The data was built with the snow look and the map has snow terrain; the looks per terrain
    bool hasSnow() const override;
    bool hasRock() const override;
    const std::vector<terrainMountain::Look>& getMountainLooks() const override;
    /// The terrain is the cobble ground at the lava (terrainLavaGround)
    bool isLavaGround(unsigned terrain) const override;
    std::array<float, 9> getTone(unsigned terrain) const override;
    const hdGround::Tile* getHdLavaStones(unsigned terrain) const override;
    /// This frame: the coast is shown, with the swamp as water
    bool isCoast() const { return coast_; }
    bool isSwamp() const { return swamp_; }
    /// The swamp was drawn as water in the last frame drawn in colour (for the G-buffer of the mask pass)
    bool isSwampShown() const { return swampShown_; }
    /// This frame: the edge triangles replaced by the soft transitions (index - firstEdge), nullptr: none
    const std::vector<bool>* getReplacedEdges(unsigned& firstEdge) const;
    /// The terrain surface shader for the triangles of a terrain (waterActive: the water surface draws them) and for
    /// the edges of an edge type
    void openScope(std::optional<terrainSurface::DrawScope>& terrain, std::optional<terrainDetail::CalmScope>& calm,
                   std::optional<terrainMountain::AttributeScope>& mount, MapIdx<MapTerrain> t, bool waterActive) const;
    void openEdgeScope(std::optional<terrainSurface::DrawScope>& terrain, MapIdx<MapEdgeType> edge) const;

private:
    const waterSurface::ShoreDistance* shore() const { return water_ ? water_->shore() : nullptr; }
    void buildSurface(const MapView& desc, unsigned numTriangles);
    /// Calm of a node for the calm zone of the fine detail in this frame (terrainDetail::getNodeCalm)
    float getNodeCalm(unsigned x, unsigned y);
    /// The overlays of the soft transitions of a triangle per terrain into overlays and the water layer of the coast
    /// into shore (nullptr: left out)
    void addOverlays(unsigned triangle, const MapPos& posOffset,
                     std::vector<std::vector<terrainSurface::OverlayVertex>>* overlays,
                     std::vector<waterSurface::ShoreEdgeVertex>* shore);
    /// Kept vertices (nodeCache): built again where missing for the visible nodes of this frame (once per frame)
    void prepareCaches();
    /// This frame: the water layer of the coast has vertices
    bool hasShoreVertices();
    /// Look of a terrain in this frame (the mean color of the snow; below 0 while the snow look is off)
    terrainMountain::Look getMountainLook(MapIdx<MapTerrain> t) const;
    void drawTransitions();
    void drawCoastWater(bool swashOnly);
    /// HD ground textures of this frame (hdPaints_), read from the active HD package when it changed
    void updateHdPaints();
    /// HD ground texture of a terrain in this frame, nullptr: its original texture
    const hdGround::Paint* getHdPaint(MapIdx<MapTerrain> t) const;
    /// The ice of the floes drawn by the water shader: the HD ground of the first ice terrain that has a texture
    waterSurface::FloeIce getFloeIce() const;

    const Water* const water_;
    const SnowLayer* snow_ = nullptr;
    /// Soft transitions and materials for the terrain surface shader
    std::unique_ptr<TerrainSurfaceData> surfaceData_;
    unsigned generation_ = 0;
    /// This frame: terrain surface shown, soft transitions, coast, set of transitions used
    TerrainSurfaceData* surface_ = nullptr;
    bool softTransitions_ = false;
    bool coast_ = false;
    /// This frame: the border of the rock wider with tufts (mountainLook seam, with the soft transitions)
    bool rockSeam_ = false;
    /// The swamp is drawn as water (with the coast, waterSurface::getSwamp)
    bool swamp_ = false;
    bool swampShown_ = false;
    /// The ice floes are drawn by the water shader (with the coast, waterSurface::getFloes)
    bool floes_ = false;
    unsigned blendSet_ = 0;
    /// This frame: calm zone of the fine detail around objects on the ground (TerrainSurfaceData::calm)
    bool calmZone_ = false;
    /// This frame: the vertices of the transitions and the coast are kept over the frames (nodeCache), made ready
    bool cached_ = false;
    bool prepared_ = false;
    /// This frame: the HD ground texture per terrain (hdGround; without a tile its original texture)
    std::vector<hdGround::Paint> hdPaints_;
    /// This frame: getTone per terrain (empty: all the identity)
    std::vector<std::array<float, 9>> hdTones_;
    /// This frame: getHdLavaStones per terrain (empty: all original)
    std::vector<const hdGround::Tile*> hdLavaStones_;
    /// Names of the terrains of the map (the HD ground reads only theirs)
    std::vector<std::string> terrainNames_;
    /// Mean color of the original texture per terrain, read once for an HD ground texture (color match, tone)
    std::vector<std::optional<std::array<float, 3>>> originalMeans_;
    std::vector<bool> isOriginalMeanRead_;
};

/// Plants at the water (TerrainHookDecoration.cpp): swamp plants (groundDecoration::addSwampClumps) in and at the swamp
/// drawn as water, reeds and rushes at the green coasts of lakes and seas
class TerrainHook::Plants final : public Layer
{
public:
    Plants(Map& map, const Water* water, const Ground* ground);
    ~Plants() override;
    void build() override;
    void beginFrame(const frame::FrameContext& context) override;
    bool wantsNodes() const override { return swampPlants_ || coastPlants_; }
    void addNode(unsigned firstTriangle, const MapPos& posOffset) override;
    void trianglesChanged(unsigned node) override;
    bool hasOverlays() const override;
    void draw(Stage stage) override;

private:
    /// From the distance to the shore with the swamp as water
    void buildSwampPlants(const MapView& desc);
    /// The same for the coasts of lakes and seas (groundDecoration::getCoastNodeProfile), without the swamp
    void buildCoastPlants(const MapView& desc);
    /// Builds plants from the shore distance (water: per terrain index, which ground is a green shore: coast only)
    std::unique_ptr<SwampPlantsData> buildPlants(const MapView& desc, const waterSurface::ShoreDistance& shore,
                                                 bool coast);
    void drawSwampPlants(SwampPlantsData& plants, unsigned stage, float densityFactor);

    const Water* const water_;
    const Ground* const ground_;
    /// Clumps of the swamp plants per triangle (only if the map has swamp), this frame: shown
    std::unique_ptr<SwampPlantsData> swampData_;
    SwampPlantsData* swampPlants_ = nullptr;
    /// Clumps of the reeds at the green coasts per triangle (the coast of lakes and seas, without the swamp), this
    /// frame: shown
    std::unique_ptr<SwampPlantsData> coastData_;
    SwampPlantsData* coastPlants_ = nullptr;
    /// Shore nodes of all lakes of the map (the last coast build, for the status)
    unsigned coastShoreNodes_ = 0;
};

/// Cast shadow of the terrain (TerrainHookShadow.cpp, graphicsMod::terrainShadow): the field of the shadow heights
/// while wanted, built from the heights of the renderer and computed again where heights changed; the visible nodes of
/// the frame and the darkening of the ground under them
class TerrainHook::Shadow final : public Layer
{
public:
    explicit Shadow(Map& map) : Layer(map) {}
    ~Shadow() override;
    void build() override {}
    void beginFrame(const frame::FrameContext& context) override;
    bool wantsNodes() const override { return shadow_; }
    void addNode(unsigned firstTriangle, const MapPos& posOffset) override;
    void draw(Stage stage) override;
    /// The height of this node (vertex index) changed: computed again before the next frame
    void altitudeChanged(unsigned node) { shadowChanged_.push_back(node); }

private:
    void drawShadow(const MapView& desc);

    /// The shadow heights (built when wanted), the nodes whose height changed since, the nodes drawn in this frame with
    /// their offset (only while the ground shadow is shown), the brightness factor of the ground per node for the level
    /// shadowFactorsLevel_ (0: to be computed)
    std::unique_ptr<terrainShadow::Field> shadowField_;
    /// The sun the field was built for (frame::getSunKey)
    unsigned shadowSun_ = 0;
    std::vector<unsigned> shadowChanged_;
    bool shadow_ = false;
    std::vector<std::pair<unsigned, MapPos>> shadowNodes_;
    std::vector<float> shadowFactors_;
    unsigned shadowFactorsLevel_ = 0;
};

/// Milliseconds since start (the timings of the profiler and of the shadow field)
inline double msSince(const std::chrono::steady_clock::time_point& start)
{
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

/// The water profile of a terrain (TerrainHookWater.cpp; the other kinds of terrain: terrain/TerrainKinds.h)
namespace terrainKinds {
    /// Water profile by the landscape of a water terrain (wasteland: S2 landscape 1, mud)
    inline waterSurface::Landscape getWaterLandscape(const MapView& desc, MapIdx<MapTerrain> t)
    {
        const MapLandscape& ls = desc.get(desc.get(t).landscape);
        if(ls.s2Id == 1)
            return waterSurface::Landscape::Wasteland;
        return ls.isWinter ? waterSurface::Landscape::Winter : waterSurface::Landscape::Greenland;
    }
} // namespace terrainKinds

/// What the game shows on the ground, as the player sees it (TerrainHookDecoration.cpp)
namespace terrainGround {
    /// What the game shows on the ground of a node, as the player sees it (in the fog of war: as last seen)
    struct Ground
    {
        /// A building, construction site, field, flag, boundary stone or road; invisible nodes count as occupied
        bool occupied = true;
        /// Occupied by a boundary stone and nothing else
        bool onlyStone = false;
        /// The object on the node as the tall grass grows around it (getObstacle)
        tallGrass::Obstacle obstacle = tallGrass::Obstacle::None;
    };
    Ground getGround(const GameWorldViewer& gwv, MapPoint pt, bool allVisible);
} // namespace terrainGround

} // namespace graphicsMod
