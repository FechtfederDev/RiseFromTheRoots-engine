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
    /// Flags at most this many nodes apart are joined by a thread, each flag to at most this many neighbours
    constexpr float THREAD_REACH_NODES = 4.5f;
    constexpr unsigned THREADS_PER_FLAG = 2;
    /// Points along a thread, how far its middle swings sideways (pixels of the world) and how fast
    constexpr unsigned THREAD_POINTS = 14;
    constexpr float THREAD_SWING = 9.f;
    constexpr float THREAD_SWING_SPEED = 0.7f;
    /// The light wandering along a thread: its length in parts of the thread, how long it takes along it, how much
    /// brighter it is
    constexpr float THREAD_LIGHT_LENGTH = 0.3f;
    constexpr float THREAD_LIGHT_PERIOD = 3.5f;
    constexpr float THREAD_LIGHT_GAIN = 2.5f;
    constexpr float THREAD_WIDTH = 1.6f;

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

    float getDistance(PointF a, PointF b) { return std::hypot(a.x - b.x, a.y - b.y); }

    bool isPlaced(const chronicle::Flag& flag, float gf)
    {
        return static_cast<float>(flag.placedGf) <= gf
               && (flag.goneGf == chronicle::NEVER || gf < static_cast<float>(flag.goneGf));
    }
} // namespace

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

void drawLights(const Chronicle& c, float gf, float lightFrames, const Transform& toDesktop, float size, float alpha)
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
        const tok::Rgba clear = tok::withAlpha(LIGHT, 0.f), lit = tok::withAlpha(LIGHT, strength * 0.75f);
        uiPainter::fillGradientQuad({PointF(foot.x - top, topY), PointF(foot.x + top, topY),
                                     PointF(foot.x + bottom, foot.y), PointF(foot.x - bottom, foot.y)},
                                    {clear, clear, lit, lit});
        uiPainter::glow(foot, GLOW_RADIUS * size, tok::withAlpha(LIGHT, strength));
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

void drawThreads(const Chronicle& c, float gf, float seconds, const Transform& toDesktop, float size, tok::Rgba color,
                 float scale)
{
    for(const auto& [a, b] : getThreadPairs(c, gf))
    {
        const PointF from = chronicle::getWorldPos(a), to = chronicle::getWorldPos(b);
        const PointF along = to - from;
        const float length = getDistance(from, to);
        if(length <= 0.f)
            continue;
        const PointF normal(-along.y / length, along.x / length);
        const float seed = math::hashCell(static_cast<float>(a.x + b.x), static_cast<float>(a.y + b.y));
        const float swing = THREAD_SWING * std::sin((seconds * THREAD_SWING_SPEED * 2.f * math::PI) + (seed * 6.f));
        const float light = math::fract((seconds / THREAD_LIGHT_PERIOD) + seed);
        std::vector<PointF> points;
        std::vector<float> widths;
        for(unsigned i = 0; i < THREAD_POINTS; ++i)
        {
            const float t = static_cast<float>(i) / static_cast<float>(THREAD_POINTS - 1);
            // A bow with a second, slower wave on it, so the thread looks loose
            const float bend = (swing * std::sin(math::PI * t))
                               + (0.4f * THREAD_SWING * std::sin((2.f * math::PI * t) + (seconds * 1.3f) + seed));
            points.push_back(toDesktop(from + (along * t) + (normal * (bend * std::sin(math::PI * t)))));
            widths.push_back(THREAD_WIDTH * size * std::sin(math::PI * t) + (0.5f / scale));
        }
        // The threads are drawn in pieces, brighter where the wandering light is
        constexpr unsigned PIECES = THREAD_POINTS - 1;
        for(unsigned i = 0; i < PIECES; ++i)
        {
            const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(PIECES);
            const float dist = std::abs(t - light);
            const float gain = 1.f + (THREAD_LIGHT_GAIN * std::max(0.f, 1.f - (dist / THREAD_LIGHT_LENGTH)));
            uiPainter::taperedLine({points[i], points[i + 1]}, {widths[i], widths[i + 1]},
                                   tok::withAlpha(color, std::min(1.f, gain * std::sin(math::PI * t))), scale);
        }
    }
}

} // namespace graphicsMod::chronicleEffects
