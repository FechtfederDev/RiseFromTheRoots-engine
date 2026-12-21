// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "UiPainter.h"

class ITexture;

/// The charts of the statistics in the interface theme: a sheet of the plan in the place of the paper scroll, a faint
/// grid, axes in bronze, curves with soft edges in screen resolution. The data and the colours of players and wares
/// stay those of RttR.
namespace graphicsMod::uiCharts {

/// The picture of the paper scroll under the charts of the statistics
bool isChartPaper(const ITexture& picture);
/// Sheet of the plan in the place of the paper scroll
void drawSheet(const uiPainter::RectF& rect, float scale);
/// A colour of RttR that counts as a light ground: dark texts and halos read on it
bool isLight(unsigned color);

} // namespace graphicsMod::uiCharts
