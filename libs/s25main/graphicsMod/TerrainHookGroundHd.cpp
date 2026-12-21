// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/Register.h"
#include "graphicsMod/TerrainHook.layers.h"
#include "graphicsMod/WorldLook.h"
#include "graphicsMod/core/ColorMatrix.h"
#include "graphicsMod/frame/FrameContext.h"
#include "hd/HdAssets.h"
#include "hd/HdPackages.h"
#include "hd/HdPng.h"
#include "s25util/Log.h"
#include <algorithm>
#include <array>
#include <string_view>

// The HD ground of the ground layer of the terrain hook: the HD texture per terrain from the active HD package with its
// tint and tone, the HD stones at the lava and the ice of the floes drawn by the water shader.

namespace graphicsMod {

using terrainKinds::isIceTerrain;

namespace {
    hdGround::Image decodePng(const std::string& path)
    {
        const libsiedler2::PixelBufferBGRA buffer = hdAssets::loadPng(path);
        hdGround::Image image;
        image.width = buffer.getWidth();
        image.height = buffer.getHeight();
        const uint8_t* pixels = buffer.getPixelPtr();
        if(pixels)
            image.bgra.assign(pixels, pixels + (static_cast<size_t>(image.width) * image.height * 4u));
        return image;
    }

    /// What the HD ground is drawn from
    hdGround::Source getHdSource()
    {
        return reg::value(reg::Key::terrain_hd_materials) == 0 ? hdGround::Source::Texture :
                                                                 hdGround::Source::Materials;
    }
} // namespace

void TerrainHook::Ground::updateHdPaints()
{
    const unsigned numTerrains = view_.getNumTerrains();
    hdPaints_.assign(numTerrains, hdGround::Paint{});
    hdTones_.clear();
    hdLavaStones_.clear();
    if(!surface_)
        return;
    const hdAssets::PackageInfo* const package = hdAssets::getGroundPackage();
    // (the original ground drops the textures of a package chosen before; hidden HD keeps them for showing it again)
    if(package && (!hdAssets::isShown() || !hdAssets::isAreaEnabled(hdAssets::Area::World)))
        return;
    if(terrainNames_.empty())
    {
        for(const auto t : view_.terrainIndices())
            terrainNames_.push_back(view_.get(t).name);
    }
    for(const std::string& message :
        hdGround::sync(package ? package->dir : std::string(), decodePng, terrainNames_, getHdSource()))
        LOG.write("HD ground: %1%\n") % message;
    if(!package)
        return;
    if(originalMeans_.size() != numTerrains)
    {
        originalMeans_.assign(numTerrains, std::nullopt);
        isOriginalMeanRead_.assign(numTerrains, false);
    }
    for(const auto t : view_.terrainIndices())
    {
        if(const hdGround::Tile* stones = hdGround::findLava(view_.get(t).name))
        {
            hdLavaStones_.resize(numTerrains, nullptr);
            hdLavaStones_[t.value] = stones;
        }
        const hdGround::Tile* tile = hdGround::find(view_.get(t).name);
        if(!tile || !hasMaterial(t))
            continue;
        hdGround::Paint& paint = hdPaints_[t.value];
        paint.tile = tile;
        if(!isOriginalMeanRead_[t.value])
        {
            originalMeans_[t.value] = lavaSurface::getTextureMeanColor(getTexture(renderer_, t));
            isOriginalMeanRead_[t.value] = true;
        }
        // (the colour world may move the grass closer to the original than the package does)
        const float colorMatch = std::max(tile->colorMatch, worldLook::getGroundColorMatch(view_.get(t).name));
        paint.grassMix = colorMatch > 0.f ? worldLook::getGrassMix(view_.get(t).name) : hdGround::GrassMix::None;
        if(colorMatch > 0.f && paint.grassMix == hdGround::GrassMix::None)
            paint.tint = hdGround::getTint(*tile, originalMeans_[t.value], colorMatch);
    }
    // (a ground of grass with sand or flowers takes the tint of the terrain of its grass, so that grass matches it and
    // the sand keeps the color of the sand next to it, the flowers their colors; the whole ground moved to the mean of
    // its original would tint them)
    for(const auto t : view_.terrainIndices())
    {
        hdGround::Paint& paint = hdPaints_[t.value];
        if(paint.grassMix == hdGround::GrassMix::None)
            continue;
        for(const auto other : view_.terrainIndices())
        {
            if(view_.get(other).name == worldLook::MIXED_GRASS_TERRAIN)
                paint.tint = hdPaints_[other.value].tint;
        }
    }
    for(const auto t : view_.terrainIndices())
    {
        const hdGround::Paint& paint = hdPaints_[t.value];
        if(!paint.tile)
            continue;
        hdTones_.resize(numTerrains, colorMatrix::IDENTITY);
        hdTones_[t.value] = hdGround::getTone(paint, originalMeans_[t.value]);
    }
}

std::array<float, 9> TerrainHook::Ground::getTone(unsigned terrain) const
{
    return terrain < hdTones_.size() ? hdTones_[terrain] : colorMatrix::IDENTITY;
}

const hdGround::Tile* TerrainHook::Ground::getHdLavaStones(unsigned terrain) const
{
    return terrain < hdLavaStones_.size() ? hdLavaStones_[terrain] : nullptr;
}

const hdGround::Paint* TerrainHook::Ground::getHdPaint(MapIdx<MapTerrain> t) const
{
    return t.value < hdPaints_.size() && hdPaints_[t.value].tile ? &hdPaints_[t.value] : nullptr;
}

const hdGround::Paint* TerrainHook::Ground::getSandPaint() const
{
    // The sand of each landscape that has one, in the order taken: the desert of the greenland, the light steppe of the
    // wasteland (the terrains of the other landscapes are not loaded, numFrames 0)
    constexpr std::array<std::string_view, 2> SAND_TERRAINS = {"gl_desert1", "wl_lSteppe"};
    for(const std::string_view name : SAND_TERRAINS)
    {
        for(const auto t : view_.terrainIndices())
        {
            if(view_.get(t).name == name && view_.get(t).numFrames > 0)
            {
                if(const hdGround::Paint* paint = getHdPaint(t))
                    return paint;
            }
        }
    }
    return nullptr;
}

waterSurface::FloeIce TerrainHook::Ground::getFloeIce() const
{
    waterSurface::FloeIce ice;
    for(const auto t : view_.terrainIndices())
    {
        const hdGround::Paint* paint = getHdPaint(t);
        if(!isIceTerrain(view_, t) || !paint || !paint->tile->texture)
            continue;
        const hdGround::Tile& tile = *paint->tile;
        const std::array<float, 2> groundPeriod = {{period_[0], period_[1] * frame::GROUND_Y_SCALE}};
        ice.texture = tile.texture;
        ice.uv = hdGround::getLattice(tile.pxPerNode, tile.size, groundPeriod).uv;
        ice.tint = paint->tint;
        for(unsigned c = 0; c < ice.mean.size(); c++)
            ice.mean[c] = tile.meanColor[c] * paint->tint[c];
        break;
    }
    return ice;
}

} // namespace graphicsMod
