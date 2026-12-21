// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ChronicleEffects.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/ui/UiPainter.h"
#include "gameData/BuildingProperties.h"
#include "gameData/MapConsts.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace graphicsMod::chronicleEffects {

namespace tok = uiTokens;
using chronicle::Chronicle;

namespace {
    /// Beam of light: its height and its width at the top and the foot in pixels of the world, the glow at the foot
    /// and the warm colour of a lamp
    constexpr float BEAM_HEIGHT = 150.f;
    constexpr float BEAM_TOP_WIDTH = 8.f;
    constexpr float BEAM_FOOT_WIDTH = 44.f;
    constexpr float BEAM_FOOT_ABOVE_NODE = 8.f;
    constexpr float GLOW_RADIUS = 40.f;
    constexpr tok::Rgba LIGHT(0xf0, 0xb8, 0x6a, 0xe0);
    /// Flags at most this many nodes apart are joined by threads (further ones would seem to change the net of the
    /// roads), each flag to at most this many neighbours, each pair by this many strands
    constexpr float THREAD_REACH_NODES = 3.5f;
    constexpr unsigned THREADS_PER_FLAG = 4;
    constexpr unsigned STRANDS_PER_PAIR = 3;
    /// A strand comes and goes: its life lasts between these many seconds, it shows for this part of it
    constexpr float STRAND_LIFE_MIN = 4.f;
    constexpr float STRAND_LIFE_SPREAD = 5.f;
    constexpr float STRAND_SHOWN = 0.6f;
    /// Points along a thread, how far its middle swings sideways (pixels of the world) and how fast
    constexpr unsigned THREAD_POINTS = 14;
    constexpr float THREAD_SWING = 9.f;
    constexpr float THREAD_SWING_SPEED = 0.7f;
    /// The light wandering along a thread: its length in parts of the thread, how long it takes along it, how much
    /// brighter it is
    constexpr float THREAD_LIGHT_LENGTH = 0.3f;
    constexpr float THREAD_LIGHT_PERIOD = 3.5f;
    constexpr float THREAD_LIGHT_GAIN = 1.5f;
    /// Width of a thread in its middle (pixels of the world) and at least (screen pixels; thinner ones fade)
    constexpr float THREAD_WIDTH = 0.8f;
    constexpr float THREAD_MIN_WIDTH = 0.35f;

    /// The consecration of a finished building, all sizes in pixels of the world: the glory of fine rays around it
    /// (number, inner radius, length of the long and the short ones), the rings running out of it and the embers
    /// rising in the beam
    constexpr float GLORY_HEIGHT = 30.f;
    constexpr unsigned GLORY_RAYS = 32;
    constexpr float GLORY_INNER = 38.f;
    constexpr float GLORY_LONG = 70.f;
    constexpr float GLORY_SHORT = 34.f;
    constexpr float GLORY_TURN = 0.25f;
    constexpr float RAY_WIDTH = 1.4f;
    constexpr unsigned RINGS = 2;
    constexpr float RING_DELAY = 0.18f;
    constexpr float RING_RADIUS = 120.f;
    constexpr unsigned RING_POINTS = 48;
    constexpr float RING_WIDTH = 1.2f;
    constexpr unsigned EMBERS = 9;
    constexpr float EMBER_RISE = 130.f;
    constexpr float EMBER_DRIFT = 16.f;
    constexpr float EMBER_RADIUS = 7.f;
    /// The rays shoot out within this part of the light and fade from this part on, the long and the short ones in
    /// turn; they are flattened like the map, a little less than the rings, and shine at this share of the light
    constexpr float GLORY_GROW_END = 0.25f;
    constexpr float GLORY_FADE_START = 0.35f;
    constexpr float GLORY_FLATTEN = 0.8f;
    constexpr float RAY_ALPHA = 0.8f;
    /// Height of a ring to its width (the flattening of the map) and its opacity at its start
    constexpr float RING_FLATTEN = 0.55f;
    constexpr float RING_ALPHA = 0.9f;
    /// An ember starts within this part of the light and lives the rest of it; it sways this many radians per life
    /// and is spread this far sideways (pixels of the world), its bright core has this radius on the screen (pixels)
    constexpr float EMBER_START_SPREAD = 0.5f;
    constexpr float EMBER_LIFE = 1.f - EMBER_START_SPREAD;
    constexpr float EMBER_SWAY = 5.f;
    constexpr float EMBER_SPREAD = 20.f;
    constexpr float EMBER_CORE_RADIUS = 1.5f;
    /// Opacity of the beam at its foot to the strength of the light
    constexpr float BEAM_ALPHA = 0.75f;
    /// Factors of the hashes that give each strand and each ember its own seed (any values that do not repeat)
    constexpr float STRAND_PHASE_SALT = 7.13f;
    constexpr float STRAND_SEED_SALT_X = 131.f;
    constexpr float STRAND_SEED_SALT_Y = 5.3f;
    constexpr float STRAND_LIFE_SALT_X = 53.f;
    constexpr float STRAND_LIFE_SALT_Y = 1.7f;
    constexpr float EMBER_SEED_SALT_X = 97.f;
    constexpr float EMBER_SEED_SALT_Y = 3.7f;

    unsigned getKey(MapPoint pt) { return (static_cast<unsigned>(pt.y) << 16u) | pt.x; }

    std::vector<unsigned> getSortedKeys(const std::vector<MapPoint>& points)
    {
        std::vector<unsigned> keys;
        keys.reserve(points.size());
        for(const MapPoint pt : points)
            keys.push_back(getKey(pt));
        std::sort(keys.begin(), keys.end());
        return keys;
    }

    bool contains(const std::vector<unsigned>& sortedKeys, MapPoint pt)
    {
        return std::binary_search(sortedKeys.begin(), sortedKeys.end(), getKey(pt));
    }

    bool isPlaced(const chronicle::Flag& flag, float gf)
    {
        return static_cast<float>(flag.placedGf) <= gf
               && (flag.goneGf == chronicle::NEVER || gf < static_cast<float>(flag.goneGf));
    }

    /// A strand of a thread at a time: its opacity and the number of its life
    struct StrandPhase
    {
        float alpha;
        float life;
    };

    /// The strand of a seed at a time: it fades in and out once per life, a life of its own length
    StrandPhase getStrandPhase(float seed, float seconds)
    {
        const float period = STRAND_LIFE_MIN + (STRAND_LIFE_SPREAD * seed);
        const float age = (seconds / period) + math::fract(seed * STRAND_PHASE_SALT);
        const float life = std::floor(age);
        const float shown = math::fract(age) / STRAND_SHOWN;
        if(shown >= 1.f)
            return StrandPhase{0.f, life};
        const float s = std::sin(math::PI * shown);
        return StrandPhase{s * s, life};
    }

    /// The consecration of a building finished a part t (0..1) of the light ago around its middle and its foot on the
    /// desktop: a glory of fine rays that grows out and turns a little, two thin rings running out and embers rising
    void drawConsecration(const chronicle::Building& b, float t, PointF middle, PointF foot, float size, float alpha,
                          float scale)
    {
        const float seed = math::hashCell(static_cast<float>(b.pos.x), static_cast<float>(b.pos.y));
        const float grow = math::smoothstep(0.f, GLORY_GROW_END, t);
        const float fade = 1.f - math::smoothstep(GLORY_FADE_START, 1.f, t);
        const float turn = (GLORY_TURN * t) + (seed * (2.f * math::PI));
        for(unsigned i = 0; i < GLORY_RAYS; ++i)
        {
            const float angle = turn + ((2.f * math::PI) * static_cast<float>(i) / static_cast<float>(GLORY_RAYS));
            const float length = ((i % 2u) == 0u ? GLORY_LONG : GLORY_SHORT) * grow;
            const PointF dir(std::cos(angle), std::sin(angle) * GLORY_FLATTEN);
            const PointF from = middle + (dir * (GLORY_INNER * size));
            const PointF to = middle + (dir * ((GLORY_INNER + length) * size));
            const float width = RAY_WIDTH * size;
            uiPainter::taperedLine({from, (from + to) * 0.5f, to}, {width, width, 0.f},
                                   tok::withAlpha(LIGHT, alpha * fade * RAY_ALPHA), scale);
        }
        // Rings like ripples, flattened like the map
        for(unsigned r = 0; r < RINGS; ++r)
        {
            const float rt = (t - (RING_DELAY * static_cast<float>(r))) / (1.f - (RING_DELAY * (RINGS - 1)));
            if(rt <= 0.f || rt >= 1.f)
                continue;
            const float radius = RING_RADIUS * size * (1.f - ((1.f - rt) * (1.f - rt)));
            const float ringAlpha = alpha * (1.f - rt) * (1.f - rt) * RING_ALPHA;
            std::vector<PointF> points;
            std::vector<float> widths;
            for(unsigned i = 0; i <= RING_POINTS; ++i)
            {
                const float angle = (2.f * math::PI) * static_cast<float>(i) / static_cast<float>(RING_POINTS);
                points.push_back(foot + PointF(std::cos(angle) * radius, std::sin(angle) * radius * RING_FLATTEN));
                widths.push_back(RING_WIDTH * size);
            }
            uiPainter::taperedLine(points, widths, tok::withAlpha(LIGHT, ringAlpha), scale);
        }
        // Embers rise in the beam, sway and die out
        for(unsigned i = 0; i < EMBERS; ++i)
        {
            const float own = math::hashCell((seed * EMBER_SEED_SALT_X) + static_cast<float>(i),
                                             static_cast<float>(i) * EMBER_SEED_SALT_Y);
            const float et = (t - (EMBER_START_SPREAD * own)) / EMBER_LIFE;
            if(et <= 0.f || et >= 1.f)
                continue;
            const float side = (own - 0.5f) * 2.f;
            const float drift = EMBER_DRIFT * std::sin((et * EMBER_SWAY) + (own * (2.f * math::PI))) * side;
            const PointF at = foot + (PointF(drift + (side * (EMBER_SPREAD / 2.f)), -EMBER_RISE * et) * size);
            const float glowAlpha = alpha * std::sin(math::PI * et);
            uiPainter::glow(at, EMBER_RADIUS * size, tok::withAlpha(LIGHT, glowAlpha));
            uiPainter::glow(at, EMBER_CORE_RADIUS / scale, tok::withAlpha(LIGHT, glowAlpha));
        }
    }
} // namespace

float getDistance(const PointF a, const PointF b)
{
    return std::hypot(a.x - b.x, a.y - b.y);
}

std::vector<BorderDot> getGrowingBorder(const Chronicle& c, float gf, float growFrames)
{
    std::vector<BorderDot> dots;
    const auto frame = static_cast<unsigned>(std::max(gf, 0.f));
    const chronicle::Sample* current = chronicle::findSample(c.borders, frame);
    if(!current)
        return dots;
    const float grown = growFrames > 0.f ? (gf - static_cast<float>(current->gf)) / growFrames : 1.f;
    if(current == c.borders.data() || grown >= 1.f)
    {
        for(const MapPoint pt : current->points)
            dots.push_back(BorderDot{pt, 1.f});
        return dots;
    }
    const chronicle::Sample& before = *(current - 1);
    // The border grows out of the military building finished last since the sample before
    PointF centre = chronicle::getWorldPos(c.hq);
    unsigned latest = 0;
    for(const chronicle::Building& b : c.buildings)
    {
        if(BuildingProperties::isMilitary(b.type) && b.doneGf != chronicle::NEVER && b.doneGf > before.gf
           && b.doneGf <= current->gf && b.doneGf >= latest)
        {
            latest = b.doneGf;
            centre = chronicle::getWorldPos(b.pos);
        }
    }
    const std::vector<unsigned> beforeKeys = getSortedKeys(before.points);
    const std::vector<unsigned> currentKeys = getSortedKeys(current->points);
    float reach = 0.f;
    for(const MapPoint pt : current->points)
    {
        if(!contains(beforeKeys, pt))
            reach = std::max(reach, getDistance(chronicle::getWorldPos(pt), centre));
    }
    // The front of the new border runs out from the centre; a point shows once the front passed it
    const float front = math::smoothstep(0.f, 1.f, grown) * (reach + TR_W);
    for(const MapPoint pt : current->points)
    {
        if(contains(beforeKeys, pt))
            dots.push_back(BorderDot{pt, 1.f});
        else
        {
            const float alpha = std::clamp((front - getDistance(chronicle::getWorldPos(pt), centre)) / TR_W, 0.f, 1.f);
            if(alpha > 0.f)
                dots.push_back(BorderDot{pt, alpha});
        }
    }
    for(const MapPoint pt : before.points)
    {
        if(!contains(currentKeys, pt))
            dots.push_back(BorderDot{pt, 1.f - grown});
    }
    return dots;
}

void drawLights(const Chronicle& c, float gf, float lightFrames, const Transform& toDesktop, float size, float alpha,
                float scale)
{
    if(lightFrames <= 0.f)
        return;
    for(const chronicle::Building& b : c.buildings)
    {
        if(b.doneGf == chronicle::NEVER || gf < static_cast<float>(b.doneGf))
            continue;
        const float t = (gf - static_cast<float>(b.doneGf)) / lightFrames;
        if(t >= 1.f)
            continue;
        // Comes on quickly and fades slowly
        const float strength = std::sin(math::PI * std::sqrt(t)) * alpha;
        const PointF foot = toDesktop(chronicle::getWorldPos(b.pos) - PointF(0.f, BEAM_FOOT_ABOVE_NODE));
        const float topY = foot.y - (BEAM_HEIGHT * size);
        const float top = BEAM_TOP_WIDTH * size / 2.f, bottom = BEAM_FOOT_WIDTH * size / 2.f;
        const tok::Rgba clear = tok::withAlpha(LIGHT, 0.f), lit = tok::withAlpha(LIGHT, strength * BEAM_ALPHA);
        uiPainter::fillGradientQuad({PointF(foot.x - top, topY), PointF(foot.x + top, topY),
                                     PointF(foot.x + bottom, foot.y), PointF(foot.x - bottom, foot.y)},
                                    {clear, clear, lit, lit});
        uiPainter::glow(foot, GLOW_RADIUS * size, tok::withAlpha(LIGHT, strength));
        drawConsecration(b, t, toDesktop(chronicle::getWorldPos(b.pos) - PointF(0.f, GLORY_HEIGHT)), foot, size, alpha,
                         scale);
    }
}

std::vector<std::pair<MapPoint, MapPoint>> getThreadPairs(const Chronicle& c, float gf)
{
    std::vector<std::pair<MapPoint, MapPoint>> pairs;
    const float reach = THREAD_REACH_NODES * TR_W;
    for(size_t i = 0; i < c.flags.size(); ++i)
    {
        if(!isPlaced(c.flags[i], gf))
            continue;
        const PointF from = chronicle::getWorldPos(c.flags[i].pos);
        // The nearest placed flags in reach, each pair once (from the flag listed first)
        std::array<std::pair<float, size_t>, THREADS_PER_FLAG> nearest;
        nearest.fill({reach, c.flags.size()});
        for(size_t j = 0; j < c.flags.size(); ++j)
        {
            if(j == i || !isPlaced(c.flags[j], gf))
                continue;
            const float d = getDistance(from, chronicle::getWorldPos(c.flags[j].pos));
            if(d >= nearest.back().first)
                continue;
            nearest.back() = {d, j};
            std::sort(nearest.begin(), nearest.end());
        }
        for(const auto& n : nearest)
        {
            if(n.second < c.flags.size() && i < n.second)
                pairs.emplace_back(c.flags[i].pos, c.flags[n.second].pos);
        }
    }
    return pairs;
}

std::vector<Strand> getStrandsBetween(const MapPoint a, const MapPoint b, const float seconds)
{
    std::vector<Strand> strands;
    const float pairSeed = math::hashCell(static_cast<float>(a.x + b.x), static_cast<float>(a.y + b.y));
    for(unsigned k = 0; k < STRANDS_PER_PAIR; ++k)
    {
        const float seed = math::hashCell((pairSeed * STRAND_SEED_SALT_X) + static_cast<float>(k),
                                          static_cast<float>(k) * STRAND_SEED_SALT_Y);
        const StrandPhase phase = getStrandPhase(seed, seconds);
        if(phase.alpha > 0.f)
        {
            strands.push_back(
              Strand{a, b, math::hashCell((seed * STRAND_LIFE_SALT_X) + phase.life, phase.life * STRAND_LIFE_SALT_Y),
                     phase.alpha});
        }
    }
    return strands;
}

std::vector<Strand> getStrands(const Chronicle& c, float gf, float seconds)
{
    std::vector<Strand> strands;
    for(const auto& [a, b] : getThreadPairs(c, gf))
    {
        const std::vector<Strand> between = getStrandsBetween(a, b, seconds);
        strands.insert(strands.end(), between.begin(), between.end());
    }
    return strands;
}

void addStrand(uiPainter::Batch& batch, const Strand& strand, const PointF from, const PointF to, float seconds,
               const Transform& toDesktop, float size, tok::Rgba color, float scale)
{
    const PointF along = to - from;
    const float length = getDistance(from, to);
    if(length <= 0.f)
        return;
    const PointF normal(-along.y / length, along.x / length);
    const float seed = strand.seed;
    // Each strand of its own life bows to its own side, by its own amount
    const float amount = THREAD_SWING * (0.4f + seed) * (seed < 0.5f ? -1.f : 1.f);
    const float swing =
      amount * (0.6f + (0.4f * std::sin((seconds * THREAD_SWING_SPEED * 2.f * math::PI) + (seed * 6.f))));
    const float light = math::fract((seconds / THREAD_LIGHT_PERIOD) + seed);
    std::vector<PointF> points;
    std::vector<float> widths;
    for(unsigned i = 0; i < THREAD_POINTS; ++i)
    {
        const float t = static_cast<float>(i) / static_cast<float>(THREAD_POINTS - 1);
        // A bow with a second, slower wave on it, so the thread looks loose
        const float bend = (swing * std::sin(math::PI * t))
                           + (0.3f * THREAD_SWING * std::sin((2.f * math::PI * t) + (seconds * 1.3f) + seed * 9.f));
        points.push_back(toDesktop(from + (along * t) + (normal * (bend * std::sin(math::PI * t)))));
        widths.push_back(THREAD_WIDTH * size * std::sin(math::PI * t) + (THREAD_MIN_WIDTH / scale));
    }
    // The threads are drawn in pieces, brighter where the wandering light is
    constexpr unsigned PIECES = THREAD_POINTS - 1;
    for(unsigned i = 0; i < PIECES; ++i)
    {
        const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(PIECES);
        const float dist = std::abs(t - light);
        const float gain = 1.f + (THREAD_LIGHT_GAIN * std::max(0.f, 1.f - (dist / THREAD_LIGHT_LENGTH)));
        batch.taperedLine({points[i], points[i + 1]}, {widths[i], widths[i + 1]},
                          tok::withAlpha(color, std::min(1.f, gain * std::sin(math::PI * t) * strand.alpha)), scale);
    }
}

void drawThreads(const Chronicle& c, float gf, float seconds, const Transform& toDesktop, float size, tok::Rgba color,
                 float scale)
{
    uiPainter::Batch batch;
    for(const Strand& strand : getStrands(c, gf, seconds))
        addStrand(batch, strand, chronicle::getWorldPos(strand.from), chronicle::getWorldPos(strand.to), seconds,
                  toDesktop, size, color, scale);
    batch.draw();
}

} // namespace graphicsMod::chronicleEffects
