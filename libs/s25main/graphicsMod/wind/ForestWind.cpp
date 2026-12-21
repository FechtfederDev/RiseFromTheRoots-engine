// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/wind/ForestWind.h"
#include "RTTR_Assert.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/DevConfig.h"
#include "graphicsMod/frame/FrameContext.h"
#include "gameData/MapConsts.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>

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
        const PointF wind = frame::WIND_DIRECTION;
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

    /// Number 0 .. 1 of a slot (mixing of the bits, same on every machine)
    float slotRandom(const std::int64_t slot, const unsigned seed)
    {
        std::uint64_t z = static_cast<std::uint64_t>(slot) * 0x9E3779B97F4A7C15ULL + seed;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        z ^= z >> 31;
        return static_cast<float>(z >> 40) / static_cast<float>(1u << 24);
    }

    float lerp(float a, float b, float t) { return a + (b - a) * t; }
} // namespace

float getEnvelope(const double seconds, const float gapSeconds, const unsigned seed)
{
    if(gapSeconds <= 0.f)
        return 1.f;
    const double gap = gapSeconds;
    const auto slot = static_cast<std::int64_t>(std::floor(seconds / gap));
    // The fronts that may still run: those of this slot and of the slots before it as far as a front lasts
    const auto back = static_cast<std::int64_t>(std::ceil(GUST_DURATION_S / gap));
    float env = 0.f;
    for(std::int64_t s = slot; s >= slot - back; s--)
    {
        const double start = (static_cast<double>(s) + 0.25 + 0.5 * slotRandom(s, seed)) * gap;
        const double x = seconds - start;
        if(x < 0. || x > GUST_DURATION_S)
            continue;
        env =
          std::max(env, smoothstep(0.f, static_cast<float>(GUST_FADE_S), static_cast<float>(x))
                          * smoothstep(0.f, static_cast<float>(GUST_FADE_S), static_cast<float>(GUST_DURATION_S - x)));
    }
    return env;
}

unsigned getSeed()
{
    if(devConfig::isReproducible())
        return 0x5EED5EEDu;
    static const unsigned seed = static_cast<unsigned>(
      std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count());
    return seed;
}

Params getParams()
{
    Params p;
    p.tiltDeg = static_cast<float>(reg::value(reg::Key::wind_forest_tilt_deg));
    p.speedNodesPerSec = static_cast<float>(reg::value(reg::Key::wind_forest_speed_nodes_s));
    p.widthNodes = static_cast<float>(reg::value(reg::Key::wind_forest_width_nodes));
    p.recoil = static_cast<float>(reg::value(reg::Key::wind_forest_recoil_percent)) / 100.f;
    p.brighten = static_cast<float>(reg::value(reg::Key::wind_forest_brighten_percent)) / 100.f;
    p.gapSeconds = static_cast<float>(reg::value(reg::Key::wind_forest_gust_gap_s));
    p.trunkShare = static_cast<float>(reg::value(reg::Key::wind_forest_trunk_percent)) / 100.f;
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
    // (between the fronts: calm, and the field is not even computed; the envelope is the same for all trees of a frame)
    static double lastSeconds[2] = {-1., -1.};
    static float lastGap[2] = {-1.f, -1.f}, lastEnv[2] = {0.f, 0.f};
    static unsigned lastSeed[2] = {0, 0};
    const auto envelope = [&](const int i, const double t) {
        const unsigned seed = getSeed();
        if(lastSeconds[i] != t || lastGap[i] != params.gapSeconds || lastSeed[i] != seed)
        {
            lastSeconds[i] = t;
            lastGap[i] = params.gapSeconds;
            lastSeed[i] = seed;
            lastEnv[i] = getEnvelope(t, params.gapSeconds, seed);
        }
        return lastEnv[i];
    };
    const float envNow = envelope(0, seconds);
    const float envBefore = envelope(1, seconds - RECOIL_LAG_S);
    if(envNow <= 0.f && envBefore <= 0.f)
        return sway;
    sway.gust = envNow > 0.f ? envNow * getGust(groundPos, mapSize, seconds, params) : 0.f;
    const float before =
      envBefore > 0.f ? envBefore * getGust(groundPos, mapSize, seconds - RECOIL_LAG_S, params) : 0.f;
    sway.lean = sway.gust - params.recoil * before;
    return sway;
}

float getCrownShare(const float heightShare, const float trunkShare)
{
    const float trunk = std::clamp(trunkShare, 0.f, MAX_TRUNK_SHARE);
    return std::clamp((heightShare - trunk) / (1.f - trunk), 0.f, 1.f);
}

float getBend(const float heightShare, const float trunkShare)
{
    return std::pow(getCrownShare(heightShare, trunkShare), HEIGHT_EXPONENT);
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
    const float trunk = std::clamp(params.trunkShare, 0.f, MAX_TRUNK_SHARE);
    const float tilt = std::tan(params.tiltDeg * static_cast<float>(PI) / 180.f);
    // (the crown leans by the lean: its top moves by the height of the crown times the tangent)
    const float reach = direction * height * (1.f - trunk) * tilt * sway.lean;
    const bool light = params.brighten * sway.gust >= MIN_BRIGHT;

    const auto colorAt = [&in](const int idx, const int comp) {
        return static_cast<float>(in.colors ? in.colors[idx * 4 + comp] : in.color[static_cast<size_t>(comp)]);
    };
    out.vertices.clear();
    out.texCoords.clear();
    out.colors.clear();
    out.lightColors.clear();
    out.numVertices = 0;
    // The corners of a strip boundary at the height h above the foot (share of the height): on the edge a -> b and on
    // the edge d -> c, which run the same way
    const bool isFromFoot = v[ia * 2 + 1] > v[ib * 2 + 1];
    const auto point = [&](const int from, const int to, const float h) {
        const float t = isFromFoot ? h : 1.f - h;
        const float y = lerp(v[from * 2 + 1], v[to * 2 + 1], t);
        const float dx = reach * getBend(h, trunk);
        out.vertices.push_back(lerp(v[from * 2], v[to * 2], t) + dx);
        out.vertices.push_back(y);
        out.texCoords.push_back(lerp(in.texCoords[from * 2], in.texCoords[to * 2], t));
        out.texCoords.push_back(lerp(in.texCoords[from * 2 + 1], in.texCoords[to * 2 + 1], t));
        for(int comp = 0; comp < 4; comp++)
            out.colors.push_back(static_cast<GLubyte>(std::lround(lerp(colorAt(from, comp), colorAt(to, comp), t))));
        if(light)
        {
            // The brightening in the colour, the alpha that of the body: the light covers the pixels of the body and
            // no others, also under the alpha test of the cast shadows (a sprite drawn translucent, e.g. the frame the
            // smooth sway blends in, lets its light fade in with it)
            const float brightening = std::clamp(params.brighten * sway.gust * getCrownShare(h, trunk), 0.f, 1.f);
            for(const GLubyte tint : TINT)
                out.lightColors.push_back(static_cast<GLubyte>(std::lround(static_cast<float>(tint) * brightening)));
            out.lightColors.push_back(out.colors.back());
        }
    };
    // The boundaries of the strips from the foot up: the trunk in one, the crown in equal strips
    std::array<float, NUM_CROWN_STRIPS + 2> rows{};
    unsigned numRows = 0;
    if(trunk > 0.f)
        rows[numRows++] = 0.f;
    for(unsigned k = 0; k <= NUM_CROWN_STRIPS; k++)
        rows[numRows++] = trunk + (1.f - trunk) * static_cast<float>(k) / NUM_CROWN_STRIPS;
    for(unsigned k = 0; k + 1 < numRows; k++)
    {
        // (each strip runs around the same way as the quad: first its boundary nearer to the corner a)
        const float nearA = isFromFoot ? rows[k] : rows[k + 1];
        const float farA = isFromFoot ? rows[k + 1] : rows[k];
        point(ia, ib, nearA);
        point(ia, ib, farA);
        point(id, ic, farA);
        point(id, ic, nearA);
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
      getSway(getGroundPos(nodeX, nodeY), getGroundSize(mapWidth, mapHeight), frame::getWindSeconds(), getParams());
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
    // The wind blows towards the left on the screen (frame::WIND_DIRECTION)
    return makeStrips(in, *current, params, std::copysign(1.f, frame::WIND_DIRECTION.x), out);
}

} // namespace graphicsMod::forestWind
