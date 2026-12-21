// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "RttrForeachPt.h"
#include "graphicsMod/TerrainHook.layers.h"
#include "graphicsMod/TerrainShadow.h"
#include "graphicsMod/frame/FrameContext.h"
#include "world/MapGeometry.h"
#include "gameData/TerrainDesc.h"
#include "gameData/WorldDescription.h"
#include <chrono>

// The cast shadow of the terrain in the hook of the terrain renderer (graphicsMod::terrainShadow): kept apart from
// TerrainHook.cpp, it only reads the heights and the triangles of the renderer.

namespace graphicsMod {

namespace {
    unsigned countShaded(const terrainShadow::Field& field)
    {
        unsigned n = 0;
        for(unsigned i = 0; i < field.getWidth() * field.getHeight(); i++)
            n += terrainShadow::getLit(field.get(i), 0.f) < 1.f ? 1u : 0u;
        return n;
    }
} // namespace

std::vector<float> TerrainHook::getNodeHeights(const MapView& r)
{
    std::vector<float> heights(static_cast<size_t>(r.size.x) * r.size.y);
    GRAPHICS_MOD_FOREACH_NODE(r.size)
    {
        const unsigned i = r.vertexIdx(pt);
        heights[i] = static_cast<float>(MapView::nodePos(pt).y) - r.vertexPos(i).y;
    }
    return heights;
}

TerrainHook::Shadow::~Shadow()
{
    // The field of this map is no longer drawn
    frame::World& world = frame::detail::edit().world;
    if(shadowField_ && world.shadowField == shadowField_.get())
        world.shadowField = nullptr;
}

void TerrainHook::Shadow::beginFrame(const frame::FrameContext& context)
{
    shadow_ = false;
    shadowNodes_.clear();
    if(!terrainShadow::isFieldWanted(context))
    {
        if(context.world.shadowField == shadowField_.get())
            frame::detail::edit().world.shadowField = nullptr;
        // Heights changed while nobody needs the field (also frames without the world look in between): update it
        // when it is wanted again, build it anew only after many changes
        if(shadowChanged_.size() > static_cast<size_t>(view_.size.x) * view_.size.y / 8u)
        {
            shadowField_.reset();
            shadowChanged_.clear();
        }
        return;
    }
    // A new sun casts new shadows
    if(shadowField_ && shadowSun_ != frame::getSunKey())
    {
        if(context.world.shadowField == shadowField_.get())
            frame::detail::edit().world.shadowField = nullptr;
        shadowField_.reset();
        shadowChanged_.clear();
    }
    if(!shadowField_)
    {
        const auto start = std::chrono::steady_clock::now();
        shadowField_ = std::make_unique<terrainShadow::Field>();
        shadowField_->build(view_.size.x, view_.size.y, getNodeHeights(),
                            terrainShadow::LENGTH * frame::getSunLengthScale());
        shadowSun_ = frame::getSunKey();
        shadowFactorsLevel_ = 0;
        const auto ms = static_cast<float>(msSince(start));
        terrainShadow::setBuildStats(true, countShaded(*shadowField_), ms);
    } else if(!shadowChanged_.empty())
    {
        const auto start = std::chrono::steady_clock::now();
        const unsigned nodes = shadowField_->update(shadowChanged_, getNodeHeights());
        shadowFactorsLevel_ = 0;
        const auto ms = static_cast<float>(msSince(start));
        terrainShadow::setUpdateStats(ms, nodes, countShaded(*shadowField_));
    }
    shadowChanged_.clear();
    frame::detail::edit().world.shadowField = shadowField_.get();
    shadow_ = terrainShadow::isShown(context);
    // Ground factor per node: only when the field or the level changed, not per frame
    const unsigned level = terrainShadow::getLevel();
    if(shadow_ && shadowFactorsLevel_ != level)
    {
        const terrainShadow::Field& field = *shadowField_;
        shadowFactors_.resize(static_cast<size_t>(field.getWidth()) * field.getHeight());
        for(unsigned i = 0; i < shadowFactors_.size(); i++)
        {
            const float lit = terrainShadow::getLit(field.get(i), 0.f);
            shadowFactors_[i] =
              lit < 1.f ?
                terrainShadow::getGroundFactor(lit, terrainShadow::getNodeShade(field.getShadowValue(i)), level) :
                1.f;
        }
        shadowFactorsLevel_ = level;
    }
}

void TerrainHook::Shadow::addNode(unsigned firstTriangle, const MapPos& posOffset)
{
    shadowNodes_.emplace_back(firstTriangle, posOffset);
}

void TerrainHook::Shadow::draw(Stage stage)
{
    if(stage == Stage::Shadow && shadow_)
        drawShadow(view_);
}

void TerrainHook::Shadow::drawShadow(const MapView& desc)
{
    if(!shadowField_ || shadowFactors_.size() != static_cast<size_t>(view_.size.x) * view_.size.y)
        return;
    const MapView& r = view_;
    const auto factor = [&](const MapPt p) { return shadowFactors_[r.vertexIdx(p)]; };
    std::vector<std::array<float, 2>> positions;
    std::vector<float> factors;
    for(const auto& it : shadowNodes_)
    {
        const unsigned node = it.first / 2;
        const MapPt pt(static_cast<uint16_t>(node % r.size.x), static_cast<uint16_t>(node / r.size.x));
        const MapPt se = r.neighbour(pt, MapDir::SouthEast);
        // Corners as the renderer orders them: (pt, south west, south east) and (pt, south east, east)
        const float fPt = factor(pt), fSe = factor(se);
        const std::array<std::array<float, 3>, 2> corners = {{{{fPt, factor(r.neighbour(pt, MapDir::SouthWest)), fSe}},
                                                              {{fPt, fSe, factor(r.neighbour(pt, MapDir::East))}}}};
        for(unsigned t = 0; t < 2; t++)
        {
            const std::array<float, 3>& f = corners[t];
            // Lava glows: no shadow on it
            if((f[0] >= 1.f && f[1] >= 1.f && f[2] >= 1.f) || desc.get(r.terrain[node][t]).kind == MapTerrainKind::Lava)
                continue;
            for(unsigned i = 0; i < 3; i++)
            {
                const auto& v = r.corner(it.first + t, i);
                positions.push_back({{v.x + static_cast<float>(it.second.x), v.y + static_cast<float>(it.second.y)}});
                factors.push_back(f[i]);
            }
        }
    }
    terrainShadow::drawGround(positions, factors);
}

} // namespace graphicsMod
