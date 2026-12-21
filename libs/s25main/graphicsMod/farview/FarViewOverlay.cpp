// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewOverlay.h"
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
    if(spots().size() < MAX_SPOTS)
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

void upload(const unsigned program, const DrawPoint& mapOffset)
{
    const auto count = static_cast<GLint>(spots().size());
    glUniform1i(glGetUniformLocation(program, "fvCount"), count);
    if(count == 0)
        return;
    std::vector<GLfloat> a, b;
    for(const Spot& spot : spots())
    {
        a.insert(a.end(), {spot.x + static_cast<float>(mapOffset.x), spot.y + static_cast<float>(mapOffset.y),
                           spot.radius, spot.strength});
        b.insert(b.end(), {static_cast<float>((spot.color >> 16) & 0xFF) / 255.f,
                           static_cast<float>((spot.color >> 8) & 0xFF) / 255.f,
                           static_cast<float>(spot.color & 0xFF) / 255.f, static_cast<float>(spot.kind)});
    }
    glUniform4fv(glGetUniformLocation(program, "fvA"), count, a.data());
    glUniform4fv(glGetUniformLocation(program, "fvB"), count, b.data());
    const Params p = getParams();
    glUniform4f(glGetUniformLocation(program, "fvP"), p.edgePx, p.fill, p.flicker, p.merge);
    glUniform1f(glGetUniformLocation(program, "fvTime"), static_cast<float>(std::fmod(getSeconds(), 1000.0)));
}

} // namespace graphicsMod::farView::overlay
