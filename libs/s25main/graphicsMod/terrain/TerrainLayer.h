// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "MapView.h"
#include <array>

namespace graphicsMod {

namespace frame {
    struct FrameContext;
}
class MapGame;

/// One layer of the terrain of the graphics mod (phase P2 of the pass list, frame/Pass): the ground with its soft
/// transitions and the coast, the snow, the lava, the ground decoration, the tall grass, the plants at the water, the
/// soft roads, the water, the cast shadow of the terrain. The terrain hook (graphicsMod::TerrainHook) owns the layers
/// of a map and calls them in a fixed order: build once for the map, beginFrame and addNode for every visible node in
/// each frame, draw at the stages of the terrain. A layer keeps the data it built for the map and builds it again only
/// when its invalidation key changes (the values of the switches the data depends on). Display only: nothing here goes
/// into game state, savegames, replays or network.
class TerrainLayer
{
public:
    /// Points of the terrain where layers draw, in this order: after the triangles of the terrain (alpha blending on)
    /// the overlay stages, after the roads the last two
    enum class Stage
    {
        /// Soft transitions between the terrains
        Transitions,
        /// Ground decoration on the land
        Decoration,
        /// Water layer of the coast on the land
        CoastWater,
        /// Fish under the water surface
        Fish,
        /// Plants in the swamp and at the coast
        Plants,
        /// Tall grass on the meadows
        TallGrass,
        /// Charred seam of the lava on the ground
        LavaSeam,
        /// Swash of the surf over the roads at the shore
        Swash,
        /// Cast shadow of the terrain over all of the ground drawn so far
        Shadow
    };
    static constexpr unsigned NUM_OVERLAY_STAGES = 7;

    TerrainLayer() = default;
    TerrainLayer(const TerrainLayer&) = delete;
    TerrainLayer& operator=(const TerrainLayer&) = delete;
    virtual ~TerrainLayer() = default;

    /// Invalidation key: the values of the inputs the data of the layer is built from (switches, the build of another
    /// layer). When it differs from the key of the last build, the hook calls build again before beginFrame.
    virtual unsigned getKey() const { return 0; }
    /// The data may be built again in this frame (e.g. only while the layer is shown or once it has data)
    virtual bool isRebuildDue() const { return true; }
    /// Builds the data of the layer for the map (when the map is shown and again after a change of the key)
    virtual void build() = 0;
    /// Start of the frame: what the layer draws in this frame
    virtual void beginFrame(const frame::FrameContext& context) = 0;
    /// The layer takes the visible nodes of this frame (addNode)
    virtual bool wantsNodes() const { return false; }
    /// Both triangles of a visible node (index of the first) at the offset they are drawn with
    virtual void addNode(unsigned /*firstTriangle*/, const MapPos& /*posOffset*/) {}
    /// The renderer changed the triangles of this node (positions, shading or texture, e.g. heights or the fog of war)
    virtual void trianglesChanged(unsigned /*node*/) {}
    /// The layer draws at an overlay stage in this frame
    virtual bool hasOverlays() const { return false; }
    /// Draws at this stage
    virtual void draw(Stage /*stage*/) {}

    /// The hook gives the layer the frame context before beginFrame (the context stays the same object); the layer
    /// draws and opens its draw scopes with it in this frame
    void setFrame(const frame::FrameContext& context) { frame_ = &context; }

protected:
    /// The frame context of beginFrame (set by the hook when it adds the layer and before each beginFrame)
    const frame::FrameContext& frame() const { return *frame_; }

private:
    const frame::FrameContext* frame_ = nullptr;
};

/// What the layers of one map share: the view of the map (filled by the terrain hook), the divisor of the colors of
/// the renderer, the size of the map in pixels (the surfaces wrap around with it) and what the game shows (the hook)
struct TerrainMap
{
    TerrainMap(float textureColorDivisor, std::array<float, 2> period)
        : textureColorDivisor(textureColorDivisor), period(period)
    {}
    MapView view;
    const float textureColorDivisor;
    const std::array<float, 2> period;
    /// What the game shows (terrain/MapGame), set by the hook before the first layer is added
    const MapGame* game = nullptr;
};

/// Base of the layers of the terrain: the shared data of the map
class MapLayer : public TerrainLayer
{
protected:
    explicit MapLayer(const TerrainMap& map)
        : view_(map.view), game_(*map.game), textureColorDivisor_(map.textureColorDivisor), period_(map.period)
    {}

    const MapView& view_;
    const MapGame& game_;
    const float textureColorDivisor_;
    const std::array<float, 2>& period_;
};

} // namespace graphicsMod
