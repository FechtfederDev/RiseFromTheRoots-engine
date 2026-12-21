// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewOverlay.h"
#include "RTTR_Assert.h"
#include "graphicsMod/GameTime.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/DevConfig.h"
#include "network/GameClient.h"
#include <glad/glad.h>
#include <algorithm>
#include <chrono>
#include <cmath>

namespace graphicsMod::farView::overlay {

namespace {
    std::vector<Spot>& spots()
    {
        static std::vector<Spot> list;
        return list;
    }

    constexpr float NODE_HEIGHT = 28.f;
    /// Colours of the glow at the power 0, a third, two thirds and 1
    constexpr std::array<std::array<float, 3>, 4> GLOW = {
      {{0.38f, 0.07f, 0.05f}, {0.90f, 0.36f, 0.07f}, {1.00f, 0.74f, 0.22f}, {1.00f, 0.96f, 0.82f}}};

    /// Pixels of the map per node of the radius of a reach beyond which the shader skips a spot, across and down (its
    /// FV_EXTENT_X and FV_EXTENT_Y)
    constexpr std::array<float, 2> REACH_EXTENT_PER_NODE = {80.f, 40.f};

    /// Pixels of the map the dark seam outside of the edge of a plate reaches at most (3 pixels of the screen at the
    /// farthest zoom of the shader, FV_PLINTH_SEAM_PX)
    constexpr float PLINTH_EDGE_BEYOND_PX = 8.f;

    /// Shares of the radius of the circle of the map table beyond which the shader skips it, across and down, and the
    /// pixels of the map its sparks rise above that (FV_RUNE_RISE and 4 more)
    constexpr std::array<float, 2> RUNE_EXTENT_PER_RADIUS = {1.1f, 0.6f};
    constexpr float RUNE_RISE_PX = 50.f;

    /// Pixels of the map the edge of the mark of an enemy reaches beyond its radius at most (4 pixels of the screen at
    /// the farthest zoom, 2 pixels of the map each, as in fvEnemyMark)
    constexpr float ENEMY_MARK_BEYOND_PX = 8.f;

    float getShare(const reg::Key key) { return static_cast<float>(reg::value(key)) / 100.f; }
} // namespace

double getSeconds()
{
    using Clock = std::chrono::steady_clock;
    static const Clock::time_point start = Clock::now();
    if(!devConfig::isReproducible())
        return std::chrono::duration<double>(Clock::now() - start).count();
    // (the time into the game frame is fixed while the frames are reproducible: a clip of the pulses runs smoothly
    // between the game frames)
    const auto length = GAMECLIENT.getGFLength();
    const double share = length.count() > 0 ? static_cast<double>(GAMECLIENT.getFrameTime().count())
                                                / static_cast<double>(length.count()) :
                                              0.;
    return gameTime::getSeconds(GAMECLIENT.getGFNumber(), share);
}

Params getParams()
{
    return Params{static_cast<float>(reg::value(reg::Key::far_view_aura_edge_px)),
                  getShare(reg::Key::far_view_aura_fill_percent), getShare(reg::Key::far_view_aura_flicker_percent),
                  getShare(reg::Key::far_view_aura_merge_percent)};
}

void begin()
{
    spots().clear();
}

void add(const Spot& spot)
{
    if(spots().size() < MAX_FRAME_SPOTS)
        spots().push_back(spot);
}

const std::vector<Spot>& getSpots()
{
    return spots();
}

std::array<float, 3> getGlowColour(const float power)
{
    const float p = std::clamp(power, 0.f, 1.f);
    const float scaled = p * 3.f;
    const auto step = std::min(static_cast<size_t>(scaled), size_t{2});
    const float t = scaled - static_cast<float>(step);
    std::array<float, 3> colour{};
    for(size_t i = 0; i < 3; i++)
        colour[i] = GLOW[step][i] + (GLOW[step + 1][i] - GLOW[step][i]) * t;
    return colour;
}

unsigned getNumLines(const float power)
{
    return 1u
           + std::min(static_cast<unsigned>(std::clamp(power, 0.f, 1.f) * static_cast<float>(MAX_LINES - 1) + 0.01f),
                      MAX_LINES - 1);
}

float getReachDistance(const float dx, const float dy)
{
    const float v = std::abs(dy) / NODE_HEIGHT;
    const float h = (std::abs(dx) + std::abs(dy)) / (2.f * NODE_HEIGHT);
    return std::sqrt(std::sqrt((v * v * v * v) + (h * h * h * h)));
}

float getNodeDistance(const float dx, const float dy)
{
    const float rows = std::abs(dy) / NODE_HEIGHT;
    return std::max(rows, (std::abs(dx) / NODE_WIDTH) + (rows / 2.f));
}

std::array<float, 2> getExtent(const Spot& spot)
{
    switch(spot.kind)
    {
        case SpotKind::Round:
        case SpotKind::Mark: return {spot.radius, spot.radius};
        case SpotKind::PlinthGears:
        case SpotKind::PlinthEars:
            return {spot.radius + PLINTH_EDGE_BEYOND_PX, (spot.radius / 2.f) + PLINTH_EDGE_BEYOND_PX};
        case SpotKind::RuneCircle:
        case SpotKind::CircleMeander:
        case SpotKind::CircleZigzag:
        case SpotKind::CircleWaves:
        case SpotKind::CircleRosettes:
            return {RUNE_EXTENT_PER_RADIUS[0] * spot.radius, (RUNE_EXTENT_PER_RADIUS[1] * spot.radius) + RUNE_RISE_PX};
        case SpotKind::EnemyMark:
            return {spot.radius + ENEMY_MARK_BEYOND_PX, (spot.radius / 2.f) + ENEMY_MARK_BEYOND_PX};
        case SpotKind::Lines:
        case SpotKind::Aura:
        case SpotKind::Band:
        case SpotKind::WaterBand:
        case SpotKind::BandRim: return {REACH_EXTENT_PER_NODE[0] * spot.radius, REACH_EXTENT_PER_NODE[1] * spot.radius};
    }
    RTTR_Assert(false);
    return {spot.radius, spot.radius};
}

namespace {
    /// The rectangle of a spot in pixels of the viewport: left, right, bottom, top
    std::array<float, 4> getScreenRect(const Spot& spot, const Screen& screen)
    {
        const std::array<float, 2> extent = getExtent(spot);
        const std::array<float, 2> centre = {spot.x + static_cast<float>(screen.mapOffset.x),
                                             spot.y + static_cast<float>(screen.mapOffset.y)};
        std::array<float, 4> rect{};
        for(size_t i = 0; i < 2u; i++)
        {
            const float a = (centre[i] - extent[i] - screen.origin[i]) / screen.scale[i];
            const float b = (centre[i] + extent[i] - screen.origin[i]) / screen.scale[i];
            rect[i * 2u] = std::min(a, b);
            rect[(i * 2u) + 1u] = std::max(a, b);
        }
        return rect;
    }

    /// The pixel where tile i of n along a side of size pixels starts: even, so a block of 2 x 2 pixels (the
    /// derivatives of the shader) lies in one tile
    unsigned getTileStart(unsigned i, unsigned n, unsigned size)
    {
        return i >= n ? size : std::min(size, (size * i / n) & ~1u);
    }

    /// Pixels a tile takes its spots from beyond its edge (the neighbours of its pixels in the derivatives)
    constexpr float TILE_MARGIN_PX = 2.f;
} // namespace

std::vector<Tile> getTiles(const std::vector<Spot>& spots, const Screen& screen)
{
    std::vector<std::array<float, 4>> rects;
    rects.reserve(spots.size());
    const bool hasPlace = screen.scale[0] != 0.f && screen.scale[1] != 0.f;
    for(const Spot& spot : spots)
        rects.push_back(hasPlace ? getScreenRect(spot, screen) : std::array<float, 4>{-1e9f, 1e9f, -1e9f, 1e9f});
    std::vector<Tile> tiles;
    for(unsigned n = 1;; n *= 2)
    {
        tiles.clear();
        bool fits = true;
        for(unsigned row = 0; row < n; row++)
        {
            for(unsigned column = 0; column < n; column++)
            {
                Tile tile{getTileStart(column, n, screen.width),
                          getTileStart(row, n, screen.height),
                          getTileStart(column + 1u, n, screen.width),
                          getTileStart(row + 1u, n, screen.height),
                          {}};
                if(tile.x0 >= tile.x1 || tile.y0 >= tile.y1)
                    continue;
                for(size_t i = 0; i < spots.size(); i++)
                {
                    const std::array<float, 4>& r = rects[i];
                    if(r[1] >= static_cast<float>(tile.x0) - TILE_MARGIN_PX
                       && r[0] <= static_cast<float>(tile.x1) + TILE_MARGIN_PX
                       && r[3] >= static_cast<float>(tile.y0) - TILE_MARGIN_PX
                       && r[2] <= static_cast<float>(tile.y1) + TILE_MARGIN_PX)
                        tile.spots.push_back(&spots[i]);
                }
                fits = fits && tile.spots.size() <= MAX_SPOTS;
                tiles.push_back(std::move(tile));
            }
        }
        if(fits || n >= MAX_TILES_PER_SIDE)
            break;
    }
    for(Tile& tile : tiles)
    {
        if(tile.spots.size() > MAX_SPOTS)
            tile.spots.resize(MAX_SPOTS);
    }
    return tiles;
}

void upload(const unsigned program, const Screen& screen, const Tile& tile)
{
    const auto count = static_cast<GLint>(tile.spots.size());
    glUniform1i(glGetUniformLocation(program, "fvCount"), count);
    if(count == 0)
        return;
    std::vector<GLfloat> a, b;
    a.reserve(tile.spots.size() * 4u);
    b.reserve(tile.spots.size() * 4u);
    for(const Spot* spot : tile.spots)
    {
        a.insert(a.end(), {spot->x + static_cast<float>(screen.mapOffset.x),
                           spot->y + static_cast<float>(screen.mapOffset.y), spot->radius, spot->strength});
        b.insert(b.end(), {static_cast<float>((spot->color >> 16) & 0xFF) / 255.f,
                           static_cast<float>((spot->color >> 8) & 0xFF) / 255.f,
                           static_cast<float>(spot->color & 0xFF) / 255.f, static_cast<float>(spot->kind)});
    }
    glUniform4fv(glGetUniformLocation(program, "fvA"), count, a.data());
    glUniform4fv(glGetUniformLocation(program, "fvB"), count, b.data());
    const Params p = getParams();
    glUniform4f(glGetUniformLocation(program, "fvP"), p.edgePx, p.fill, p.flicker, p.merge);
    glUniform1f(glGetUniformLocation(program, "fvTime"), static_cast<float>(std::fmod(getSeconds(), 1000.0)));
}

} // namespace graphicsMod::farView::overlay
