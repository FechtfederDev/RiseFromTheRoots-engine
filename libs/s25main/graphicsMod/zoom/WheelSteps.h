// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <cstddef>
#include <optional>

/// Wheel zoom in steps (graphics mod): a tick of the wheel goes to the next zoom level of the game, as the zoom keys
/// do, instead of the original 3 % per tick that hardly shows. Meant for the classic view, where the smooth wheel zoom
/// (graphicsMod::smoothZoom) does not apply; while that one is active it comes first. Events of the wheel in the same
/// direction at once (read in one frame) are one tick.
///
/// Display only: the zoom is not part of the game state. Only while the switch (setting "wheel_zoom_steps") is on,
/// without it the wheel zooms as the original.
namespace graphicsMod::wheelSteps {

/// The first level beyond target in the direction of the zoom, of the sorted levels (numLevels of them); the end level
/// if there is none (a target closer than a thousandth to a level is on it)
float getNextLevel(const float* levels, std::size_t numLevels, float target, bool zoomIn);

/// The ticks of the wheel: the time and direction of the last one
class Ticks
{
public:
    /// True if the tick counts: not one of the same direction within gapS seconds after the last (setting
    /// "wheel_zoom_steps_gap_ms")
    bool accept(bool zoomIn, double timeS, double gapS);
    void reset();

private:
    std::optional<double> lastS_;
    bool lastZoomIn_ = false;
};

/// dskGameInterface::wheelZoom: the target after a tick, nothing if the switch is off (the wheel goes on as the
/// original) or the tick is one with another of its event. eventTimeMs is the time of the event (0: unknown).
std::optional<float> getWheelTarget(float target, bool zoomIn, const float* levels, std::size_t numLevels,
                                    unsigned eventTimeMs);

template<std::size_t N>
std::optional<float> getWheelTarget(float target, bool zoomIn, const std::array<float, N>& levels, unsigned eventTimeMs)
{
    return getWheelTarget(target, zoomIn, levels.data(), N, eventTimeMs);
}

} // namespace graphicsMod::wheelSteps
