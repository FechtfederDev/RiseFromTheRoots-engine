// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/core/GlFramebuffer.h"
#include "graphicsMod/core/GlHandle.h"
#include <array>
#include <functional>

/// Map of the noise of the terrain fragment shader: the noise layers of the transitions, of the fine brightness, of
/// the beaches and of the rock depend only on the ground position and wrap with the map. They are baked once per map
/// period into an RGBA texture (one channel each) that the shader reads with linear filtering instead of evaluating up
/// to nine layers per pixel. Without the map (no framebuffer objects, no texture unit for it, a map too large for its
/// texels) the shader computes them itself. Game independent.
namespace graphicsMod::terrainNoiseMap {

/// GLSL 1.20 without #version, after the noise layers (lnoise) in front of the terrain fragment shader: the uniforms of
/// the map and transitionNoise, fineNoise, beachNoise, rockNoise by ground position
const char* getGlsl();

/// Texture unit of the map (free in the terrain program)
constexpr unsigned TEXTURE_UNIT = 14;
/// Ground pixels per texel the map aims at; the finest layer has cells of 9 ground pixels, linear filtering between
/// texels this far apart moves the borders of the transitions by a fraction of a pixel
constexpr float TEXEL_PX = 2.f;
/// Coarsest texel the map may take (a larger map period computes the noise in the shader)
constexpr float MAX_TEXEL_PX = 4.f;
/// Most texels per axis: 4096 x 4096 RGBA bytes are 64 MiB
constexpr unsigned MAX_TEXELS = 4096;

/// Texels per axis of the map for a map period in ground pixels and the largest texture size of the driver; {0, 0} if
/// a texel would span more than MAX_TEXEL_PX
std::array<unsigned, 2> getSize(const std::array<float, 2>& periodPx, unsigned maxTextureSize);

/// The map of one GL context, held by the terrain surface (reset with its other GL objects)
class NoiseMap
{
public:
    /// Sets uCells and uLattice of the noise layers (TerrainSurface.noise.glsl) for the period on the program in use
    using SetLayers = std::function<void(unsigned program)>;

    /// For the terrain program in use: binds the map of the period (baked on its first use and again when the
    /// period changes) and sets its uniforms, or turns the map off in the shader if there is none
    void apply(unsigned program, const std::array<float, 2>& periodPx, const SetLayers& setLayers);

private:
    bool ensureMap(const std::array<float, 2>& periodPx, const SetLayers& setLayers);
    void prepareBake();

    /// No map in this GL context (no framebuffer objects, no texture unit, the bake failed)
    bool isUnavailable_ = false;
    /// Largest texture size of the driver, 0 before it was asked
    unsigned maxTextureSize_ = 0;
    glFramebuffer::Functions fb_;
    gl::Program bake_;
    int bakeTexelPx_ = -1, bakePeriod_ = -1;
    gl::Texture map_;
    /// Period (ground pixels) the map was baked for
    std::array<float, 2> mapPeriod_{};
    /// Uniforms of the map in the terrain program they were looked up in
    unsigned program_ = 0;
    int uMap_ = -1, uScale_ = -1;
};

} // namespace graphicsMod::terrainNoiseMap
