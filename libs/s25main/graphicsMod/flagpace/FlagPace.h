// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

class glSmartBitmap;

/// Pace of the road flags with HD pictures: their cloth waves a little faster than the 8 frames of the originals, which
/// run through in 2 units of the global animations (GameClient::getGlobalAnimation). Each flag keeps its offset to the
/// other flags. The originals and the flags in the fog of war keep their pace.
namespace graphicsMod::flagPace {

/// Frames of the animation of a flag
constexpr unsigned NUM_STEPS = 8;

/// Frame of a flag at the faster pace: originalStep is the frame the original pace shows for it, originalBase and
/// fasterBase the frames both paces show at the same time for a flag without offset
unsigned getStep(unsigned originalStep, unsigned originalBase, unsigned fasterBase);

/// The frame of a road flag to draw instead of the frame bmp of the original pace, drawn with color: another frame of
/// the same flag if the switch flag_pace is on, the flag has an HD picture and is drawn in full color, else bmp itself
/// (any other sprite too)
glSmartBitmap& getFrame(glSmartBitmap& bmp, unsigned color);

} // namespace graphicsMod::flagPace
