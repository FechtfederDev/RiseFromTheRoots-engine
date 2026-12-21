// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CaptureMask.h"
#include "RttrForeachPt.h"
#include "TerrainRenderer.h"
#include "graphicsMod/GBuffer.h"
#include "graphicsMod/TerrainHook.layers.h"
#include "graphicsMod/frame/FrameContext.h"
#include "world/MapGeometry.h"
#include <vector>

namespace graphicsMod {

void TerrainHook::drawGBufferHeights(const Position& firstPt, const Position& lastPt)
{
    if(!gbuffer::isActive())
        return;
    const TerrainRenderer& r = renderer_;
    // (the triangles of the water and of the swamp: none without the water layer)
    static const std::vector<bool> none;
    const std::vector<bool>& waterTriangles = water_ ? water_->getWaterTriangles() : none;
    const std::vector<bool>& swampTriangles = water_ ? water_->getSwampTriangles() : none;
    const size_t numNodes = static_cast<size_t>(r.size_.x) * r.size_.y;
    if(gbufferHeights_.size() != numNodes * 6u)
    {
        // Corners as the renderer orders them: (pt, south west, south east) and (pt, south east, east)
        const std::vector<float> node = getNodeHeights(map_->view);
        gbufferHeights_.resize(numNodes * 6u);
        RTTR_FOREACH_PT(MapPoint, r.size_)
        {
            const unsigned i = r.getVertexIdx(pt);
            const float hPt = node[i];
            const float hSw = node[r.getVertexIdx(r.getNeighbour(pt, Direction::SouthWest))];
            const float hSe = node[r.getVertexIdx(r.getNeighbour(pt, Direction::SouthEast))];
            const float hE = node[r.getVertexIdx(r.getNeighbour(pt, Direction::East))];
            float* h = &gbufferHeights_[static_cast<size_t>(i) * 6u];
            h[0] = hPt;
            h[1] = hSw;
            h[2] = hSe;
            h[3] = hPt;
            h[4] = hSe;
            h[5] = hE;
        }
    }
    // The nodes of the view and of the margin left of and above it, in runs of consecutive triangles
    const std::array<int, 2> margin = gbuffer::getMarginNodes();
    std::vector<gbuffer::TerrainRun> runs;
    for(int y = firstPt.y - margin[1]; y <= lastPt.y; ++y)
    {
        for(int x = firstPt.x - margin[0]; x <= lastPt.x; ++x)
        {
            Position posOffset;
            const MapPoint pt = r.convertCoords(Position(x, y), &posOffset);
            const auto first = static_cast<int>(r.getTriangleIdx(pt) * 3u);
            if(!runs.empty() && runs.back().offset == posOffset && runs.back().first + runs.back().count == first)
                runs.back().count += 6;
            else
                runs.push_back({first, 6, posOffset});
        }
    }
    // Swamp drawn as water: marked for the water reflections (their extras), else the heights alone as before
    const bool swamp = ground_ && ground_->isSwampShown() && gbuffer::getExtras()
                       && swampTriangles.size() * 3u == gbufferHeights_.size();
    if(swamp && gbufferSwamp_.size() != gbufferHeights_.size() * 2u)
    {
        gbufferSwamp_.resize(gbufferHeights_.size() * 2u);
        for(size_t v = 0; v < gbufferHeights_.size(); v++)
        {
            gbufferSwamp_[2u * v] = gbufferHeights_[v];
            gbufferSwamp_[2u * v + 1u] = swampTriangles[v / 3u] ? 1.f : 0.f;
        }
    }
    gbuffer::drawTerrainHeights(&r.gl_vertices.front()[0].x, swamp ? gbufferSwamp_.data() : gbufferHeights_.data(),
                                runs, swamp);
    // Figures for the water reflections only where their reflection can fall on water or swamp (without the
    // triangles of the water: all figures)
    if(gbuffer::hasPassExtras() && waterTriangles.size() == numNodes * 2u)
    {
        if(reflectingNodes_.size() != numNodes)
        {
            std::vector<bool> water(waterTriangles);
            if(swampTriangles.size() == water.size())
            {
                for(size_t i = 0; i < water.size(); i++)
                    water[i] = water[i] || swampTriangles[i];
            }
            reflectingNodes_ = gbuffer::buildReflectingNodes(water, r.size_.x, r.size_.y);
        }
        // Only figures on these nodes go into the G-buffer (until the end of its gbuffer::MaskScope)
        frame::World& world = frame::detail::edit().world;
        world.reflectingNodes = r.size_.x ? &reflectingNodes_ : nullptr;
        world.reflectingWidth = r.size_.x;
    }
    // (program, blending and write mask were changed and restored around it)
    captureMask::forgetState();
}

} // namespace graphicsMod
