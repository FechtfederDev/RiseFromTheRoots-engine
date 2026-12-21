// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Part waves of the family water (water/waves.glsl, waterSurface::PART_WAVES): the switch water_waves, wave trains and
// the swell of the open sea, their wave vectors, phases and drift. No GL.

#include "graphicsMod/Register.h"
#include "graphicsMod/WaterSurface.h"
#include "graphicsMod/core/MathHelpers.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace graphicsMod::waterSurface {
namespace reg = graphicsMod::reg;

namespace {
    // Wave trains: crests of a wave of TRAIN_WAVE_PX ground pixels running in TRAIN_DIR at TRAIN_SPEED, the noise
    // placing them drifts at half that speed (wave groups travel at half the speed of the crests) plus a slower layer
    // across it, so trains come and go
    constexpr float TRAIN_WAVE_PX = 64.f;
    // (along the light from the front left, so the slopes of the crests show in the shading)
    constexpr std::array<float, 2> TRAIN_DIR = {{-0.75f, 0.66f}};
    constexpr double TRAIN_SPEED = 16.; // ground pixels per second
    const std::array<WaveLayer, NUM_TRAIN_LAYERS> TRAIN_LAYERS = {{
      {380.f, {{-6.f, 5.3f}}, {{1.f, 2.f}}},
      {200.f, {{3.f, 5.f}}, {{-1.f, 2.f}}},
    }};

    // Swell of the open sea (water_waves SWELL_WAVES): wave length in ground pixels and angle to TRAIN_DIR in degrees
    // of each wave; they run at the speed of deep water (with the root of the length), SWELL_SPEED for the first
    struct SwellWave
    {
        float lengthPx, angleDeg;
    };
    constexpr std::array<SwellWave, NUM_SWELL_WAVES> SWELL_SET = {
      {{176.f, 0.f}, {123.f, 23.f}, {91.f, -19.f}, {67.f, 41.f}}};
    constexpr double SWELL_SPEED = 11.; // ground pixels per second
} // namespace

static_assert(static_cast<int>(MAX_WAVES) == reg::entry(reg::Key::water_waves).maxValue);
void setWaves(unsigned waves)
{
    reg::set(reg::Key::water_waves, static_cast<int>(std::min(waves, MAX_WAVES)));
}

unsigned getWaves()
{
    return static_cast<unsigned>(reg::value(reg::Key::water_waves));
}

const std::array<WaveLayer, NUM_TRAIN_LAYERS>& getTrainLayers()
{
    return TRAIN_LAYERS;
}

std::array<float, 2> getTrainK(const std::array<float, 2>& periodPx)
{
    std::array<float, 2> k;
    for(unsigned i = 0; i < 2; i++)
    {
        // Whole number of waves across the map along each axis
        const float waves = std::round(periodPx[i] * TRAIN_DIR[i] / TRAIN_WAVE_PX);
        k[i] = static_cast<float>(math::TWO_PI) * waves / periodPx[i];
    }
    if(k[0] == 0.f && k[1] == 0.f)
        k[0] = static_cast<float>(math::TWO_PI) / periodPx[0];
    return k;
}

std::array<float, 2> getWaveDirection()
{
    const float len = std::sqrt(TRAIN_DIR[0] * TRAIN_DIR[0] + TRAIN_DIR[1] * TRAIN_DIR[1]);
    return {{TRAIN_DIR[0] / len, TRAIN_DIR[1] / len}};
}

std::array<float, 2 * NUM_SWELL_WAVES> getSwellK(const std::array<float, 2>& periodPx)
{
    std::array<float, 2 * NUM_SWELL_WAVES> k;
    const double len = std::sqrt(static_cast<double>(TRAIN_DIR[0]) * TRAIN_DIR[0] + TRAIN_DIR[1] * TRAIN_DIR[1]);
    for(unsigned w = 0; w < NUM_SWELL_WAVES; w++)
    {
        const double a = SWELL_SET[w].angleDeg * math::TWO_PI / 360.;
        const std::array<double, 2> dir = {{(TRAIN_DIR[0] * std::cos(a) - TRAIN_DIR[1] * std::sin(a)) / len,
                                            (TRAIN_DIR[0] * std::sin(a) + TRAIN_DIR[1] * std::cos(a)) / len}};
        for(unsigned i = 0; i < 2; i++)
        {
            // Whole number of waves across the map along each axis
            const double waves = std::round(periodPx[i] * dir[i] / SWELL_SET[w].lengthPx);
            k[2 * w + i] = static_cast<float>(math::TWO_PI * waves / periodPx[i]);
        }
        if(k[2 * w] == 0.f && k[2 * w + 1] == 0.f)
            k[2 * w] = static_cast<float>(math::TWO_PI) / periodPx[0];
    }
    return k;
}

std::array<float, NUM_SWELL_WAVES> getSwellPhases(const std::array<float, 2 * NUM_SWELL_WAVES>& swellK, double seconds)
{
    std::array<float, NUM_SWELL_WAVES> phases;
    for(unsigned w = 0; w < NUM_SWELL_WAVES; w++)
    {
        const double k = std::sqrt(static_cast<double>(swellK[2 * w]) * swellK[2 * w]
                                   + static_cast<double>(swellK[2 * w + 1]) * swellK[2 * w + 1]);
        const double speed = SWELL_SPEED * std::sqrt(SWELL_SET[w].lengthPx / SWELL_SET[0].lengthPx);
        double phase = std::fmod(seconds * speed * k, math::TWO_PI);
        if(phase < 0)
            phase += math::TWO_PI;
        phases[w] = static_cast<float>(phase);
    }
    return phases;
}

namespace {
    /// Drift of the whitecaps on one axis: unwrapped and kept within the map
    struct SwellDrift
    {
        double unwrapped, wrapped;
    };
    SwellDrift getSwellDrift(const std::array<float, 2>& periodPx, double seconds, unsigned axis)
    {
        const double len = std::sqrt(static_cast<double>(TRAIN_DIR[0]) * TRAIN_DIR[0] + TRAIN_DIR[1] * TRAIN_DIR[1]);
        const double unwrapped = seconds * SWELL_SPEED * TRAIN_DIR[axis] / len;
        double d = std::fmod(unwrapped, static_cast<double>(periodPx[axis]));
        if(d < 0)
            d += periodPx[axis];
        return {unwrapped, d};
    }
} // namespace

std::array<float, 2> getSwellDrift(const std::array<float, 2>& periodPx, double seconds)
{
    std::array<float, 2> drift;
    for(unsigned i = 0; i < 2; i++)
        drift[i] = static_cast<float>(getSwellDrift(periodPx, seconds, i).wrapped);
    return drift;
}

std::array<float, 2> getSwellCapShift(const std::array<float, 2 * NUM_SWELL_WAVES>& swellK,
                                      const std::array<float, 2>& periodPx, double seconds)
{
    // Whole maps the drift was wrapped by (the shader sees ground - wrapped drift, the foam should follow ground -
    // unwrapped drift): wrapped - unwrapped, counted from its first round across the map (where the drift runs
    // backwards, getSwellDrift wraps it right after the start: one map)
    std::array<double, 2> jump;
    for(unsigned i = 0; i < 2; i++)
    {
        const SwellDrift d = getSwellDrift(periodPx, seconds, i);
        const double first = TRAIN_DIR[i] < 0 ? periodPx[i] : 0.;
        jump[i] = std::round((d.wrapped - d.unwrapped) / periodPx[i]) * periodPx[i] - first;
    }
    // Stretched as in the shader (swellCapFoam: q = p + dir * dot(p, dir) * (SWELL_CAP_STRETCH - 1), dir the mean
    // direction of the swell): the jump of p stretched, given back to q; q then moves on steadily up to whole maps,
    // and the foam wraps with the map
    std::array<double, 2> dir = {{0., 0.}};
    for(unsigned w = 0; w < NUM_SWELL_WAVES; w++)
    {
        dir[0] += swellK[2 * w];
        dir[1] += swellK[2 * w + 1];
    }
    const double len = std::hypot(dir[0], dir[1]);
    const double along = len > 0 ? (dir[0] * jump[0] + dir[1] * jump[1]) / (len * len) : 0.;
    std::array<float, 2> shift;
    for(unsigned i = 0; i < 2; i++)
    {
        // (0 exactly in the first round across the map: the foam as before)
        double s = std::fmod(jump[i] + dir[i] * along * (SWELL_CAP_STRETCH - 1.), static_cast<double>(periodPx[i]));
        if(s < 0)
            s += periodPx[i];
        shift[i] = static_cast<float>(s + 0.);
    }
    return shift;
}

float getTrainPhase(const std::array<float, 2>& trainK, double seconds)
{
    const double k = std::sqrt(static_cast<double>(trainK[0]) * trainK[0] + static_cast<double>(trainK[1]) * trainK[1]);
    double phase = std::fmod(seconds * TRAIN_SPEED * k, math::TWO_PI);
    if(phase < 0)
        phase += math::TWO_PI;
    return static_cast<float>(phase);
}

} // namespace graphicsMod::waterSurface
