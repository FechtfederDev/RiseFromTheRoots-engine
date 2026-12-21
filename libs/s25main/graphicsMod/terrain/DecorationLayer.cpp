// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/terrain/DecorationLayer.h"
#include "graphicsMod/GroundDecoration.h"
#include "graphicsMod/TallGrass.h"
#include "graphicsMod/TerrainSurface.h"
#include "graphicsMod/core/ColorMatrix.h"
#include "graphicsMod/core/DevConfig.h"
#include "graphicsMod/core/FrameProfile.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/terrain/ClumpOrder.h"
#include "graphicsMod/terrain/ClumpScales.h"
#include "graphicsMod/terrain/GroundState.h"
#include "graphicsMod/terrain/MapGame.h"
#include "graphicsMod/terrain/MountainLook.h"
#include "graphicsMod/terrain/TerrainKinds.h"
#include <glad/glad.h>
#include <algorithm>
#include <chrono>

// The layers of the ground decoration of the terrain hook (graphicsMod/GroundDecoration, graphicsMod/TallGrass): the
// decoration on the land, the plants in the swamp and at the coast, the tall grass on the meadows. All of them are left
// out where the game shows something on the ground (terrainGround::isOccupied).

namespace graphicsMod {

using terrainKinds::isFloeTerrain;
using terrainKinds::isIceTerrain;
using terrainKinds::isSwampTerrain;

/// Data of the ground decoration (graphicsMod/GroundDecoration)
struct DecorationData
{
    groundDecoration::Landscape landscape = groundDecoration::Landscape::Greenland;
    /// Profile per node (densities and look, groundDecoration::getNodeProfile)
    std::vector<std::array<float, groundDecoration::PROFILE_FLOATS>> nodes;
    /// Large scale variation per node (groundDecoration::getVariationField), applied with the strength of the setting
    std::vector<std::array<float, groundDecoration::VARIATION_FLOATS>> variation;
    /// Per triangle: the decoration is drawn on it (land or mountain, not ice or swamp, a corner with decoration)
    std::vector<bool> triangles;
    /// This frame: the visible decorated triangles with the offset they are drawn at
    std::vector<std::pair<unsigned, MapPos>> visible;
    /// This frame (valid where vertexStamp == stamp): one vertex per node and offset, its node, the triangles as
    /// indices into the vertices; per node: its vertex, the offset of that vertex, blocked by the game (stamp)
    std::vector<groundDecoration::Vertex> vertices;
    std::vector<unsigned> vertexNodes;
    std::vector<unsigned> indices;
    std::vector<unsigned> vertexIndex;
    std::vector<MapPos> vertexOffset;
    std::vector<unsigned> vertexStamp;
    /// The visible triangles of the frame the vertices were built for (the same again: they are kept)
    std::vector<std::pair<unsigned, MapPos>> builtFor;
    unsigned builtVariation = 0;
    /// Per node the patch field of the tall grass where it grows (tallGrass::getPatch, empty without deco_grass_fill):
    /// the short lawn follows it with tallGrass::isLawnFilled; the vertices were built with it
    std::vector<float> lawnPatch;
    bool builtLawn = false;
    /// Counts the builds of the vertices (the tint of the tall grass is drawn with them)
    unsigned builds = 0;
    /// Per node: blocked by the game, known at all (refreshed a share of the nodes per frame, see
    /// markDecorationBlocked)
    std::vector<bool> blocked;
    std::vector<bool> blockedKnown;
    /// Per node: blocked by a boundary stone and nothing else (the tall grass grows there with deco_grass_free)
    std::vector<bool> onlyStone;
    /// Per node: the object standing on it as the tall grass grows around it (tallGrass::Obstacle, refreshed with
    /// blocked)
    std::vector<tallGrass::Obstacle> obstacles;
    unsigned stamp = 0;
};

/// Data of the tall grass (tallGrass::addClumps)
struct TallGrassData
{
    /// The meadows of the greenland or the tussocks of the wasteland (the landscape of the decoration)
    tallGrass::Profile profile = tallGrass::Profile::Meadow;
    /// Clumps of all triangles in the order of the triangles: those of triangle t are firstClump[t] to
    /// firstClump[t + 1]
    std::vector<tallGrass::Clump> clumps;
    std::vector<unsigned> firstClump;
    /// Number of the clumps per terrain
    std::vector<unsigned> terrainClumps;
    /// Per node: clumps per triangle expected at the densest stage (tallGrass::getNodeAmount); the share of the ground
    /// they cover at coverStage (tallGrass::getCoverage)
    std::vector<float> nodeAmount;
    std::vector<float> nodeCover;
    /// The wasteland: per node the patch field (the patches grow outwards with the stage,
    /// wastelandGrass::getStageShare)
    std::vector<float> nodePatch;
    unsigned coverStage = 0;
    /// This frame: the visible triangles with clumps and the offset they are drawn at
    std::vector<std::pair<unsigned, MapPos>> visible;
    /// Built for these visible triangles and this stage: the clumps that grow, back to front, with their offset (kept
    /// over the frames, clumpOrder)
    std::vector<std::pair<unsigned, MapPos>> builtFor;
    unsigned builtStage = 0;
    std::unique_ptr<clumpOrder::ClumpOrder> order;
    /// The scales of the clumps at the objects on their corners, kept over the frames
    std::unique_ptr<clumpScales::ClumpScales> scales;
    std::vector<tallGrass::Vertex> vertices;
    /// The tint of the patches is drawn with the vertices of the ground decoration (one per visible node, its shading
    /// and whether the game shows something there): the coverage per vertex, for this build of them and this stage
    std::vector<float> tintCover;
    /// With deco_grass_free: per vertex of the decoration its position, shading, the free share for the tall grass
    /// (shifted, tallGrass::getFreeShift) and its blue, instead of the colors of the decoration
    std::vector<std::array<float, 5>> tintVertices;
    unsigned tintBuilds = 0;
    unsigned tintStage = 0;
};

void addClumpTriangles(std::vector<std::pair<unsigned, MapPos>>& visible, const std::vector<unsigned>& firstClump,
                       unsigned firstTriangle, const MapPos& posOffset)
{
    for(const unsigned tri : {firstTriangle, firstTriangle + 1})
    {
        if(firstClump[tri + 1] > firstClump[tri])
            visible.emplace_back(tri, posOffset);
    }
}

DecorationLayer::DecorationLayer(const TerrainMap& map) : MapLayer(map) {}

DecorationLayer::~DecorationLayer() = default;

unsigned DecorationLayer::getKey() const
{
    // (built again when deco_bare switched the profile of the second desert of the greenland, deco_sand that of the
    // sand or the seam of the rock its stones at the foot)
    return (groundDecoration::getBare() > 0 ? 1u : 0u) | (mountainLook::hasSeam() ? 2u : 0u)
           | (groundDecoration::hasSandDecoration() ? 0u : 4u);
}

void DecorationLayer::build()
{
    buildDecoration(view_);
}

void DecorationLayer::beginFrame(const frame::FrameContext& context)
{
    // Ground decoration on the land, left out where the game shows something on the ground
    // (far out it fades and is left out with the far zoom simplification of the second level, far_zoom_lod)
    deco_ = groundDecoration::isShown(context) && decoData_
                && groundDecoration::isLandscapeEnabled(decoData_->landscape) && context.farZoomKeep(2) > 0.f ?
              decoData_.get() :
              nullptr;
    if(deco_)
    {
        deco_->visible.clear();
        // (a new stamp: vertices are built again, once, in this frame, if the visible triangles changed)
        if(++deco_->stamp == 0)
        {
            std::fill(deco_->vertexStamp.begin(), deco_->vertexStamp.end(), 0u);
            deco_->builtFor.clear();
            deco_->stamp = 1;
        }
    }
}

void DecorationLayer::addNode(unsigned firstTriangle, const MapPos& posOffset)
{
    for(const unsigned tri : {firstTriangle, firstTriangle + 1})
    {
        if(deco_->triangles[tri])
            deco_->visible.emplace_back(tri, posOffset);
    }
}

bool DecorationLayer::hasOverlays() const
{
    return deco_ && !deco_->visible.empty();
}

void DecorationLayer::draw(Stage stage)
{
    // The ground decoration on the land (under the water layer of the coast, which covers it at the shore)
    if(stage == Stage::Decoration && hasOverlays())
        drawDecoration();
}

GrassLayer::GrassLayer(const TerrainMap& map, DecorationLayer& decoration, const GroundState* ground)
    : MapLayer(map), decoration_(decoration), ground_(ground)
{}

GrassLayer::~GrassLayer() = default;

unsigned GrassLayer::getKey() const
{
    // (built again when deco_grass_fill changed its patches)
    return tallGrass::getFill();
}

void GrassLayer::build()
{
    buildTallGrass(view_);
}

void GrassLayer::beginFrame(const frame::FrameContext& context)
{
    // Tall grass on the meadows (own switch deco_grass, with the decoration of the greenland)
    grass_ = decoration_.getShown() && grassData_ && tallGrass::isShown(context, grassData_->profile) ?
               grassData_.get() :
               nullptr;
    if(grass_)
        grass_->visible.clear();
}

void GrassLayer::addNode(unsigned firstTriangle, const MapPos& posOffset)
{
    addClumpTriangles(grass_->visible, grass_->firstClump, firstTriangle, posOffset);
}

void GrassLayer::trianglesChanged(unsigned node)
{
    if(grassData_)
        grassData_->order->trianglesChanged(node);
}

void GrassLayer::draw(Stage stage)
{
    // The tall grass on the meadows (after the water layer of the coast: it ends well before the shore anyway)
    if(stage == Stage::TallGrass && grass_ && decoration_.hasOverlays())
        drawTallGrass();
}

void DecorationLayer::buildDecoration(const MapView& desc)
{
    const MapView& r = view_;
    const MapPt size = r.size;
    const auto& terrain = r.terrain;
    // Profile per terrain by the landscape data of the game (not by the color)
    std::vector<std::optional<groundDecoration::Profile>> profiles(r.getNumTerrains());
    std::vector<groundDecoration::Landscape> landscapes(profiles.size());
    for(unsigned i = 0; i < profiles.size(); i++)
    {
        const MapIdx<MapTerrain> t(i);
        const MapTerrain& td = desc.get(t);
        const MapLandscape& ls = desc.get(td.landscape);
        landscapes[i] = ls.isWinter ? groundDecoration::Landscape::Winter :
                                      (ls.s2Id == 1 ? groundDecoration::Landscape::Wasteland :
                                                      groundDecoration::Landscape::Greenland);
        if(td.kind == MapTerrainKind::Land || td.kind == MapTerrainKind::Mountain)
            profiles[i] = groundDecoration::getProfile(landscapes[i], td.s2Id);
    }
    // Colors by the landscape of the first decorated terrain on the map
    std::optional<groundDecoration::Landscape> landscape;
    for(unsigned i = 0; i < terrain.size() * 2 && !landscape; i++)
    {
        const unsigned t = terrain[i / 2][i % 2].value;
        if(profiles[t])
            landscape = landscapes[t];
    }
    if(!landscape)
        return;
    auto data = std::make_unique<DecorationData>();
    data->landscape = *landscape;
    const auto profileOf = [&](unsigned tri) { return profiles[terrain[tri / 2][tri % 2].value]; };
    data->nodes.resize(static_cast<size_t>(size.x) * size.y);
    std::vector<bool> nodeDecorated(data->nodes.size());
    // Stones rolled down from the rock onto the land at its foot (mountainLook seam): density and size of the stones
    // of the profile (groundDecoration::PROFILE_FLOATS: grass, stones, cracks, dust | height, dry, flowers, size)
    constexpr unsigned PROFILE_GRASS = 0, PROFILE_STONES = 1, PROFILE_STONE_SIZE = 7;
    const std::vector<bool> rock = mountainLook::hasSeam() ? mountainLook::getRockTriangles(r) : std::vector<bool>();
    const std::vector<float> foot = rock.empty() ? std::vector<float>() : mountainLook::getFootCloseness(r, rock);
    bool any = false;
    GRAPHICS_MOD_FOREACH_NODE(size)
    {
        const unsigned idx = r.vertexIdx(pt);
        const auto tri = [&](MapDir dir, unsigned j) { return r.vertexIdx(r.neighbour(pt, dir)) * 2 + j; };
        // The 6 triangles around the node: its own two, the second of the west neighbour, both of the north west one
        // and the first of the north east one
        const std::array<unsigned, 6> around = {{idx * 2 + 1, idx * 2, tri(MapDir::West, 1), tri(MapDir::NorthWest, 0),
                                                 tri(MapDir::NorthWest, 1), tri(MapDir::NorthEast, 0)}};
        std::array<std::optional<groundDecoration::Profile>, 6> p;
        for(unsigned k = 0; k < 6; k++)
            p[k] = profileOf(around[k]);
        data->nodes[idx] = groundDecoration::getNodeProfile(p);
        groundDecoration::addPatches(data->nodes[idx], pt.x, pt.y);
        if(!foot.empty() && foot[idx] > 0.f)
        {
            auto& profile = data->nodes[idx];
            profile[PROFILE_GRASS] *= mountainLook::getFootGrass(foot[idx]);
            profile[PROFILE_STONES] = std::max(profile[PROFILE_STONES], mountainLook::getFootStones(foot[idx]));
            profile[PROFILE_STONE_SIZE] =
              std::max(profile[PROFILE_STONE_SIZE], mountainLook::getFootStoneSize(foot[idx]));
        }
        // Nodes at water, lava, the swamp or ice get none: the decoration ends before the shore (its wet band and the
        // edge textures of the water lie there) and the rim of the lava
        for(const unsigned t : around)
        {
            const MapIdx<MapTerrain> td = terrain[t / 2][t % 2];
            const MapTerrainKind kind = desc.get(td).kind;
            if(kind == MapTerrainKind::Water || kind == MapTerrainKind::Lava || isSwampTerrain(desc, td)
               || isIceTerrain(desc, td))
            {
                std::fill_n(data->nodes[idx].begin(), 4, 0.f);
                break;
            }
        }
        const auto& n = data->nodes[idx];
        nodeDecorated[idx] = n[0] > 0.f || n[1] > 0.f || n[2] > 0.f || n[3] > 0.f;
        any = any || nodeDecorated[idx];
    }
    // Tufts of the land a little way up the rock (mountainLook seam): the profile of the foot next to it, with fewer
    // tufts
    if(!rock.empty())
    {
        const std::vector<bool> side = mountainLook::getRockSide(r, rock);
        const auto before = data->nodes;
        GRAPHICS_MOD_FOREACH_NODE(size)
        {
            const unsigned idx = r.vertexIdx(pt);
            if(!side[idx])
                continue;
            for(const MapDir dir : MAP_DIRS)
            {
                const unsigned nb = r.vertexIdx(r.neighbour(pt, dir));
                if(foot[nb] < 1.f
                   || before[nb][PROFILE_GRASS] * mountainLook::ROCK_SIDE_GRASS <= data->nodes[idx][PROFILE_GRASS])
                    continue;
                data->nodes[idx] = before[nb];
                data->nodes[idx][PROFILE_GRASS] *= mountainLook::ROCK_SIDE_GRASS;
                nodeDecorated[idx] = true;
                any = true;
            }
        }
    }
    if(!any)
        return;
    // Drawn on land and mountains with a decorated corner (so tufts growing over the edge of a decorated terrain are
    // not cut), never on water, lava, ice or the swamp (drawn as water)
    data->triangles.resize(terrain.size() * 2);
    for(unsigned tri = 0; tri < data->triangles.size(); tri++)
    {
        const MapIdx<MapTerrain> t = terrain[tri / 2][tri % 2];
        const MapTerrainKind kind = desc.get(t).kind;
        if((kind != MapTerrainKind::Land && kind != MapTerrainKind::Mountain) || isIceTerrain(desc, t)
           || isSwampTerrain(desc, t))
            continue;
        for(const unsigned corner : terrainSurface::getCorners(size.x, size.y, tri))
            data->triangles[tri] = data->triangles[tri] || nodeDecorated[corner];
    }
    data->variation.resize(data->nodes.size());
    GRAPHICS_MOD_FOREACH_NODE(size)
    data->variation[r.vertexIdx(pt)] = groundDecoration::getVariationField(pt.x, pt.y, size.x, size.y);
    data->vertexIndex.assign(data->nodes.size(), 0u);
    data->vertexOffset.assign(data->nodes.size(), MapPos(0, 0));
    data->vertexStamp.assign(data->nodes.size(), 0u);
    data->blocked.assign(data->nodes.size(), false);
    data->blockedKnown.assign(data->nodes.size(), false);
    data->onlyStone.assign(data->nodes.size(), false);
    data->obstacles.assign(data->nodes.size(), tallGrass::Obstacle::None);
    decoData_ = std::move(data);
}

void DecorationLayer::markDecorationBlocked(const std::vector<unsigned>& nodes)
{
    DecorationData& deco = *deco_;
    game_.refreshBlocked(nodes, deco.blocked, deco.blockedKnown, &deco.onlyStone, &deco.obstacles);
}

void DecorationLayer::drawDecoration()
{
    const frameProfile::Scope profile(frameProfile::Deco);
    const MapView& r = view_;
    DecorationData& deco = *deco_;
    const auto start = std::chrono::steady_clock::now();
    // One vertex per node (and offset, which differs only where the map wraps around), shared by its triangles; kept
    // while the same triangles are visible
    const unsigned variation = groundDecoration::getVariation();
    // (the short lawn follows the patch field of the tall grass while that is shown, deco_grass_fill)
    const bool lawn =
      !deco.lawnPatch.empty() && tallGrass::isShown(frame()) && tallGrass::isLawnFilled(tallGrass::getFill());
    if(deco.visible != deco.builtFor || variation != deco.builtVariation || lawn != deco.builtLawn)
    {
        deco.vertices.clear();
        deco.vertexNodes.clear();
        deco.indices.clear();
        for(const auto& it : deco.visible)
        {
            const unsigned tri = it.first;
            const auto corners = terrainSurface::getCorners(r.size.x, r.size.y, tri);
            for(unsigned i = 0; i < 3; i++)
            {
                const unsigned node = corners[i];
                if(deco.vertexStamp[node] != deco.stamp || deco.vertexOffset[node] != it.second)
                {
                    groundDecoration::Vertex v;
                    v.x = r.corner(tri, i).x + it.second.x;
                    v.y = r.corner(tri, i).y + it.second.y;
                    v.r = r.shade(tri, i);
                    v.g = 1.f;
                    v.profile = deco.nodes[node];
                    auto field = deco.variation[node];
                    if(lawn)
                        field[0] = deco.lawnPatch[node];
                    v.b = groundDecoration::applyVariation(v.profile, field, variation);
                    deco.vertexIndex[node] = static_cast<unsigned>(deco.vertices.size());
                    deco.vertexOffset[node] = it.second;
                    deco.vertexStamp[node] = deco.stamp;
                    deco.vertices.push_back(v);
                    deco.vertexNodes.push_back(node);
                }
                deco.indices.push_back(deco.vertexIndex[node]);
            }
        }
        deco.builtFor = deco.visible;
        deco.builtVariation = variation;
        deco.builtLawn = lawn;
        deco.builds++;
    }
    // Left out where the game shows something on the ground
    markDecorationBlocked(deco.vertexNodes);
    for(unsigned k = 0; k < deco.vertices.size(); k++)
        deco.vertices[k].g = deco.blocked[deco.vertexNodes[k]] ? 0.f : 1.f;
    groundDecoration::reportFrame(
      static_cast<unsigned>(deco.visible.size()),
      std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
    groundDecoration::draw(frame(), deco.vertices, deco.indices, period_, textureColorDivisor_, deco.landscape,
                           frame().farZoomKeep(2));
}

void GrassLayer::buildTallGrass(const MapView& desc)
{
    grassData_.reset();
    const DecorationData* decoData = decoration_.getData();
    // (the wasteland: tussocks of dry bunch grass, own switch deco_wasteland_grass, wastelandGrass)
    const bool wasteland = decoData && decoData->landscape == groundDecoration::Landscape::Wasteland;
    if(!decoData || (decoData->landscape != groundDecoration::Landscape::Greenland && !wasteland))
        return;
    const tallGrass::Profile profile = wasteland ? tallGrass::Profile::Wasteland : tallGrass::Profile::Meadow;
    DecorationData& deco = *decoration_.getData();
    const MapView& r = view_;
    const MapPt size = r.size;
    const auto& terrain = r.terrain;
    // Meadow per terrain by the landscape data of the game (greenland, not winter)
    std::vector<float> meadow(r.getNumTerrains(), 0.f);
    for(unsigned i = 0; i < meadow.size(); i++)
    {
        const MapTerrain& td = desc.get(MapIdx<MapTerrain>(i));
        const MapLandscape& ls = desc.get(td.landscape);
        if(td.kind == MapTerrainKind::Land && !isSwampTerrain(desc, MapIdx<MapTerrain>(i)))
            meadow[i] = wasteland ? (ls.s2Id == 1 && !ls.isWinter ? wastelandGrass::getTerrainShare(td.s2Id) : 0.f) :
                                    tallGrass::getMeadowShare(ls.s2Id == 0 && !ls.isWinter, td.s2Id);
    }
    // The patch field per node: the large scale variation, with deco_grass_fill the fine field filling its large gaps
    const unsigned fill = tallGrass::getFill();
    std::vector<float> patch(deco.nodes.size());
    for(unsigned i = 0; i < patch.size(); i++)
    {
        const float fine =
          fill > 0 || wasteland ? groundDecoration::getFineVariation(i % size.x, i / size.x, size.x, size.y) : 0.f;
        patch[i] = wasteland ? wastelandGrass::getPatch(deco.variation[i][0], fine) :
                               tallGrass::getPatch(deco.variation[i][0], fine, fill);
    }
    // The wasteland: bare at the lava and the mud (steps over the nodes from them), more in hollows (the mean altitude
    // of the neighbours above the node, the altitude from the position of the node as in buildMountain)
    std::vector<uint8_t> steps;
    std::vector<float> hollow;
    if(wasteland)
    {
        std::vector<bool> bare(deco.nodes.size(), false);
        std::vector<float> altitude(deco.nodes.size());
        GRAPHICS_MOD_FOREACH_NODE(size)
        {
            const unsigned i = r.vertexIdx(pt);
            altitude[i] = (static_cast<float>(MapView::nodePos(pt).y) - r.vertexPos(i).y) / MapView::HEIGHT_FACTOR;
            const MapPt w = r.neighbour(pt, MapDir::West), nw = r.neighbour(pt, MapDir::NorthWest),
                        ne = r.neighbour(pt, MapDir::NorthEast);
            const std::array<MapIdx<MapTerrain>, 6> around = {{terrain[i][0], terrain[i][1], terrain[r.vertexIdx(w)][1],
                                                               terrain[r.vertexIdx(nw)][0], terrain[r.vertexIdx(nw)][1],
                                                               terrain[r.vertexIdx(ne)][0]}};
            bare[i] = std::any_of(around.begin(), around.end(), [&](MapIdx<MapTerrain> t) {
                const MapTerrainKind kind = desc.get(t).kind;
                return kind == MapTerrainKind::Lava || kind == MapTerrainKind::Water;
            });
        }
        steps = wastelandGrass::makeSteps(size.x, size.y, bare, wastelandGrass::REACH);
        hollow.resize(deco.nodes.size());
        GRAPHICS_MOD_FOREACH_NODE(size)
        {
            float sum = 0.f;
            for(const MapDir dir : MAP_DIRS)
                sum += altitude[r.vertexIdx(r.neighbour(pt, dir))];
            hollow[r.vertexIdx(pt)] = sum / 6.f - altitude[r.vertexIdx(pt)];
        }
    }
    // Per node from the ground decoration (its grass with the patches, the flowers, 0 at water, lava, swamp and ice)
    std::vector<tallGrass::NodeGrass> nodes(deco.nodes.size());
    auto data = std::make_unique<TallGrassData>();
    data->nodeAmount.resize(nodes.size());
    for(unsigned i = 0; i < nodes.size(); i++)
    {
        nodes[i] = wasteland ?
                     wastelandGrass::getNodeGrass(deco.nodes[i][0], deco.variation[i], patch[i], steps[i], hollow[i]) :
                     tallGrass::getNodeGrass(deco.nodes[i][0], deco.nodes[i][6], deco.variation[i], patch[i]);
        data->nodeAmount[i] = tallGrass::getNodeAmount(nodes[i], profile);
    }
    // The short lawn of the decoration follows the patch field at the corners of the meadows (where the tall grass
    // grows), elsewhere it keeps the large scale variation
    deco.lawnPatch.clear();
    deco.builtFor.clear();
    if(fill > 0 && !wasteland)
    {
        deco.lawnPatch.resize(patch.size());
        for(unsigned i = 0; i < patch.size(); i++)
            deco.lawnPatch[i] = deco.variation[i][0];
    }
    data->firstClump.resize(terrain.size() * 2 + 1);
    for(unsigned t = 0; t < terrain.size() * 2; t++)
    {
        data->firstClump[t] = static_cast<unsigned>(data->clumps.size());
        if(meadow[terrain[t / 2][t % 2].value] <= 0.f)
            continue;
        const auto corners = terrainSurface::getCorners(size.x, size.y, t);
        tallGrass::addClumps(data->clumps, t, {{nodes[corners[0]], nodes[corners[1]], nodes[corners[2]]}}, profile);
        if(!deco.lawnPatch.empty())
        {
            for(const unsigned c : corners)
                deco.lawnPatch[c] = patch[c];
        }
    }
    data->firstClump.back() = static_cast<unsigned>(data->clumps.size());
    data->terrainClumps.assign(r.getNumTerrains(), 0);
    for(unsigned t = 0; t < terrain.size() * 2; t++)
        data->terrainClumps[terrain[t / 2][t % 2].value] += data->firstClump[t + 1] - data->firstClump[t];
    std::array<unsigned, tallGrass::MAX_STAGE + 1> counts{};
    for(unsigned stage = 1; stage <= tallGrass::MAX_STAGE; stage++)
        counts[stage] = static_cast<unsigned>(
          std::count_if(data->clumps.begin(), data->clumps.end(),
                        [f = tallGrass::getStageFactor(stage)](const auto& c) { return c.presence < f; }));
    tallGrass::reportMap(counts);
    if(data->clumps.empty())
        return;
    data->profile = profile;
    data->order = std::make_unique<clumpOrder::ClumpOrder>(size.x, static_cast<unsigned>(terrain.size() * 2));
    data->scales = std::make_unique<clumpScales::ClumpScales>(static_cast<unsigned>(data->clumps.size()), profile);
    if(wasteland)
        data->nodePatch = std::move(patch);
    grassData_ = std::move(data);
}

std::array<float, 9> GrassLayer::getGroundTone() const
{
    // (the mean of the deviations from the identity: exactly the identity where no ground has a tone)
    std::array<float, 9> tone = colorMatrix::IDENTITY;
    if(!ground_)
        return tone;
    std::array<double, 9> sum{};
    double total = 0.;
    for(unsigned t = 0; t < grass_->terrainClumps.size(); t++)
    {
        const unsigned n = grass_->terrainClumps[t];
        if(n == 0)
            continue;
        const std::array<float, 9> ground = ground_->getTone(t);
        total += n;
        for(unsigned i = 0; i < ground.size(); i++)
            sum[i] += n * (static_cast<double>(ground[i]) - colorMatrix::IDENTITY[i]);
    }
    if(total > 0.)
    {
        for(unsigned i = 0; i < tone.size(); i++)
            tone[i] = colorMatrix::IDENTITY[i] + static_cast<float>(sum[i] / total);
    }
    return tone;
}

void GrassLayer::drawTallGrass()
{
    const frameProfile::Scope profile(frameProfile::Plants);
    const MapView& r = view_;
    TallGrassData& g = *grass_;
    const DecorationData& deco = *decoration_.getShown();
    const auto start = std::chrono::steady_clock::now();
    const unsigned stage = tallGrass::getStage(g.profile);
    const float factor = tallGrass::getStageFactor(stage);
    // Screen pixels per world pixel (zoom and GUI scale): the level of detail (the same clumps at every zoom, far out
    // they fade into the tint of their patches)
    std::array<GLfloat, 16> projection{}, modelview{};
    std::array<GLint, 4> viewport{};
    glGetFloatv(GL_PROJECTION_MATRIX, projection.data());
    glGetFloatv(GL_MODELVIEW_MATRIX, modelview.data());
    glGetIntegerv(GL_VIEWPORT, viewport.data());
    const float scale = std::abs(projection[0] * modelview[0]) * static_cast<float>(viewport[2]) / 2.f;
    // (far zoom simplification: the clumps fade out from the first level, the tint with the decoration from the second)
    const float clumpFade = tallGrass::getClumpFade(scale) * frame().farZoomKeep(1);
    const float tintShare = tallGrass::getTintShare(scale) * frame().farZoomKeep(2);
    // Left out where the game shows something on the ground: the decoration asked the game about the nodes of all its
    // visible triangles in this frame (those of the tall grass are among them); unknown counts as taken
    // (with deco_grass_free the boundary stones do not leave it out, and the opacity by the free share starts earlier)
    const unsigned freeLevel = tallGrass::getFree();
    const bool stonesFree = !tallGrass::isLeftOutAtStones(freeLevel);
    const float freeShift = tallGrass::getFreeShift(freeLevel);
    const auto isFree = [&deco, stonesFree](unsigned node) {
        return deco.blockedKnown[node] && (!deco.blocked[node] || (stonesFree && deco.onlyStone[node]));
    };
    // The tint of the patches with the vertices of the decoration (no work per frame on the CPU, far out the clumps are
    // too many): the coverage per node, gathered per vertex when the decoration builds its vertices anew
    if(stage != g.coverStage || g.nodeCover.empty())
    {
        g.nodeCover.resize(g.nodeAmount.size());
        for(unsigned n = 0; n < g.nodeAmount.size(); n++)
            g.nodeCover[n] = tallGrass::getCoverage(
              g.nodeAmount[n], g.nodePatch.empty() ? factor : wastelandGrass::getStageShare(g.nodePatch[n], factor),
              g.profile);
        g.coverStage = stage;
        g.tintCover.clear();
    }
    if(deco.builds != g.tintBuilds || stage != g.tintStage || g.tintCover.size() != deco.vertexNodes.size())
    {
        g.tintCover.resize(deco.vertexNodes.size());
        for(unsigned k = 0; k < deco.vertexNodes.size(); k++)
            g.tintCover[k] = g.nodeCover[deco.vertexNodes[k]];
        g.tintBuilds = deco.builds;
        g.tintStage = stage;
    }
    // The clumps of the visible triangles that grow at this stage, back to front (by the height of the root on the
    // screen), kept while the same triangles are visible and over the frames for those that stay visible
    // (clumpOrder); none far out (level of detail)
    g.vertices.clear();
    if(clumpFade > 0.f)
    {
        if(g.visible != g.builtFor || stage != g.builtStage)
        {
            if(stage != g.builtStage)
                g.order->clear();
            g.order->update(g.visible, [&](unsigned tri, const MapPos& offset, clumpOrder::Clumps& out) {
                for(unsigned c = g.firstClump[tri]; c < g.firstClump[tri + 1]; c++)
                {
                    const tallGrass::Clump& clump = g.clumps[c];
                    if(clump.presence >= factor)
                        continue;
                    const float b2 = 1.f - clump.b0 - clump.b1;
                    const float y = clump.b0 * r.corner(tri, 0).y + clump.b1 * r.corner(tri, 1).y
                                    + b2 * r.corner(tri, 2).y + static_cast<float>(offset.y);
                    out.emplace_back(y, c);
                }
            });
            g.builtFor = g.visible;
            g.builtStage = stage;
        }
        // The wind in the rhythm of the trees (noTree::Draw: getGlobalAnimation(8, 7 - x % 2, 3 + y % 3, ...)): the
        // share of the cycle of each of the six rhythms in this frame, from the same clock, and the bend of each rhythm
        std::array<float, 6> phases{};
        const bool wind = groundDecoration::getWind();
        tallGrass::Bends bends{};
        const bool keep = devConfig::get().clumpCache != devConfig::Mode::Off;
        if(wind)
        {
            constexpr unsigned STEPS = 10000;
            for(unsigned i = 0; i < 2; i++)
                for(unsigned j = 0; j < 3; j++)
                    phases[i * 3 + j] =
                      static_cast<float>(game_.getGlobalAnimation(STEPS, static_cast<unsigned char>(7 - i),
                                                                  static_cast<unsigned char>(3 + j), 0))
                      / static_cast<float>(STEPS);
            if(keep)
                bends = tallGrass::getBends(phases);
        }
        for(const auto& it : g.order->getOrder())
        {
            const tallGrass::Clump& clump = g.clumps[it.first];
            const unsigned tri = clump.triangle;
            const auto corners = terrainSurface::getCorners(r.size.x, r.size.y, tri);
            const std::array<float, 3> b = {{clump.b0, clump.b1, 1.f - clump.b0 - clump.b1}};
            float x = static_cast<float>(it.second.x), y = static_cast<float>(it.second.y), shade = 0.f, free = 0.f;
            for(unsigned i = 0; i < 3; i++)
            {
                x += b[i] * r.corner(tri, i).x;
                y += b[i] * r.corner(tri, i).y;
                shade += b[i] * r.shade(tri, i);
                free += isFree(corners[i]) ? b[i] : 0.f;
            }
            const float opacity = clumpFade * tallGrass::getFreeFade(free + freeShift);
            if(opacity <= 0.f)
                continue;
            // (objects on the corners: none on their foot, shorter in front of them, so none seems to stand on it;
            //  fitted again only where the objects or the heights changed)
            tallGrass::CornerObstacles at{};
            for(unsigned i = 0; i < 3; i++)
            {
                at.obstacles[i] = deco.obstacles[corners[i]];
                if(at.obstacles[i] != tallGrass::Obstacle::None)
                {
                    at.dx[i] = x - static_cast<float>(it.second.x) - r.corner(tri, i).x;
                    at.dy[i] = y - static_cast<float>(it.second.y) - r.corner(tri, i).y;
                }
            }
            tallGrass::Clump grown = clump;
            grown.scale = g.scales->get(it.first, clump, at);
            if(grown.scale <= 0.f)
                continue;
            const unsigned node = corners[clump.corner];
            const float sway = wind ?
                                 (keep ? tallGrass::getSway(bends, node % r.size.x, node / r.size.x, clump.sway) :
                                         tallGrass::getSway(phases, node % r.size.x, node / r.size.x, clump.sway)) :
                                 0.f;
            tallGrass::appendQuad(g.vertices, grown, x, y, sway, shade, opacity);
        }
    }
    tallGrass::reportFrame(static_cast<unsigned>(g.vertices.size() / 4),
                           std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(),
                           scale);
    const std::array<float, 9> tone = getGroundTone();
    // (the vertices of the decoration: position, shading in red, 1 in green where the game shows nothing)
    if(!deco.vertices.empty())
    {
        const groundDecoration::Vertex& v0 = deco.vertices.front();
        if(freeLevel == 0)
            tallGrass::drawTint(frame(), &v0.x, &v0.r, sizeof(groundDecoration::Vertex), g.tintCover, deco.indices,
                                tintShare, textureColorDivisor_, tone, g.profile);
        else
        {
            // (the free share of the tall grass per vertex, as the decoration sets its own: 1 where nothing is shown)
            g.tintVertices.resize(deco.vertices.size());
            for(unsigned k = 0; k < deco.vertices.size(); k++)
            {
                const groundDecoration::Vertex& v = deco.vertices[k];
                const unsigned node = deco.vertexNodes[k];
                const bool free = !deco.blocked[node] || (stonesFree && deco.onlyStone[node]);
                g.tintVertices[k] = {{v.x, v.y, v.r, (free ? 1.f : 0.f) + freeShift, v.b}};
            }
            const float* t0 = g.tintVertices.front().data();
            tallGrass::drawTint(frame(), t0, t0 + 2, sizeof(std::array<float, 5>), g.tintCover, deco.indices, tintShare,
                                textureColorDivisor_, tone, g.profile);
        }
    }
    tallGrass::draw(frame(), g.vertices, textureColorDivisor_, tone, g.profile);
}
} // namespace graphicsMod
