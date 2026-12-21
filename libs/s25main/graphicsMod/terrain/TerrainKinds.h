// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/LavaSurface.h"
#include "graphicsMod/terrain/MapView.h"
#include <optional>
#include <vector>

namespace graphicsMod {

/// Kinds of terrain the layers tell apart by the landscape data of the game (not by the color)
namespace terrainKinds {
    /// Lava profile by the landscape of a lava terrain
    inline lavaSurface::Landscape getLavaLandscape(const MapView& desc, MapIdx<MapTerrain> t)
    {
        const MapLandscape& ls = desc.get(desc.get(t).landscape);
        if(ls.s2Id == 1)
            return lavaSurface::Landscape::Wasteland;
        return ls.isWinter ? lavaSurface::Landscape::Winter : lavaSurface::Landscape::Greenland;
    }

    /// Lava whose texture shows stones in the lava (wasteland: S2 terrains 2 and 3, lava with few and with many
    /// stones). The stones stay, the lava shader draws the lava around them (like the ice floes of the water).
    inline bool isLavaStoneTerrain(const MapView& desc, MapIdx<MapTerrain> t)
    {
        const MapTerrain& td = desc.get(t);
        return td.kind == MapTerrainKind::Lava && (td.s2Id == 2 || td.s2Id == 3);
    }

    /// Terrain showing ice floes on water (winter: S2 terrains 2 and 3). The water between the floes is drawn by the
    /// water surface shader, the floes stay from the texture.
    inline bool isFloeTerrain(const MapView& desc, MapIdx<MapTerrain> t)
    {
        const MapTerrain& td = desc.get(t);
        return desc.get(td.landscape).isWinter && (td.s2Id == 2 || td.s2Id == 3);
    }

    /// Land terrain that is ice (winter: S2 terrains 4 and 7 ice; 2, the ice floe, counts as water for the shore
    /// distance, see isFloeTerrain). The water next to it does not get the lighter shallow water of a beach, water
    /// goes on under the ice.
    inline bool isIceTerrain(const MapView& desc, MapIdx<MapTerrain> t)
    {
        const MapTerrain& td = desc.get(t);
        return td.kind != MapTerrainKind::Water && desc.get(td.landscape).isWinter && (td.s2Id == 4 || td.s2Id == 7);
    }

    /// Rock of the mountains in the original game (mountain 1 to 4 and the flat mountain, not the mountain meadow)
    inline bool isRockTerrain(uint8_t s2Id)
    {
        return s2Id == 0x01 || s2Id == 0x0B || s2Id == 0x0C || s2Id == 0x0D || s2Id == 0x22;
    }

    /// Swamp of the greenland (S2 terrain 3 of landscape 0: land that cannot be walked on, green-blue water in the
    /// original), drawn as water with the coast (waterSurface::setSwamp). Winter and wasteland have no swamp: their S2
    /// terrain 3 is ice floes or lava.
    inline bool isSwampTerrain(const MapView& desc, MapIdx<MapTerrain> t)
    {
        const MapTerrain& td = desc.get(t);
        const MapLandscape& ls = desc.get(td.landscape);
        return td.kind == MapTerrainKind::Land && ls.s2Id == 0 && !ls.isWinter && td.s2Id == 3;
    }

    /// Land only walked on, not built on or mined (desert, beach; the walkable wasteland; ice, see isIceTerrain)
    inline bool isWalkOnly(const MapTerrain& td)
    {
        return td.kind == MapTerrainKind::Land && td.is(MapTerrainFlag::Walkable) && !td.is(MapTerrainFlag::Buildable)
               && !td.is(MapTerrainFlag::Mineable);
    }

    /// Sandy terrains: land with the edges of a beach (ground only walked on, e.g. desert, savannah, steppe)
    inline std::vector<bool> getSandyTerrains(const MapView& desc)
    {
        std::vector<bool> sandy(desc.getNumTerrains(), false);
        for(const auto t : desc.terrainIndices())
        {
            const MapTerrain& td = desc.get(t);
            if(td.kind != MapTerrainKind::Land || isIceTerrain(desc, t) || !td.edgeType)
                continue;
            for(const auto u : desc.terrainIndices())
            {
                const MapTerrain& ud = desc.get(u);
                if(isWalkOnly(ud) && !isIceTerrain(desc, u) && ud.edgeType == td.edgeType
                   && ud.landscape == td.landscape)
                {
                    sandy[t.value] = true;
                    break;
                }
            }
        }
        return sandy;
    }

    /// What the edges of an edge type are drawn with: the first of its terrains that is drawn (isDrawn), and its HD
    /// ground only if every drawn terrain of the edge type has one (hasHd). The edges of an edge type are drawn
    /// together, without knowing which of its terrains they belong to: an HD ground on the edge of a terrain without
    /// one would show the wrong ground.
    struct EdgeLook
    {
        MapIdx<MapTerrain> terrain;
        bool isHd = false;
    };
    template<class IsDrawn, class HasHd>
    std::optional<EdgeLook> getEdgeLook(const MapView& desc, MapIdx<MapEdgeType> edge, IsDrawn isDrawn, HasHd hasHd)
    {
        std::optional<EdgeLook> look;
        for(const auto t : desc.terrainIndices())
        {
            if(desc.get(t).edgeType != edge || !isDrawn(t))
                continue;
            if(!look)
                look = EdgeLook{.terrain = t, .isHd = true};
            look->isHd = look->isHd && hasHd(t);
        }
        return look;
    }
} // namespace terrainKinds

} // namespace graphicsMod
