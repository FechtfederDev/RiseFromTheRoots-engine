// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include <optional>
#include <vector>

/// Motion of the main menu as a tree (uiMenuTree): the roots grow when the menu is first shown and then wind slowly,
/// sap rises from the tips of the roots through the trunk into the branches and a fine mist sinks onto the roots. All
/// as functions of the seconds since the tree was first shown, so a still at any time is the same as the running menu.
/// Lengths are in pixels of the canvas of the design.
namespace graphicsMod::uiMenuTree::motion {

/// Ease of the design as a cubic Bezier curve from (0, 0) over (x1, y1) and (x2, y2) to (1, 1), as in CSS and SMIL:
/// the part of the way at the part t of the time (0..1)
float cubicBezier(float x1, float y1, float x2, float y2, float t);

/// A point of the centre line of a root: its place at phase 0, the parts of the wave and the half width of its band
struct RootPoint
{
    PointF pos;
    PointF waveCos;
    PointF waveSin;
    float halfWidth;
};
/// Place of the point at the phase of the wave given by its cosine and sine: pos + waveCos (cos - 1) + waveSin sin
PointF getPlace(const RootPoint& point, float phaseCos, float phaseSin);

/// Length of the root grown at the time: it grows from its head in the trunk over the duration from the start
float getGrownLength(float start, float duration, float length, float seconds);

/// A part of a path between two lengths along it
struct Span
{
    float from, to;
};
/// A pulse of sap of the length running along the path at the speed, once in each period from the begin: the part of
/// the path it covers at the time, nothing before the begin and once it has left the path. A path too long to be run
/// in the period is run faster (as in the design, which keeps the last 3 % of the period without a pulse).
struct Pulse
{
    float begin, period, speed, length;
};
std::optional<Span> getPulse(const Pulse& pulse, float pathLength, float seconds);

/// A particle of the mist: progress along its path (0..1, eased) and its opacity at the time, nothing before its begin.
/// It runs along the path over the duration again and again, fading in over the first and out over the last fifth.
struct MistState
{
    float progress, alpha;
};
std::optional<MistState> getMist(float begin, float duration, float brightness, float seconds);

/// A soft disc of the radius blurred by the deviation, as a Gaussian of the same amount of light: its deviation and the
/// opacity at its centre (part of the opacity of the disc)
struct SoftDisc
{
    float deviation, peak;
};
SoftDisc getSoftDisc(float radius, float blur);

/// Lengths along the polyline from its first point to each point
std::vector<float> getArcLengths(const std::vector<PointF>& points);
/// Point at the length along the polyline with the lengths of its points (clamped to its ends)
PointF getPointAt(const std::vector<PointF>& points, const std::vector<float>& arcLengths, float length);
/// The part of the polyline between the lengths, its ends interpolated
std::vector<PointF> cutPolyline(const std::vector<PointF>& points, const std::vector<float>& arcLengths, Span span);
/// Unit normal of the polyline at each point: the direction from the point before to the point after turned by a
/// quarter, (-dy, dx)
std::vector<PointF> getNormals(const std::vector<PointF>& points);

} // namespace graphicsMod::uiMenuTree::motion
