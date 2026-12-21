// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UiMenuTreeMotion.h"
#include "RTTR_Assert.h"
#include <algorithm>
#include <cmath>

namespace graphicsMod::uiMenuTree::motion {

namespace {
    /// Steps of the bisection for the parameter of the Bezier curve: 2^-20 is far below a pixel of any motion
    constexpr unsigned BEZIER_STEPS = 20;
    /// The design keeps the pulse of sap off the path for the last part of the period at least
    constexpr float MAX_PULSE_PART = 0.97f;
    /// Opacity of a particle of the mist over its run (keyTimes 0;0.2;0.8;1 of the design, values 0;1;0.8;0)
    constexpr float MIST_FADE_IN = 0.2f;
    constexpr float MIST_FADE_OUT = 0.8f;
    constexpr float MIST_HOLD = 0.8f;
    /// Ease of the run of a particle of the mist (keySplines of the design)
    constexpr float MIST_EASE[4] = {0.35f, 0.f, 0.6f, 1.f};

    /// One coordinate of the Bezier curve from 0 over a and b to 1 at the parameter u
    float bezier(float a, float b, float u)
    {
        const float v = 1.f - u;
        return (3.f * v * v * u * a) + (3.f * v * u * u * b) + (u * u * u);
    }
} // namespace

float cubicBezier(const float x1, const float y1, const float x2, const float y2, const float t)
{
    if(t <= 0.f)
        return 0.f;
    if(t >= 1.f)
        return 1.f;
    // x grows with u for control points between 0 and 1 (all eases of the design): bisection finds u with x(u) = t
    float low = 0.f, high = 1.f;
    for(unsigned i = 0; i < BEZIER_STEPS; ++i)
    {
        const float mid = (low + high) / 2.f;
        if(bezier(x1, x2, mid) < t)
            low = mid;
        else
            high = mid;
    }
    return bezier(y1, y2, (low + high) / 2.f);
}

PointF getPlace(const RootPoint& point, const float phaseCos, const float phaseSin)
{
    return point.pos + (point.waveCos * (phaseCos - 1.f)) + (point.waveSin * phaseSin);
}

float getGrownLength(const float start, const float duration, const float length, const float seconds)
{
    // Ease of the growth of the roots (keySplines of the design)
    constexpr float GROW_EASE[4] = {0.3f, 0.f, 0.45f, 1.f};
    if(duration <= 0.f)
        return seconds >= start ? length : 0.f;
    const float part = std::clamp((seconds - start) / duration, 0.f, 1.f);
    return length * cubicBezier(GROW_EASE[0], GROW_EASE[1], GROW_EASE[2], GROW_EASE[3], part);
}

std::optional<Span> getPulse(const Pulse& pulse, const float pathLength, const float seconds)
{
    RTTR_Assert(pulse.period > 0.f && pulse.speed > 0.f);
    if(seconds < pulse.begin)
        return std::nullopt;
    const float inPeriod = std::fmod(seconds - pulse.begin, pulse.period);
    // The head runs from the start of the path to one pulse length beyond its end
    const float run = pathLength + pulse.length;
    const float runTime = std::min(run / pulse.speed, MAX_PULSE_PART * pulse.period);
    const float head = run * std::min(1.f, inPeriod / runTime);
    const Span span{std::max(0.f, head - pulse.length), std::min(pathLength, head)};
    if(span.to <= span.from)
        return std::nullopt;
    return span;
}

std::optional<MistState> getMist(const float begin, const float duration, const float brightness, const float seconds)
{
    RTTR_Assert(duration > 0.f);
    if(seconds < begin)
        return std::nullopt;
    const float part = std::fmod(seconds - begin, duration) / duration;
    float alpha;
    if(part < MIST_FADE_IN)
        alpha = part / MIST_FADE_IN;
    else if(part < MIST_FADE_OUT)
        alpha = 1.f - ((1.f - MIST_HOLD) * (part - MIST_FADE_IN) / (MIST_FADE_OUT - MIST_FADE_IN));
    else
        alpha = MIST_HOLD * (1.f - part) / (1.f - MIST_FADE_OUT);
    return MistState{cubicBezier(MIST_EASE[0], MIST_EASE[1], MIST_EASE[2], MIST_EASE[3], part), alpha * brightness};
}

SoftDisc getSoftDisc(const float radius, const float blur)
{
    RTTR_Assert(blur > 0.f);
    // A disc of opacity 1 blurred by a Gaussian keeps 1 - exp(-r^2 / 2 blur^2) at its centre; a Gaussian with that peak
    // and the same light (pi r^2) has the deviation sqrt(r^2 / 2 peak)
    const float peak = 1.f - std::exp(-(radius * radius) / (2.f * blur * blur));
    if(peak <= 0.f)
        return SoftDisc{blur, 0.f};
    return SoftDisc{std::max(blur, std::sqrt((radius * radius) / (2.f * peak))), peak};
}

std::vector<float> getArcLengths(const std::vector<PointF>& points)
{
    std::vector<float> lengths(points.size(), 0.f);
    for(size_t i = 1; i < points.size(); ++i)
    {
        const PointF d = points[i] - points[i - 1];
        lengths[i] = lengths[i - 1] + std::sqrt((d.x * d.x) + (d.y * d.y));
    }
    return lengths;
}

PointF getPointAt(const std::vector<PointF>& points, const std::vector<float>& arcLengths, const float length)
{
    RTTR_Assert(!points.empty() && points.size() == arcLengths.size());
    if(length <= arcLengths.front())
        return points.front();
    if(length >= arcLengths.back())
        return points.back();
    const auto it = std::upper_bound(arcLengths.begin(), arcLengths.end(), length);
    const auto i = static_cast<size_t>(it - arcLengths.begin());
    const float segment = arcLengths[i] - arcLengths[i - 1];
    const float f = segment > 0.f ? (length - arcLengths[i - 1]) / segment : 0.f;
    return points[i - 1] + ((points[i] - points[i - 1]) * f);
}

std::vector<PointF> cutPolyline(const std::vector<PointF>& points, const std::vector<float>& arcLengths,
                                const Span span)
{
    RTTR_Assert(points.size() == arcLengths.size());
    std::vector<PointF> part;
    if(points.empty() || span.to <= span.from)
        return part;
    part.push_back(getPointAt(points, arcLengths, span.from));
    for(size_t i = 0; i < points.size(); ++i)
    {
        if(arcLengths[i] > span.from && arcLengths[i] < span.to)
            part.push_back(points[i]);
    }
    part.push_back(getPointAt(points, arcLengths, span.to));
    return part;
}

std::vector<PointF> getNormals(const std::vector<PointF>& points)
{
    std::vector<PointF> normals(points.size(), PointF(0.f, 0.f));
    if(points.size() < 2)
        return normals;
    for(size_t i = 0; i < points.size(); ++i)
    {
        const PointF d = points[std::min(i + 1, points.size() - 1)] - points[i > 0 ? i - 1 : 0];
        const float length = std::sqrt((d.x * d.x) + (d.y * d.y));
        if(length > 0.f)
            normals[i] = PointF(-d.y / length, d.x / length);
        else if(i > 0)
            normals[i] = normals[i - 1];
    }
    return normals;
}

} // namespace graphicsMod::uiMenuTree::motion
