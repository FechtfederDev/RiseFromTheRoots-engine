// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/terrain/GroundSurface.h"
#include "graphicsMod/LavaSurface.h"
#include "graphicsMod/TerrainLavaGround.h"
#include "graphicsMod/TerrainSnow.h"
#include "graphicsMod/core/TriangleBorder.h"
#include "graphicsMod/lavaglow/LavaGlow.h"
#include "graphicsMod/terrain/MapGame.h"
#include "graphicsMod/terrain/MapView.h"
#include "graphicsMod/terrain/MountainLook.h"
#include "graphicsMod/terrain/TerrainKinds.h"
#include <algorithm>

// The ground of the terrain surface shader built per map, step by step: the look per terrain, the beaches, the families
// of terrains alike and their order, the soft transitions, the coast and the edges the transitions replace.

namespace graphicsMod::groundSurface {

using terrainKinds::isFloeTerrain;
using terrainKinds::isIceTerrain;
using terrainKinds::isRockTerrain;
using terrainKinds::isSwampTerrain;
using terrainKinds::isWalkOnly;
using terrainSurface::SoftLayer;

namespace {
    /// Nodes from water within which ground only walked on is a beach that blends softly with the land next to it
    constexpr unsigned BEACH_NODES = 2;
    /// Nodes from water within which the border of the beach to the land behind it counts (beachBorder)
    constexpr unsigned BEACH_BORDER_NODES = 4;

    constexpr uint8_t orderOf(SoftLayer layer) { return static_cast<uint8_t>(layer); }

    /// The terrains of the 6 triangles around a node: its own two, 1 of W, 0 and 1 of NW, 0 of NE
    std::array<MapIdx<MapTerrain>, 6> getTerrainsAround(const MapView& map, MapPt pt)
    {
        const auto& terrain = map.terrain;
        const MapPt w = map.neighbour(pt, MapDir::West), nw = map.neighbour(pt, MapDir::NorthWest),
                    ne = map.neighbour(pt, MapDir::NorthEast);
        return {{terrain[map.vertexIdx(pt)][0], terrain[map.vertexIdx(pt)][1], terrain[map.vertexIdx(w)][1],
                 terrain[map.vertexIdx(nw)][0], terrain[map.vertexIdx(nw)][1], terrain[map.vertexIdx(ne)][0]}};
    }

    /// Which terrains blend softly and in which layer of the transitions (SoftLayer), per terrain
    struct Softness
    {
        std::vector<bool> soft;
        std::vector<uint8_t> layerOrder;
    };

    /// The look of each terrain (material, fine detail, cobble ground, meadow, extent of its texture, snow and rock)
    /// and whether it blends softly
    Softness setLooks(GroundSurface& s, const MapView& map, const MapGame& game, bool snowLook, bool desertEdge)
    {
        const unsigned numTerrains = map.getNumTerrains();
        // Land, mountains and snow get the terrain surface shader; water, lava and other animated terrain keep their
        // texture (the water has its own shader) and their edges
        s.materials.resize(numTerrains);
        s.details.resize(numTerrains, terrainDetail::Kind::None);
        s.lavaGround.assign(numTerrains, false);
        s.meadow.resize(numTerrains);
        s.textureExtents.resize(numTerrains, {{0.f, 0.f}});
        s.mountainLooks.resize(numTerrains);
        s.walkOnly.assign(numTerrains, false);
        Softness softness;
        softness.soft.assign(numTerrains, false);
        // (layers: the snow and the ground only walked on above the other land, the ice above all of them)
        softness.layerOrder.assign(numTerrains, orderOf(SoftLayer::Land));
        for(const auto t : map.terrainIndices())
        {
            if(map.get(t).numFrames != 1u)
                continue;
            switch(map.get(t).kind)
            {
                case MapTerrainKind::Land:
                    if(isIceTerrain(map, t))
                        s.materials[t.value] = terrainSurface::Material::Ice;
                    else if(isWalkOnly(map.get(t)))
                        s.materials[t.value] = terrainSurface::Material::Sand;
                    else
                        s.materials[t.value] = terrainSurface::Material::Land;
                    break;
                case MapTerrainKind::Mountain: s.materials[t.value] = terrainSurface::Material::Mountain; break;
                case MapTerrainKind::Snow: s.materials[t.value] = terrainSurface::Material::Snow; break;
                case MapTerrainKind::Water:
                case MapTerrainKind::Lava: break;
            }
            // Only ground that can be built on or mined blends softly: the borders of desert, ice, swamp etc.
            // (walkable at most) show where the player can build, so they keep their edges. With terrain_desert_edge
            // the ground only walked on (desert, the walkable wasteland, ice) blends softly too, with a narrower border
            // on top of the others (the game shows where to build with the space key)
            const MapTerrain& td = map.get(t);
            // Fine detail of the ground by the landscape data of the game (not by the color); none on ice
            if(s.materials[t.value] && s.materials[t.value] != terrainSurface::Material::Ice)
            {
                const MapLandscape& ls = map.get(td.landscape);
                s.details[t.value] = terrainDetail::getKind(ls.s2Id, ls.isWinter, td.s2Id);
                s.lavaGround[t.value] = terrainLavaGround::isGroundTerrain(ls.isWinter, ls.s2Id, td.s2Id);
                // Mountain meadow: the colors and shares of the materials of its texture
                if(terrainMountainMeadow::isMeadowTerrain(ls.isWinter, ls.s2Id, td.s2Id))
                    s.meadow[t.value] = terrainMountainMeadow::readPalette(game.getTexture(t));
                // Rock (not the mountain meadow): its share around the nodes damps the field at its border
                if(s.materials[t.value] == terrainSurface::Material::Mountain && isRockTerrain(td.s2Id))
                    s.mountainLooks[t.value].rock = true;
                // Snow: the mean color of its texture
                if(snowLook && s.materials[t.value] == terrainSurface::Material::Snow)
                {
                    if(const auto mean = lavaSurface::getTextureMeanColor(game.getTexture(t)))
                        s.mountainLooks[t.value].meanColor = *mean;
                    s.hasSnow = true;
                    softness.layerOrder[t.value] = orderOf(SoftLayer::AboveLand);
                }
                for(const auto* coords : {&map.get(t).rsuCoords, &map.get(t).usdCoords})
                {
                    for(const auto& c : *coords)
                    {
                        s.textureExtents[t.value][0] = std::max(s.textureExtents[t.value][0], c.x);
                        s.textureExtents[t.value][1] = std::max(s.textureExtents[t.value][1], c.y);
                    }
                }
            }
            softness.soft[t.value] = s.materials[t.value].has_value()
                                     && (td.is(MapTerrainFlag::Buildable) || td.is(MapTerrainFlag::Mineable)
                                         || (snowLook && s.materials[t.value] == terrainSurface::Material::Snow));
            if(desertEdge && s.materials[t.value] && isWalkOnly(td))
            {
                softness.soft[t.value] = true;
                s.walkOnly[t.value] = true;
                softness.layerOrder[t.value] =
                  isIceTerrain(map, t) ? orderOf(SoftLayer::Ice) : orderOf(SoftLayer::AboveLand);
            }
        }
        return softness;
    }

    /// Terrain id per triangle (2 per node) as the transitions read it
    std::vector<uint16_t> getTriangleIds(const MapView& map)
    {
        const auto& terrain = map.terrain;
        std::vector<uint16_t> ids(terrain.size() * 2);
        for(unsigned i = 0; i < terrain.size(); i++)
        {
            for(unsigned j = 0; j < 2; j++)
                ids[i * 2 + j] = static_cast<uint16_t>(terrain[i][j].value);
        }
        return ids;
    }

    /// Distance of each node to the nearest node touching water, in nodes up to BEACH_BORDER_NODES (more: further)
    std::vector<unsigned> getWaterDistances(const MapView& map)
    {
        const MapPt size = map.size;
        std::vector<unsigned> nodeDist(size.x * size.y, BEACH_BORDER_NODES + 1);
        std::vector<MapPt> front;
        GRAPHICS_MOD_FOREACH_NODE(size)
        {
            const std::array<MapIdx<MapTerrain>, 6> around = getTerrainsAround(map, pt);
            if(std::any_of(around.begin(), around.end(),
                           [&](MapIdx<MapTerrain> t) { return map.get(t).kind == MapTerrainKind::Water; }))
            {
                nodeDist[map.vertexIdx(pt)] = 0;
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
                    const MapPt nb = map.neighbour(pt, dir);
                    if(nodeDist[map.vertexIdx(nb)] > d)
                    {
                        nodeDist[map.vertexIdx(nb)] = d;
                        next.push_back(nb);
                    }
                }
            }
            front = std::move(next);
        }
        return nodeDist;
    }

    /// Per triangle: a beach. Ground that can only be walked on (desert) close to water blends softly with the land
    /// next to it. Further inland its border keeps the edges, it shows where the player can build (desert). Ice close
    /// to water blends softly with the water.
    std::vector<bool> getBeach(const GroundSurface& s, const MapView& map, const std::vector<unsigned>& nodeDist)
    {
        const auto& terrain = map.terrain;
        std::vector<bool> beach(terrain.size() * 2, false);
        GRAPHICS_MOD_FOREACH_NODE(map.size)
        {
            const unsigned pos = map.vertexIdx(pt);
            const MapPt sw = map.neighbour(pt, MapDir::SouthWest), se = map.neighbour(pt, MapDir::SouthEast),
                        e = map.neighbour(pt, MapDir::East);
            for(unsigned j = 0; j < 2; j++)
            {
                const MapTerrain& td = map.get(terrain[pos][j]);
                // (ice of the winter next to water: soft towards the water, the edge of the water meanders onto it; its
                // border to the land stays sharp and keeps its edge textures, see getCoastLayers)
                const bool ice = isIceTerrain(map, terrain[pos][j]);
                const bool beachGround = ice
                                         || (s.materials[terrain[pos][j].value] && td.kind == MapTerrainKind::Land
                                             && td.is(MapTerrainFlag::Walkable) && !td.is(MapTerrainFlag::Buildable)
                                             && !td.is(MapTerrainFlag::Mineable));
                if(!beachGround)
                    continue;
                const unsigned d =
                  std::min({nodeDist[pos], nodeDist[map.vertexIdx(se)], nodeDist[map.vertexIdx(j == 0 ? sw : e)]});
                beach[pos * 2 + j] = d <= BEACH_NODES;
            }
        }
        return beach;
    }

    /// Families: terrains that look alike (the same edges in the original) and can be used alike (built on, mined,
    /// only walked on) share linearly, so several meadows around a node do not lose against one other terrain
    std::vector<uint16_t> getFamilies(const GroundSurface& s, const MapView& map)
    {
        std::vector<uint16_t> family(map.getNumTerrains());
        for(const auto t : map.terrainIndices())
        {
            family[t.value] = static_cast<uint16_t>(t.value);
            const MapTerrain& td = map.get(t);
            if(!s.materials[t.value] || !td.edgeType)
                continue;
            const int use = td.is(MapTerrainFlag::Buildable) ? 0 : (td.is(MapTerrainFlag::Mineable) ? 1 : 2);
            for(const auto u : map.terrainIndices())
            {
                if(u.value >= t.value)
                    break;
                const MapTerrain& ud = map.get(u);
                const int useU = ud.is(MapTerrainFlag::Buildable) ? 0 : (ud.is(MapTerrainFlag::Mineable) ? 1 : 2);
                if(s.materials[u.value] && ud.edgeType == td.edgeType && useU == use
                   && isIceTerrain(map, u) == isIceTerrain(map, t))
                {
                    family[t.value] = family[u.value];
                    break;
                }
            }
        }
        return family;
    }

    /// The overlays are drawn by layer (the snow on top of the other terrains), by family, then by id, as Transitions
    /// orders the layers
    std::vector<uint16_t> getDrawOrder(const MapView& map, const std::vector<uint8_t>& layerOrder,
                                       const std::vector<uint16_t>& family)
    {
        std::vector<uint16_t> drawOrder;
        for(const auto t : map.terrainIndices())
            drawOrder.push_back(static_cast<uint16_t>(t.value));
        std::sort(drawOrder.begin(), drawOrder.end(), [&](uint16_t a, uint16_t b) {
            if(layerOrder[a] != layerOrder[b])
                return layerOrder[a] < layerOrder[b];
            return family[a] != family[b] ? family[a] < family[b] : a < b;
        });
        return drawOrder;
    }

    /// The terrains of the transitions of the coast: the water (all water terrains as one, not the ice floes) is a soft
    /// terrain drawn on top, so the edge of the water meanders like the other transitions
    /// (waterSurface::ShoreEdgeVertex)
    struct CoastLayers
    {
        std::vector<uint16_t> ids;
        std::vector<bool> soft;
        /// Layers: land, then ice with a sharp border on top of it, then the water
        std::vector<uint8_t> order;
        /// Groups: ice and land do not blend into each other's triangles, their border stays on the triangle edges
        /// with its edge textures; both blend with the water
        std::vector<uint8_t> group;
    };

    CoastLayers getCoastLayers(const MapView& map, const std::vector<uint16_t>& ids, const Softness& softness,
                               std::optional<uint16_t> coastWater, bool desertEdge)
    {
        CoastLayers coast{ids, softness.soft, softness.layerOrder, std::vector<uint8_t>(softness.soft.size(), 1)};
        for(const auto t : map.terrainIndices())
        {
            if(isIceTerrain(map, t))
            {
                coast.order[t.value] = orderOf(SoftLayer::Ice);
                // (with the soft border of the ground only walked on, ice and land blend like the other ground)
                coast.group[t.value] = desertEdge ? 1 : 2;
            } else if(map.get(t).kind == MapTerrainKind::Water)
                coast.group[t.value] = 0;
        }
        if(!coastWater)
            return coast;
        coast.soft[*coastWater] = true;
        coast.order[*coastWater] = orderOf(SoftLayer::Water);
        coast.group[*coastWater] = 0;
        for(unsigned i = 0; i < ids.size(); i++)
        {
            const MapIdx<MapTerrain> t(ids[i]);
            if(map.get(t).kind == MapTerrainKind::Water && !isFloeTerrain(map, t))
                coast.ids[i] = *coastWater;
        }
        return coast;
    }

    /// The water terrain of the layer of the coast: the first animated water
    std::optional<uint16_t> findCoastWater(const MapView& map)
    {
        for(const auto t : map.terrainIndices())
        {
            if(map.get(t).kind == MapTerrainKind::Water && map.get(t).numFrames > 1u)
                return static_cast<uint16_t>(t.value);
        }
        return std::nullopt;
    }

    /// Kind of shore per node (the water meets sand, other land and ice differently, waterSurface::CoastProfile):
    /// sandy is land with the edges of a beach (ground only walked on, e.g. desert, savannah, steppe)
    void setShoreShares(GroundSurface& s, const MapView& map, const std::vector<bool>& sandy)
    {
        const MapPt size = map.size;
        // (per set: the swamp is land, or water)
        for(unsigned cs = 0; cs < 2; cs++)
        {
            s.iceShare[cs].assign(size.x * size.y, 0.f);
            s.sandShare[cs].assign(size.x * size.y, 0.f);
            GRAPHICS_MOD_FOREACH_NODE(size)
            {
                unsigned ice = 0, sand = 0, land = 0;
                for(const MapIdx<MapTerrain> t : getTerrainsAround(map, pt))
                {
                    if(map.get(t).kind == MapTerrainKind::Water || (cs == 1 && isSwampTerrain(map, t)))
                        continue;
                    land++;
                    ice += isIceTerrain(map, t) ? 1u : 0u;
                    sand += sandy[t.value] ? 1u : 0u;
                }
                s.iceShare[cs][map.vertexIdx(pt)] = land ? float(ice) / float(land) : 0.f;
                s.sandShare[cs][map.vertexIdx(pt)] = land ? float(sand) / float(land) : 0.f;
            }
        }
    }

    /// Border of the beach and the land behind it: nodes up to BEACH_BORDER_NODES from water with sandy ground (or
    /// beach) and another family of land around, and their neighbours
    std::vector<float> getBeachBorder(const MapView& map, const std::vector<unsigned>& nodeDist,
                                      const std::vector<bool>& beach, const std::vector<bool>& sandy,
                                      const std::vector<uint16_t>& family)
    {
        const MapPt size = map.size;
        const auto& terrain = map.terrain;
        std::vector<bool> border(size.x * size.y, false);
        GRAPHICS_MOD_FOREACH_NODE(size)
        {
            if(nodeDist[map.vertexIdx(pt)] > BEACH_BORDER_NODES)
                continue;
            const MapPt w = map.neighbour(pt, MapDir::West), nw = map.neighbour(pt, MapDir::NorthWest),
                        ne = map.neighbour(pt, MapDir::NorthEast);
            bool onBeach = false;
            int firstFamily = -1;
            bool twoFamilies = false;
            for(const unsigned t : {map.vertexIdx(pt) * 2, map.vertexIdx(pt) * 2 + 1, map.vertexIdx(w) * 2 + 1,
                                    map.vertexIdx(nw) * 2, map.vertexIdx(nw) * 2 + 1, map.vertexIdx(ne) * 2})
            {
                const MapIdx<MapTerrain> tt = terrain[t / 2][t % 2];
                if(map.get(tt).kind != MapTerrainKind::Land || isIceTerrain(map, tt))
                    continue;
                onBeach = onBeach || beach[t] || sandy[tt.value];
                const int fam = family[tt.value];
                if(firstFamily < 0)
                    firstFamily = fam;
                else if(fam != firstFamily)
                    twoFamilies = true;
            }
            border[map.vertexIdx(pt)] = onBeach && twoFamilies;
        }
        std::vector<float> beachBorder(size.x * size.y, 0.f);
        GRAPHICS_MOD_FOREACH_NODE(size)
        {
            bool nearBorder = border[map.vertexIdx(pt)];
            for(const MapDir dir : MAP_DIRS)
                nearBorder = nearBorder || border[map.vertexIdx(map.neighbour(pt, dir))];
            beachBorder[map.vertexIdx(pt)] = nearBorder ? 1.f : 0.f;
        }
        return beachBorder;
    }

    /// The triangles of the water layer of the coast and the edges of water per node, per set (coastIds, swampIds: the
    /// terrain per triangle without and with the swamp as water, empty: the set is not built)
    void setCoastWaterTriangles(GroundSurface& s, const MapView& map, const std::vector<uint16_t>& coastIds,
                                const std::vector<uint16_t>& swampIds)
    {
        const MapPt size = map.size;
        for(unsigned cs = 0; cs < 2; cs++)
        {
            const std::vector<uint16_t>& ids = cs == 0 ? coastIds : swampIds;
            if(ids.empty())
                continue;
            s.coastWaterTriangle[cs].resize(ids.size());
            for(unsigned i = 0; i < ids.size(); i++)
                s.coastWaterTriangle[cs][i] = ids[i] == *s.coastWater;
            s.shoreRays[cs].assign(size.x * size.y, 0);
            GRAPHICS_MOD_FOREACH_NODE(size)
            {
                s.shoreRays[cs][map.vertexIdx(pt)] =
                  static_cast<uint8_t>(triangleBorder::getRays(size.x, size.y, s.coastWaterTriangle[cs], pt.x, pt.y));
            }
        }
    }

    /// The edge triangles replaced by the soft transitions of each set (ids, swampIds: the terrain per triangle without
    /// and with the swamp as water, empty: without)
    void setSoftEdges(GroundSurface& s, const MapView& map, const std::vector<uint16_t>& ids,
                      const std::vector<uint16_t>& swampIds, bool desertEdge)
    {
        const auto& terrain = map.terrain;
        s.firstEdge = map.size.x * map.size.y * 2;
        for(auto& edges : s.softEdges)
            edges.assign(map.numTriangles - s.firstEdge, false);
        s.swampWaterEdges.assign(map.numTriangles - s.firstEdge, false);
        const auto markEdges = [&](const std::array<MapIdx<MapEdgeType>, 2>& types,
                                   const std::array<unsigned, 2>& offsets, unsigned a, unsigned b) {
            for(unsigned j = 0; j < 2; j++)
            {
                if(!types[j])
                    continue;
                for(unsigned k = 0; k < s.transitions.size(); k++)
                {
                    if(s.transitions[k].isSoftEdge(a, b))
                        s.softEdges[k][offsets[j] - s.firstEdge] = true;
                }
                // (with the swamp as water: no edges between swamp and water, they are one surface)
                if(!swampIds.empty() && swampIds[a] == *s.coastWater && swampIds[b] == *s.coastWater
                   && swampIds[a] == swampIds[b] && (ids[a] != swampIds[a] || ids[b] != swampIds[b])
                   && (isSwampTerrain(map, terrain[a / 2][a % 2]) || isSwampTerrain(map, terrain[b / 2][b % 2])))
                {
                    s.softEdges[2][offsets[j] - s.firstEdge] = true;
                    s.swampWaterEdges[offsets[j] - s.firstEdge] = true;
                }
                // (ice keeps its edges towards the land: that border shows where the land ends)
                const bool iceA = isIceTerrain(map, terrain[a / 2][a % 2]),
                           iceB = isIceTerrain(map, terrain[b / 2][b % 2]);
                const bool waterA = map.get(terrain[a / 2][a % 2]).kind == MapTerrainKind::Water,
                           waterB = map.get(terrain[b / 2][b % 2]).kind == MapTerrainKind::Water;
                if(iceA != iceB && !waterA && !waterB && !desertEdge)
                {
                    s.softEdges[1][offsets[j] - s.firstEdge] = false;
                    s.softEdges[2][offsets[j] - s.firstEdge] = false;
                }
            }
        };
        GRAPHICS_MOD_FOREACH_NODE(map.size)
        {
            const unsigned pos = map.vertexIdx(pt);
            const MapEdges& b = map.borders[pos];
            const unsigned t1 = pos * 2, t2 = pos * 2 + 1;
            const unsigned t3 = map.vertexIdx(map.neighbour(pt, MapDir::East)) * 2;
            const unsigned t4 = map.vertexIdx(map.neighbour(pt, MapDir::SouthWest)) * 2 + 1;
            markEdges(b.left_right, b.left_right_offset, t1, t2);
            markEdges(b.right_left, b.right_left_offset, t2, t3);
            markEdges(b.top_down, b.top_down_offset, t1, t4);
        }
    }
} // namespace

GroundSurface build(const MapView& map, const MapGame& game, const Shores shores)
{
    const MapPt size = map.size;
    GroundSurface s;
    // Snow look (terrainSnow): the snow blends softly as the top layer, also the snow of the greenland that cannot be
    // built on or mined
    const bool snowLook = terrainSnow::isOn();
    // Soft border of the ground only walked on (the layer above the other land, like the snow)
    const bool desertEdge = terrainSurface::getDesertEdge() > 0;
    const Softness softness = setLooks(s, map, game, snowLook, desertEdge);
    const std::vector<uint16_t> ids = getTriangleIds(map);
    const std::vector<unsigned> nodeDist = getWaterDistances(map);
    const std::vector<bool> beach = getBeach(s, map, nodeDist);
    const std::vector<uint16_t> family = getFamilies(s, map);
    s.drawOrder = getDrawOrder(map, softness.layerOrder, family);
    // Border of the rock to the land around it (mountainLook seam: wider, with tufts)
    if(std::any_of(s.mountainLooks.begin(), s.mountainLooks.end(),
                   [](const terrainMountain::Look& look) { return look.rock; }))
        s.rockBorder = mountainLook::getBorder(map, mountainLook::getRockTriangles(map));
    s.transitions[0].build(size.x, size.y, ids, softness.soft, std::vector<bool>(),
                           (snowLook || desertEdge) ? softness.layerOrder : std::vector<uint8_t>(),
                           std::vector<uint8_t>(), family);
    if(shores.hasWater)
        s.coastWater = findCoastWater(map);
    const CoastLayers coast = getCoastLayers(map, ids, softness, s.coastWater, desertEdge);
    if(s.coastWater)
    {
        const std::vector<bool> sandy = terrainKinds::getSandyTerrains(map);
        setShoreShares(s, map, sandy);
        s.beachBorder = getBeachBorder(map, nodeDist, beach, sandy, family);
    }
    s.transitions[1].build(size.x, size.y, coast.ids, coast.soft, beach, coast.order, coast.group, family);
    // The coast with the swamp as water (the swamp joins the water layer, its edges to the land get soft as those of
    // the water)
    std::vector<uint16_t> swampIds;
    if(s.coastWater && shores.hasSwamp)
    {
        swampIds = coast.ids;
        for(unsigned i = 0; i < ids.size(); i++)
        {
            if(isSwampTerrain(map, MapIdx<MapTerrain>(ids[i])))
                swampIds[i] = *s.coastWater;
        }
        s.transitions[2].build(size.x, size.y, swampIds, coast.soft, beach, coast.order, coast.group, family);
    }
    if(s.coastWater)
        setCoastWaterTriangles(s, map, coast.ids, swampIds);
    setSoftEdges(s, map, ids, swampIds, desertEdge);
    return s;
}

void setLavaFields(const MapView& map, const std::vector<bool>& lavaGround)
{
    // Closeness to the lava per node, from the nodes touching a lava triangle
    const MapPt size = map.size;
    std::vector<bool> lavaNode(static_cast<size_t>(size.x) * size.y, false);
    bool anyLava = false;
    GRAPHICS_MOD_FOREACH_NODE(size)
    {
        const std::array<MapIdx<MapTerrain>, 6> around = getTerrainsAround(map, pt);
        const bool lava = std::any_of(around.begin(), around.end(),
                                      [&](MapIdx<MapTerrain> t) { return map.get(t).kind == MapTerrainKind::Lava; });
        lavaNode[map.vertexIdx(pt)] = lava;
        anyLava = anyLava || lava;
    }
    // Glow of the lava (lavaGlow): the same distance over a longer reach, also without the cobble ground
    if(anyLava)
        lavaGlow::setField(size.x, size.y,
                           terrainLavaGround::makeNearField(size.x, size.y, lavaNode, lavaGlow::MAX_REACH_NODES));
    else
        lavaGlow::setField(0, 0, {});
    // Cobble ground at the lava (terrainLavaGround): only if the map has this ground and lava
    const bool anyGround = std::find(lavaGround.begin(), lavaGround.end(), true) != lavaGround.end();
    if(anyLava && anyGround)
        terrainLavaGround::setNearField(size.x, size.y, terrainLavaGround::makeNearField(size.x, size.y, lavaNode));
    else
        terrainLavaGround::setNearField(0, 0, {});
}

} // namespace graphicsMod::groundSurface
