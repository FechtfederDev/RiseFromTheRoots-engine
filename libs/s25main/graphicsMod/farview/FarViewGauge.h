// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTokens.h"

/// The gauge of the productivity over a workshop on the map of the far view: a flat capsule filled from the left, with
/// the per cent in its middle where they are large enough to read. It belongs to the map: its size is in pixels of the
/// world, alike over all buildings, and grows and shrinks with them. Display only.
namespace graphicsMod::farView::gauge {

/// Size of a gauge in pixels of the world: a little narrower than a hut
constexpr float WIDTH = 53.f;
constexpr float HEIGHT = 10.f;

struct Layout
{
    uiPainter::RectF capsule;
    /// The filled part from the left, without width if the gauge is empty
    uiPainter::RectF fill;
    /// Height of the font of the per cent in pixels of the screen, 0 for no text
    unsigned textPx;
};
/// The gauge of a productivity in per cent (more than 100 counts as 100) standing with the middle of its bottom at
/// foot, where a pixel of the world covers screenPerWorld pixels of the screen
Layout getLayout(unsigned perCent, const PointF& foot, float screenPerWorld);

/// A productivity below this is weak: fill and per cent turn red. The fill ends left of the per cent there, so the
/// figure stands on the dark ground alone.
constexpr unsigned WEAK_BELOW_PER_CENT = 30;
constexpr bool isWeak(const unsigned perCent)
{
    return perCent < WEAK_BELOW_PER_CENT;
}
/// Colour of the per cent: gold, red for a weak productivity
uiTokens::Rgba getTextColor(unsigned perCent);
/// Colour of the fill: red for a weak productivity, olive at the half, green at the full one, mixed between them
uiTokens::Rgba getFillColor(unsigned perCent);

/// Draws the gauge in the matrices of the objects of the world
void draw(unsigned perCent, const PointF& foot, float screenPerWorld);

} // namespace graphicsMod::farView::gauge
