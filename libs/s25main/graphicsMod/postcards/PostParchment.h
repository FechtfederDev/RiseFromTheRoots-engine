// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "Rect.h"
#include "graphicsMod/ui/UiTokens.h"
#include <cstdint>
#include <vector>

/// The sheet of parchment the message shown stands on: a warm, quiet ground, a little darker and uneven at its edges.
/// Made of noise, without a picture file.
namespace graphicsMod::postCards::parchment {

/// Ink for the text and the picture frames, and a lighter one for the notes
constexpr uiTokens::Rgba INK(0x33, 0x23, 0x0f, 0xff);
constexpr uiTokens::Rgba INK_QUIET(0x6b, 0x4a, 0x24, 0xff);
/// Light text on a ground of ink
constexpr uiTokens::Rgba ON_INK(0xef, 0xe3, 0xc6, 0xff);

/// The sheet as RGBA bytes row by row, size in pixels, pixelsPerUnit of them per unit of the interface
std::vector<uint8_t> bake(const Extent& size, float pixelsPerUnit);
/// Draws the sheet with its shadow
void draw(const Rect& rect);

} // namespace graphicsMod::postCards::parchment
