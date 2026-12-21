// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/terrain/LavaLayer.h"
#include "graphicsMod/TerrainLavaGround.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/terrain/HdGround.h"
#include "graphicsMod/terrain/MapGame.h"
#include "graphicsMod/terrain/TerrainKinds.h"

// The lava layer of the terrain hook: the lava surface shader (graphicsMod/LavaSurface) instead of the animated
// texture, its own rim and the charred seam on the ground next to it.

namespace graphicsMod {

using terrainKinds::getLavaLandscape;
using terrainKinds::isLavaStoneTerrain;

/// Data of the lava surface shader (graphicsMod/LavaSurface)
struct LavaSurfaceData
{
    lavaSurface::LavaField field;
    /// Per edge triangle (index - firstEdge): edge touching a lava triangle. Not drawn while the lava shader is shown:
    /// the lava draws its own rim and the seam on the ground next to it.
    std::vector<bool> edges;
    unsigned firstEdge = 0;
    /// Per terrain: lava with stones in its texture (the stones stay)
    std::vector<bool> stones;
    lavaSurface::Landscape landscape = lavaSurface::Landscape::Greenland;
    /// Seam on the visible ground next to the lava, rebuilt every frame
    std::vector<lavaSurface::SeamVertex> seam;
};

LavaLayer::LavaLayer(const TerrainMap& map, const GroundState* ground) : MapLayer(map), ground_(ground) {}

LavaLayer::~LavaLayer() = default;

unsigned LavaLayer::getKey() const
{
    // The rim of the lava takes the color of the cobble ground at the lava
    return terrainLavaGround::getLevel();
}

void LavaLayer::build()
{
    buildLava(view_, view_.numTriangles);
}

void LavaLayer::beginFrame(const frame::FrameContext& context)
{
    // Lava surface shader instead of the animated texture, with its own rim and the seam on the ground
    lava_ = lavaSurface::isShown(context) ? lavaData_.get() : nullptr;
    if(lava_)
        lava_->seam.clear();
}

void LavaLayer::addNode(unsigned firstTriangle, const MapPos& posOffset)
{
    const MapView& r = view_;
    for(const unsigned tri : {firstTriangle, firstTriangle + 1})
    {
        if(!lava_->field.isSeamTriangle(tri))
            continue;
        std::array<std::array<float, 2>, 3> pos;
        std::array<float, 3> shade;
        for(unsigned i = 0; i < 3; i++)
        {
            pos[i] = {{r.corner(tri, i).x + posOffset.x, r.corner(tri, i).y + posOffset.y}};
            shade[i] = r.shade(tri, i);
        }
        lavaSurface::appendSeam(lava_->seam, lava_->field, tri, pos, shade);
    }
}

bool LavaLayer::hasOverlays() const
{
    return lava_ && !lava_->seam.empty();
}

void LavaLayer::draw(Stage stage)
{
    // The charred seam and the glow of the lava on the ground next to it
    if(stage == Stage::LavaSeam && hasOverlays())
        lavaSurface::drawSeam(frame(), lava_->seam, period_, textureColorDivisor_, lava_->landscape);
}

const std::vector<bool>* LavaLayer::getReplacedEdges(unsigned& firstEdge) const
{
    if(!lava_)
        return nullptr;
    firstEdge = lava_->firstEdge;
    return &lava_->edges;
}

void LavaLayer::openScope(std::optional<lavaSurface::DrawScope>& scope, MapIdx<MapTerrain> t) const
{
    // Lava surface shader (lava with stones keeps the stones of its first animation frame or takes those of the HD
    // ground)
    const MapView& desc = view_;
    const LavaSurfaceData* lava = lava_;
    if(!lava || desc.get(t).kind != MapTerrainKind::Lava)
        return;
    const lavaSurface::Landscape landscape = getLavaLandscape(desc, t);
    lavaSurface::Stones stones;
    if(lava->stones[t.value])
    {
        const hdGround::Tile* hd = ground_ ? ground_->getHdLavaStones(t.value) : nullptr;
        stones.texture = hd ? hd->texture : game_.getTexture(t);
        if(hd)
        {
            const std::array<float, 2> groundPeriod = {{period_[0], period_[1] * frame::GROUND_Y_SCALE}};
            stones.hdUv = hdGround::getLattice(hd->pxPerNode, hd->size, groundPeriod).uv;
        }
    }
    if(landscape == lavaSurface::Landscape::Wasteland)
        stones.tone = terrainLavaGround::getStoneTone(terrainLavaGround::getLevel());
    scope.emplace(frame(), lava->field, period_, textureColorDivisor_, landscape, stones);
}

void LavaLayer::buildLava(const MapView& desc, unsigned numTriangles)
{
    const MapView& r = view_;
    const MapPt size = r.size;
    const auto& terrain = r.terrain;
    auto data = std::make_unique<LavaSurfaceData>();
    data->stones.assign(r.getNumTerrains(), false);
    for(unsigned i = 0; i < r.getNumTerrains(); i++)
        data->stones[i] = isLavaStoneTerrain(desc, MapIdx<MapTerrain>(i));
    std::vector<lavaSurface::Kind> kinds(terrain.size() * 2);
    std::optional<MapIdx<MapTerrain>> firstLava;
    for(unsigned i = 0; i < terrain.size(); i++)
    {
        for(unsigned j = 0; j < 2; j++)
        {
            const MapIdx<MapTerrain> t = terrain[i][j];
            const MapTerrainKind kind = desc.get(t).kind;
            if(kind == MapTerrainKind::Lava)
            {
                kinds[i * 2 + j] = data->stones[t.value] ? lavaSurface::Kind::Stones : lavaSurface::Kind::Lava;
                if(!firstLava)
                    firstLava = t;
            } else
                kinds[i * 2 + j] = kind == MapTerrainKind::Water ? lavaSurface::Kind::Other : lavaSurface::Kind::Ground;
        }
    }
    if(!firstLava)
        return;
    // Mean color of the texture of each terrain on the map: the rim of the lava is made from the ground next to it;
    // a ground without a known color counts as not ground for the rim (negative)
    std::vector<std::optional<std::array<float, 3>>> terrainColors(r.getNumTerrains());
    // (the cobble ground at the lava, terrainLavaGround, is darker and scorched at the lava: so is its rim)
    const std::array<float, 3> groundTone = terrainLavaGround::getStoneTone(terrainLavaGround::getLevel());
    for(unsigned i = 0; i < terrainColors.size(); i++)
    {
        // (terrains not on the map have no texture loaded)
        if(r.get(MapIdx<MapTerrain>(i)).numFrames > 0)
            terrainColors[i] = lavaSurface::getTextureMeanColor(game_.getTexture(MapIdx<MapTerrain>(i)));
        if(terrainColors[i] && ground_ && ground_->isLavaGround(i))
        {
            for(unsigned k = 0; k < 3; k++)
                (*terrainColors[i])[k] *= groundTone[k];
        }
    }
    std::vector<std::array<float, 3>> groundColors(terrain.size() * 2, {{-1.f, -1.f, -1.f}});
    for(unsigned i = 0; i < groundColors.size(); i++)
    {
        const auto& color = terrainColors[terrain[i / 2][i % 2].value];
        if(color)
            groundColors[i] = *color;
    }
    data->field.build(size.x, size.y, kinds, groundColors);
    if(data->field.empty())
        return;
    data->landscape = getLavaLandscape(desc, *firstLava);
    // Edges touching plain lava or between two lava terrains: the lava draws its own rim, the ground gets the seam
    data->firstEdge = size.x * size.y * 2;
    data->edges.assign(numTriangles - data->firstEdge, false);
    const auto isLava = [&](unsigned tri) {
        return kinds[tri] == lavaSurface::Kind::Lava || kinds[tri] == lavaSurface::Kind::Stones;
    };
    const auto markEdges = [&](const std::array<MapIdx<MapEdgeType>, 2>& types, const std::array<unsigned, 2>& offsets,
                               unsigned a, unsigned b) {
        // (lava with stones meets the ground with the edges of the terrain as in the original: no rim, no seam)
        const bool plain = kinds[a] == lavaSurface::Kind::Lava || kinds[b] == lavaSurface::Kind::Lava;
        if(!plain && !(isLava(a) && isLava(b)))
            return;
        for(unsigned j = 0; j < 2; j++)
        {
            if(types[j])
                data->edges[offsets[j] - data->firstEdge] = true;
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
    lavaData_ = std::move(data);
}
} // namespace graphicsMod
