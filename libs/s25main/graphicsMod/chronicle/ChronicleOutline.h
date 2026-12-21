// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include <vector>

/// Outlines of the buildings of the chronicle, made from the opaque pixels of their graphics
namespace graphicsMod::chronicle {

/// Opaque pixels of a picture, row by row
struct Mask
{
    unsigned width = 0, height = 0;
    std::vector<bool> pixels;

    bool isSet(int x, int y) const;
};

/// Outer outline of the largest 4-connected area of the mask as a closed polygon through pixel corners (clockwise on
/// the screen, the last point joins the first), simplified so no corner of the exact outline lies further away from it
/// than the tolerance (pixels). Empty for an empty mask.
std::vector<PointF> traceOutline(const Mask& mask, float tolerance);

} // namespace graphicsMod::chronicle
