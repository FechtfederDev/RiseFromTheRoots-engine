// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "UiPainter.h"
#include <vector>

/// Ornaments of the interface theme: the decorations that belong to the look of a people (the meander of the Romans).
/// Another people swaps this layer, the shapes and tokens of the controls stay. Ornaments are made of axis aligned
/// strokes on whole screen pixels, so they stay sharp at every GUI scale.
namespace graphicsMod::uiOrnament {

/// Strokes of a meander band in screen pixels: whole cells of the pattern centred in the band (rectangle in screen
/// pixels), the cells as high as the band and twice as wide; nothing if not one cell fits
std::vector<uiPainter::RectF> getMeanderStrokes(const uiPainter::RectF& bandPixels);

/// Meander band in the rectangle (units of the interface)
void meander(const uiPainter::RectF& band, uiTokens::Rgba color);

} // namespace graphicsMod::uiOrnament
