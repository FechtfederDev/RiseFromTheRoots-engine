// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/wind/ForestWind.h"
#include "RTTR_Assert.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/DevConfig.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/frame/FrameContext.h"
#include "gameData/MapConsts.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>

namespace graphicsMod::forestWind {

namespace {
    /// One of the travelling waves: its turn against the wind, its wavelength in units of the gust distance, its weight
    struct WaveShape
    {
        float turnDeg, lengthFactor, weight;
    };
    constexpr std::array<WaveShape, 3> WAVES = {{{0.f, 1.f, 1.f}, {18.f, 0.72f, 0.7f}, {-14.f, 1.4f, 0.8f}}};
    /// Sum of the waves in units of their weights from which a gust begins, and from which it blows in full
    constexpr float GUST_FROM = -0.15f, GUST_FULL = 0.55f;

    float toRadians(const float degrees) { return degrees * math::PI / 180.f; }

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
    GLubyte toByte(const float value) { return static_cast<GLubyte>(std::lround(value)); }

    /// The wind of the image being drawn
    std::optional<Field> imageField;
    /// The sway of the tree being drawn
    std::optional<Sway> current;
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
        constexpr auto fade = static_cast<float>(GUST_FADE_S);
        env = std::max(env, math::smoothstep(0.f, fade, static_cast<float>(x))
                              * math::smoothstep(0.f, fade, static_cast<float>(GUST_DURATION_S - x)));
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

Field::Field(const PointF& mapSize, const double seconds, const Params& params)
    : params_(params), waves_{}, envelopeNow_(getEnvelope(seconds, params.gapSeconds, getSeed())),
      envelopeBefore_(getEnvelope(seconds - RECOIL_LAG_S, params.gapSeconds, getSeed()))
{
    static_assert(WAVES.size() == NUM_WAVES);
    RTTR_Assert(mapSize.x > 0.f && mapSize.y > 0.f);
    const float lengthPx = 2.f * params.widthNodes * static_cast<float>(TR_W);
    const double speedPx = static_cast<double>(params.speedNodesPerSec) * TR_W;
    const PointF wind = frame::WIND_DIRECTION;
    for(unsigned i = 0; i < NUM_WAVES; i++)
    {
        const float turn = toRadians(WAVES[i].turnDeg);
        const float dx = wind.x * std::cos(turn) - wind.y * std::sin(turn);
        const float dy = wind.x * std::sin(turn) + wind.y * std::cos(turn);
        const float length = lengthPx * WAVES[i].lengthFactor;
        // (wave numbers in whole turns over the map: no seam where the map wraps)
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
        const double kx = math::TWO_PI * nx / mapSize.x, ky = math::TWO_PI * ny / mapSize.y;
        // (the wave travels along (kx, ky) at the speed of the gusts)
        const double omega = std::sqrt(kx * kx + ky * ky) * speedPx;
        const auto phaseAt = [omega](const double t) {
            return static_cast<float>(std::fmod(-omega * t, math::TWO_PI));
        };
        waves_[i] =
          Wave{static_cast<float>(kx), static_cast<float>(ky), phaseAt(seconds), phaseAt(seconds - RECOIL_LAG_S)};
    }
}

float Field::getGust(const PointF& groundPos, float Wave::*const phase) const
{
    float sum = 0.f, weights = 0.f;
    for(unsigned i = 0; i < NUM_WAVES; i++)
    {
        const Wave& wave = waves_[i];
        sum += WAVES[i].weight * std::cos(wave.kx * groundPos.x + wave.ky * groundPos.y + wave.*phase);
        weights += WAVES[i].weight;
    }
    return math::smoothstep(GUST_FROM, GUST_FULL, sum / weights);
}

Sway Field::getSway(const PointF& groundPos) const
{
    Sway sway;
    if(envelopeNow_ > 0.f)
        sway.gust = envelopeNow_ * getGust(groundPos, &Wave::phaseNow);
    const float before = envelopeBefore_ > 0.f ? envelopeBefore_ * getGust(groundPos, &Wave::phaseBefore) : 0.f;
    sway.lean = sway.gust - params_.recoil * before;
    return sway;
}

float getCrownShare(const float heightShare, const float trunkShare)
{
    const float trunk = std::clamp(trunkShare, 0.f, MAX_TRUNK_SHARE);
    return std::clamp((heightShare - trunk) / (1.f - trunk), 0.f, 1.f);
}

float getBend(const float heightShare, const float trunkShare)
{
    const float share = getCrownShare(heightShare, trunkShare);
    return share * share;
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
    // (the crown leans by the lean: its top moves by the height of the crown times the tangent)
    const float reach = direction * height * (1.f - trunk) * std::tan(toRadians(params.tiltDeg)) * sway.lean;
    const float brightening = params.brighten * sway.gust;
    const bool hasLight = brightening > 0.f;

    // The boundaries of the strips from the foot up: the trunk in one, the crown in equal strips
    struct Row
    {
        /// Share of the way from the corner a to b, move to the side
        float along, move;
        std::array<GLubyte, 3> light;
    };
    std::array<Row, NUM_CROWN_STRIPS + 2> rows{};
    const bool isFromFoot = v[ia * 2 + 1] > v[ib * 2 + 1];
    unsigned numRows = 0;
    const auto addRow = [&](const float h) {
        Row& row = rows[numRows++];
        row.along = isFromFoot ? h : 1.f - h;
        row.move = reach * getBend(h, trunk);
        // The brightening in the color, the alpha that of the body: the light covers the pixels of the body and no
        // others, also under the alpha test of the cast shadows (a sprite drawn translucent, e.g. the frame the
        // smooth sway blends in, lets its light fade in with it)
        const float light = std::clamp(brightening * getCrownShare(h, trunk), 0.f, 1.f);
        for(unsigned c = 0; c < TINT.size(); c++)
            row.light[c] = toByte(static_cast<float>(TINT[c]) * light);
    };
    if(trunk > 0.f)
        addRow(0.f);
    for(unsigned k = 0; k <= NUM_CROWN_STRIPS; k++)
        addRow(trunk + (1.f - trunk) * static_cast<float>(k) / NUM_CROWN_STRIPS);

    out.numVertices = 4 * (numRows - 1);
    out.vertices.clear();
    out.texCoords.clear();
    out.colors.clear();
    out.lightColors.clear();
    // The corner of a strip on the edge of the quad from one of its corners to the other (a -> b and d -> c run the
    // same way)
    const auto point = [&](const int from, const int to, const Row& row) {
        const float t = row.along;
        out.vertices.push_back(lerp(v[from * 2], v[to * 2], t) + row.move);
        out.vertices.push_back(lerp(v[from * 2 + 1], v[to * 2 + 1], t));
        out.texCoords.push_back(lerp(in.texCoords[from * 2], in.texCoords[to * 2], t));
        out.texCoords.push_back(lerp(in.texCoords[from * 2 + 1], in.texCoords[to * 2 + 1], t));
        if(in.colors)
        {
            for(int c = 0; c < 4; c++)
                out.colors.push_back(toByte(lerp(in.colors[from * 4 + c], in.colors[to * 4 + c], t)));
        }
        if(hasLight)
        {
            out.lightColors.insert(out.lightColors.end(), row.light.begin(), row.light.end());
            out.lightColors.push_back(in.colors ? out.colors.back() : in.color[3]);
        }
    };
    for(unsigned k = 0; k + 1 < numRows; k++)
    {
        // (each strip runs around the same way as the quad: first its boundary nearer to the corner a)
        const Row& nearA = isFromFoot ? rows[k] : rows[k + 1];
        const Row& farA = isFromFoot ? rows[k + 1] : rows[k];
        point(ia, ib, nearA);
        point(ia, ib, farA);
        point(id, ic, farA);
        point(id, ic, nearA);
    }
    return true;
}

void beginImage(const bool isHdShown, const unsigned mapWidth, const unsigned mapHeight)
{
    imageField.reset();
    if(!isHdShown || !isOn())
        return;
    RTTR_Assert(mapWidth > 0 && mapHeight > 0);
    imageField.emplace(getGroundSize(mapWidth, mapHeight), frame::getWindSeconds(), getParams());
    if(imageField->isCalm())
        imageField.reset();
}

TreeScope::TreeScope(const int nodeX, const int nodeY) : prev_(current)
{
    current.reset();
    if(imageField)
        current = imageField->getSway(getGroundPos(nodeX, nodeY));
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
    if(!current || !imageField || numVertices != 4 || !in.vertices || !in.texCoords)
        return false;
    // (the sprite as it is only outside of a gust, not where the crown swings back through the upright: its edges
    // would be hard for one image)
    if(current->gust == 0.f && current->lean == 0.f)
        return false;
    // The wind blows towards the right on the screen (frame::WIND_DIRECTION)
    return makeStrips(in, *current, imageField->getParams(), std::copysign(1.f, frame::WIND_DIRECTION.x), out);
}

} // namespace graphicsMod::forestWind
