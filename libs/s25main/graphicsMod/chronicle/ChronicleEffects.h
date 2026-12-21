// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Chronicle.h"
#include "graphicsMod/ui/UiTokens.h"
#include <functional>
#include <vector>

/// Effects of the chronicle of the title pages on top of its line drawing: the border growing out of a new military
/// building, a beam of light on a finished building and faint threads flowing between neighbouring flags
namespace graphicsMod::uiPainter {
class Batch;
}

namespace graphicsMod::chronicleEffects {

/// A point of the border with its opacity (0..1) while the border grows or shrinks
struct BorderDot
{
    MapPoint pt;
    float alpha;
};

/// The border at the game frame: a new sample grows within growFrames from the military building finished since the
/// sample before (from the HQ if there is none), the points it lost fade out in that time
std::vector<BorderDot> getGrowingBorder(const chronicle::Chronicle& chronicle, float gf, float growFrames);

/// Maps a point in pixels of the world to the desktop
using Transform = std::function<PointF(PointF)>;

/// Beams of light on the buildings finished within lightFrames before the game frame, with a glory of fine rays, rings
/// running out and embers rising; size is the scale of the world, scale the one of the screen
void drawLights(const chronicle::Chronicle& chronicle, float gf, float lightFrames, const Transform& toDesktop,
                float size, float alpha, float scale);

/// Pairs of placed flags close enough to be joined by a thread, each pair once
std::vector<std::pair<MapPoint, MapPoint>> getThreadPairs(const chronicle::Chronicle& chronicle, float gf);

/// A strand of a thread between two flags: each pair has a few, each comes and goes in a life of its own; seed tells
/// the strands and their lives apart, alpha is its opacity now
struct Strand
{
    MapPoint from, to;
    float seed;
    float alpha;
};

/// The strands shown at the time in seconds
std::vector<Strand> getStrands(const chronicle::Chronicle& chronicle, float gf, float seconds);
/// Distance between two points (pixels of the world)
float getDistance(PointF a, PointF b);
/// The strands of the thread between the flags at a and b shown at the time in seconds (those of one pair of
/// getStrands)
std::vector<Strand> getStrandsBetween(MapPoint a, MapPoint b, float seconds);
/// A strand from the point from to the point to (pixels of the world, as the flags of the strand stand) as it sways and
/// carries its light at the time in seconds, into the batch; size scales its width, scale is the pixels of the screen
/// per unit
void addStrand(uiPainter::Batch& batch, const Strand& strand, PointF from, PointF to, float seconds,
               const Transform& toDesktop, float size, uiTokens::Rgba color, float scale);

/// Faint threads between neighbouring flags that sway and carry a wandering light at the time in seconds
void drawThreads(const chronicle::Chronicle& chronicle, float gf, float seconds, const Transform& toDesktop, float size,
                 uiTokens::Rgba color, float scale);

} // namespace graphicsMod::chronicleEffects
