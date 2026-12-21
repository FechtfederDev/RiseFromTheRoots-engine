// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/wind/ForestWind.h"
#include "RTTR_Assert.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/clouds/CloudShadow.h"
#include "graphicsMod/frame/FrameContext.h"
#include "gameData/MapConsts.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace graphicsMod::forestWind {

namespace {
    constexpr double PI = 3.14159265358979323846;

    /// One of the travelling waves: its turn against the wind, its wavelength in units of the gust distance, its weight
    struct Wave
    {
        float turnDeg, lengthFactor, weight;
    };
    constexpr std::array<Wave, 3> WAVES = {{{0.f, 1.f, 1.f}, {18.f, 0.72f, 0.7f}, {-14.f, 1.4f, 0.8f}}};

    float smoothstep(float a, float b, float x)
    {
        const float t = std::clamp((x - a) / (b - a), 0.f, 1.f);
        return t * t * (3.f - 2.f * t);
    }

    /// Strength of the gusts at a time (0 .. 1)
    float getGust(const PointF& pos, const PointF& mapSize, double seconds, const Params& params)
    {
        // (wave numbers in whole turns over the map: no seam where the map wraps)
        const float lengthPx = 2.f * params.widthNodes * static_cast<float>(TR_W);
        const PointF wind = cloudShadow::WIND_DIRECTION;
        float sum = 0.f, weights = 0.f;
        for(const Wave& wave : WAVES)
        {
            const float turn = wave.turnDeg * static_cast<float>(PI) / 180.f;
            const float dx = wind.x * std::cos(turn) - wind.y * std::sin(turn);
            const float dy = wind.x * std::sin(turn) + wind.y * std::cos(turn);
            const float length = lengthPx * wave.lengthFactor;
            float nx = std::round(mapSize.x / length * dx);
            float ny = std::round(mapSize.y / length * dy);
            // (at least one turn over the map along the way of the wave)
            if(nx == 0.f && ny == 0.f)
            {
                if(std::abs(dx) >= std::abs(dy))
                    nx = dx < 0.f ? -1.f : 1.f;
                else
                    ny = dy < 0.f ? -1.f : 1.f;
            }
            const double kx = 2. * PI * nx / mapSize.x, ky = 2. * PI * ny / mapSize.y;
            // (the wave travels along (kx, ky) at the speed of the gusts)
            const double speedPx = static_cast<double>(params.speedNodesPerSec) * TR_W;
            const double omega = std::sqrt(kx * kx + ky * ky) * speedPx;
            const double phase = kx * pos.x + ky * pos.y - omega * seconds;
            sum += wave.weight * static_cast<float>(std::cos(phase));
            weights += wave.weight;
        }
        return smoothstep(-0.15f, 0.55f, sum / weights);
    }

    float lerp(float a, float b, float t) { return a + (b - a) * t; }
} // namespace

Params getParams()
{
    Params p;
    p.tiltDeg = static_cast<float>(reg::value(reg::Key::wind_forest_tilt_deg));
    p.speedNodesPerSec = static_cast<float>(reg::value(reg::Key::wind_forest_speed_nodes_s));
    p.widthNodes = static_cast<float>(reg::value(reg::Key::wind_forest_width_nodes));
    p.recoil = static_cast<float>(reg::value(reg::Key::wind_forest_recoil_percent)) / 100.f;
    p.brighten = static_cast<float>(reg::value(reg::Key::wind_forest_brighten_percent)) / 100.f;
    return p;
}

bool isOn()
{
    return reg::value(reg::Key::wind_forest) != 0 && !reg::isFailed(reg::Key::wind_forest);
}

PointF getGroundPos(const int nodeX, const int nodeY)
{
    // (odd rows lie half a node to the right)
    return PointF((static_cast<float>(nodeX) + ((nodeY & 1) ? 0.5f : 0.f)) * static_cast<float>(TR_W),
                  static_cast<float>(nodeY) * static_cast<float>(TR_H) * frame::GROUND_Y_SCALE);
}

PointF getGroundSize(const unsigned width, const unsigned height)
{
    return PointF(static_cast<float>(width) * static_cast<float>(TR_W),
                  static_cast<float>(height) * static_cast<float>(TR_H) * frame::GROUND_Y_SCALE);
}

Sway getSway(const PointF& groundPos, const PointF& mapSize, const double seconds, const Params& params)
{
    RTTR_Assert(mapSize.x > 0.f && mapSize.y > 0.f);
    Sway sway;
    sway.gust = getGust(groundPos, mapSize, seconds, params);
    const float before = getGust(groundPos, mapSize, seconds - RECOIL_LAG_S, params);
    sway.lean = sway.gust - params.recoil * before;
    return sway;
}

bool makeStrips(const frame::SpriteArrays& in, const Sway& sway, const Params& params, const float direction,
                Strips& out)
{
    const GLfloat* v = in.vertices;
    // The two long edges of the upright rectangle: cyclic edges whose ends differ in y
    constexpr float EPS = 0.01f;
    int e = -1;
    for(int i = 0; i < 2; i++)
    {
        const GLfloat *a = v + i * 2, *b = v + (i + 1) * 2, *c = v + (i + 2) * 2, *d = v + ((i + 3) % 4) * 2;
        if(std::abs(a[1] - b[1]) > EPS && std::abs(a[0] - b[0]) < EPS && std::abs(c[1] - d[1]) > EPS
           && std::abs(c[0] - d[0]) < EPS && std::abs(a[1] - d[1]) < EPS && std::abs(b[1] - c[1]) < EPS)
        {
            e = i;
            break;
        }
    }
    if(e < 0)
        return false;
    const int ia = e, ib = e + 1, ic = (e + 2) % 4, id = (e + 3) % 4;
    const float top = std::min(v[ia * 2 + 1], v[ib * 2 + 1]);
    const float bottom = std::max(v[ia * 2 + 1], v[ib * 2 + 1]);
    const float height = bottom - top;
    if(height < 1.f)
        return false;
    const float tilt = std::tan(params.tiltDeg * static_cast<float>(PI) / 180.f);
    const float reach = direction * height * tilt * sway.lean;
    const bool light = params.brighten * sway.gust >= MIN_BRIGHT;

    const auto colorAt = [&in](const int idx, const int comp) {
        return static_cast<float>(in.colors ? in.colors[idx * 4 + comp] : in.color[static_cast<size_t>(comp)]);
    };
    out.vertices.clear();
    out.texCoords.clear();
    out.colors.clear();
    out.lightColors.clear();
    out.numVertices = 0;
    // The corners of the strip boundary k: on the edge a -> b and on the edge d -> c
    const auto point = [&](const int from, const int to, const float t) {
        const float y = lerp(v[from * 2 + 1], v[to * 2 + 1], t);
        const float h = std::clamp((bottom - y) / height, 0.f, 1.f);
        const float dx = reach * std::pow(h, HEIGHT_EXPONENT);
        out.vertices.push_back(lerp(v[from * 2], v[to * 2], t) + dx);
        out.vertices.push_back(y);
        out.texCoords.push_back(lerp(in.texCoords[from * 2], in.texCoords[to * 2], t));
        out.texCoords.push_back(lerp(in.texCoords[from * 2 + 1], in.texCoords[to * 2 + 1], t));
        for(int comp = 0; comp < 4; comp++)
            out.colors.push_back(static_cast<GLubyte>(std::lround(lerp(colorAt(from, comp), colorAt(to, comp), t))));
        if(light)
        {
            out.lightColors.insert(out.lightColors.end(), {TINT[0], TINT[1], TINT[2]});
            out.lightColors.push_back(
              static_cast<GLubyte>(std::lround(255.f * std::clamp(params.brighten * sway.gust * h, 0.f, 1.f))));
        }
    };
    for(unsigned k = 0; k < NUM_STRIPS; k++)
    {
        const float t0 = static_cast<float>(k) / NUM_STRIPS, t1 = static_cast<float>(k + 1) / NUM_STRIPS;
        point(ia, ib, t0);
        point(ia, ib, t1);
        point(id, ic, t1);
        point(id, ic, t0);
        out.numVertices += 4;
    }
    return true;
}

namespace {
    std::optional<Sway> current;
}

TreeScope::TreeScope(const int nodeX, const int nodeY, const unsigned mapWidth, const unsigned mapHeight)
    : prev_(current)
{
    current.reset();
    if(!isOn() || mapWidth == 0 || mapHeight == 0)
        return;
    current =
      getSway(getGroundPos(nodeX, nodeY), getGroundSize(mapWidth, mapHeight), cloudShadow::getSeconds(), getParams());
}

TreeScope::~TreeScope()
{
    current = prev_;
}

const std::optional<Sway>& currentSway()
{
    return current;
}

bool shear(const frame::SpriteArrays& in, const GLsizei numVertices, Strips& out)
{
    if(!current || numVertices != 4 || !in.vertices || !in.texCoords)
        return false;
    // (a gust and a lean that do not show: the sprite as it is)
    const Params params = getParams();
    if(std::abs(current->lean) * params.tiltDeg < 0.02f && params.brighten * current->gust < MIN_BRIGHT)
        return false;
    // The wind blows towards the left on the screen (cloudShadow::WIND_DIRECTION)
    return makeStrips(in, *current, params, cloudShadow::WIND_DIRECTION.x < 0.f ? -1.f : 1.f, out);
}

} // namespace graphicsMod::forestWind
