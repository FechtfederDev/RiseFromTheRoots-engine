// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/terrain/SnowLayer.h"
#include "graphicsMod/TerrainSnow.h"
#include "graphicsMod/TerrainSurface.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/terrain/MountainLook.h"
#include <algorithm>

// The snow layer of the terrain hook: the field of the heights for the snow look (graphicsMod/TerrainMountain,
// graphicsMod/TerrainSnow), bound by the ground layer for the snow terrains and their soft transitions.

namespace graphicsMod {

unsigned SnowLayer::getKey() const
{
    // (the light of the field follows the sun: its number in the upper bits)
    return ((ground_.getGeneration() * 2u) + (mountainLook::hasMaterial() ? 1u : 0u)) ^ (frame::getSunKey() << 16u);
}

void SnowLayer::build()
{
    // With each build of the ground: the field only if the map has snow terrain built with the snow look or rock shown
    // with its material
    data_ = Data();
    if(ground_.hasSnow() || (mountainLook::hasMaterial() && ground_.hasRock()))
        buildMountain(nullptr);
}

void SnowLayer::beginFrame(const frame::FrameContext& /*context*/)
{
    // Snow look: the field again where the game changed the height of nodes (the field around them)
    snow_ = ground_.isShown() && ground_.hasSnow() && terrainSnow::isOn() && !data_.mountainField.empty();
    rock_ = ground_.isShown() && mountainLook::hasMaterial() && !data_.mountainField.empty();
    if(snow_ || rock_)
    {
        std::vector<unsigned> changed;
        for(unsigned i = 0; i < data_.mountNodeY.size(); i++)
        {
            if(view_.vertexPos(i).y != data_.mountNodeY[i])
                changed.push_back(i);
        }
        if(!changed.empty())
            buildMountain(&changed);
    }
}

void SnowLayer::buildMountain(std::vector<unsigned>* changed)
{
    Data& s = data_;
    const MapView& r = view_;
    const MapPt size = r.size;
    const unsigned n = size.x * size.y;
    // Altitude of each node from its position (TerrainRenderer::updateVertexPos, getNodePos with the height), the
    // shadow of the original from them as World::recalcShadow
    std::vector<float> altitude(n), shadow(n);
    GRAPHICS_MOD_FOREACH_NODE(size)
    {
        const unsigned i = r.vertexIdx(pt);
        altitude[i] = (static_cast<float>(MapView::nodePos(pt).y) - r.vertexPos(i).y) / MapView::HEIGHT_FACTOR;
    }
    GRAPHICS_MOD_FOREACH_NODE(size)
    {
        const float h = altitude[r.vertexIdx(pt)];
        const auto at = [&](MapPt p) { return altitude[r.vertexIdx(p)] - h; };
        const float a = at(r.neighbour(pt, MapDir::NorthEast));
        const float b = at(r.neighbour2(pt, 0));
        const float c = at(r.neighbour(pt, MapDir::West));
        const float d = at(r.neighbour2(pt, 11));
        shadow[r.vertexIdx(pt)] = std::clamp(64.f + 9.f * a - 3.f * b - 6.f * c - 9.f * d, 0.f, 128.f);
    }
    if(changed)
        s.mountainField.refresh(*changed, altitude, shadow);
    else
        s.mountainField.build(size.x, size.y, altitude, shadow);
    s.mountNodeY.resize(n);
    for(unsigned i = 0; i < n; i++)
        s.mountNodeY[i] = r.vertexPos(i).y;
    // Share of rock among the 6 triangles around each node (the terrains do not change while the map is shown)
    if(s.rockShare.size() != n)
    {
        s.rockShare.assign(n, 0.f);
        GRAPHICS_MOD_FOREACH_NODE(size)
        {
            const MapPt w = r.neighbour(pt, MapDir::West), nw = r.neighbour(pt, MapDir::NorthWest),
                        ne = r.neighbour(pt, MapDir::NorthEast);
            const auto isRock = [&](const MapPt p, unsigned j) {
                return ground_.getMountainLooks()[r.terrain[r.vertexIdx(p)][j].value].rock ? 1u : 0u;
            };
            const unsigned rock =
              isRock(pt, 0) + isRock(pt, 1) + isRock(w, 1) + isRock(nw, 0) + isRock(nw, 1) + isRock(ne, 0);
            s.rockShare[r.vertexIdx(pt)] = static_cast<float>(rock) / 6.f;
        }
        s.edgeZone = terrainMountain::getEdgeZone(size.x, size.y, s.rockShare);
        if(mountainLook::hasMaterial())
        {
            const std::vector<bool> rock = mountainLook::getRockTriangles(r);
            s.rockZone = terrainMountain::getEdgeZone(size.x, size.y, mountainLook::getMaterialShare(r, rock));
            s.rockStrength = mountainLook::getMaterialStrength(r, rock);
        }
    }
    fillMountainAttributes();
}

void SnowLayer::fillMountainAttributes()
{
    Data& s = data_;
    const MapView& r = view_;
    const MapPt size = r.size;
    const unsigned n = size.x * size.y;
    // Per vertex of the triangles of the map (not the edges)
    version_++;
    s.mount.assign(r.numTriangles * 12u, 0.f);
    s.rockMount.assign(s.rockZone.empty() ? 0u : r.numTriangles * 12u, 0.f);
    if(s.mountainField.empty())
        return;
    for(unsigned tri = 0; tri < 2 * n; tri++)
    {
        const auto corners = terrainSurface::getCorners(size.x, size.y, tri);
        for(unsigned k = 0; k < 3; k++)
        {
            const terrainMountain::NodeField field = s.mountainField.get(corners[k]);
            if(corners[k] < s.rockZone.size())
            {
                terrainMountain::NodeField f = field;
                terrainMountain::applyEdgeZone(f, s.rockZone[corners[k]]);
                float* v = &s.rockMount[((tri * 3) + k) * 4];
                v[0] = f.height;
                v[1] = f.exposure;
                v[2] = s.rockStrength[corners[k]];
                v[3] = f.steep;
            }
            terrainMountain::NodeField f = field;
            if(corners[k] < s.edgeZone.size())
                terrainMountain::applyEdgeZone(f, s.edgeZone[corners[k]]);
            float* v = &s.mount[(tri * 3 + k) * 4];
            v[0] = f.height;
            v[1] = f.exposure;
            v[2] = f.shade;
            v[3] = f.steep;
        }
    }
}
} // namespace graphicsMod
