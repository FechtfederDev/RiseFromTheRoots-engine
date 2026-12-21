// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include <array>
#include <memory>

namespace graphicsMod::frame {
struct WorldOnScreen;
}

/// Shadows of clouds (graphics mod): large soft patches of shade that drift slowly with the wind over the whole world,
/// the terrain as well as buildings, trees and figures, but not over the interface. The clouds themselves are not
/// drawn, they would hide the game.
///
/// The pattern is a soft noise in world coordinates (the ground plane: screen y of the map times
/// frame::GROUND_Y_SCALE), so it stays fixed to the world while the view scrolls or zooms. It repeats with the map, so
/// it continues without a seam where the map wraps. Two layers drift with the wind at different speeds, so the patches
/// change their shape slowly while they move. The wind and its clock are those of the frame (frame::WIND_DIRECTION,
/// frame::getWindSeconds).
///
/// The pass is a full screen quad multiplied onto the world (blending, no copy of the image) after the shadows of the
/// objects, before the passes of the world look. The darkening is limited, so the colours of the players stay
/// readable, and a little less in blue (the light of the sky still falls into the shade).
///
/// Display only: no game state, only while the world look is shown and the switch (setting "cloud_shadow") is on.
/// Without it, nothing changes.
namespace graphicsMod::cloudShadow {

/// Setting "cloud_shadow": 0 off, 1 subtle, 2 stronger
constexpr unsigned MAX_LEVEL = 2;
/// Darkening in linear light under a full cloud for a level (0 for level 0)
float getStrength(unsigned level);

/// Size of a cell of the large layer of the pattern on the ground (world pixels): a patch of shade is about half of it,
/// so at zoom 1 to 3 a few large patches cover parts of the view
constexpr float CELL_PX = 1200.f;
/// Speed of the large layer (world pixels per second along the ground, along frame::WIND_DIRECTION); the small layer
/// drifts slower
constexpr float WIND_SPEED_PX = 30.f;

/// Texels of the pattern map: one per PATTERN_TEXEL_PX ground pixels (the finest octave has cells of CELL_PX / 16, so
/// linear filtering stays far below a step of the shade), at most MAX_PATTERN_TEXELS per axis
constexpr float PATTERN_TEXEL_PX = 8.f;
constexpr unsigned MAX_PATTERN_TEXELS = 2048;
/// Texels per axis of the map of the pattern for a map of mapSize world pixels (> 0)
std::array<unsigned, 2> getPatternMapSize(const PointF& mapSize);
/// Shift of a layer drifting with velocity (world pixels per second) after seconds, wrapped into the map
/// [0, mapSize); in double, so a long session keeps its precision
PointF getDrift(double seconds, const PointF& velocity, const PointF& mapSize);

/// True if the next frame wants the pass: switched on and not failed
bool isWanted();

/// The pass with its GL objects (program, pattern map), created on first use. The world look owns it and releases it
/// with its GL context.
class Pass
{
public:
    Pass();
    ~Pass();
    Pass(const Pass&) = delete;
    Pass& operator=(const Pass&) = delete;

    /// worldLook::DrawScope::finish: multiplies the cloud shadows onto the world just drawn into the bound framebuffer
    /// of width x height pixels (viewport at 0, 0). Does nothing if switched off or unavailable.
    void apply(const frame::WorldOnScreen& view, unsigned width, unsigned height);
    /// Deletes the GL objects (only forgets them if their context is gone). The next apply creates them again, a
    /// program that failed is tried again.
    void release() noexcept;

    /// GL objects of the pass (defined in the source)
    struct Gl;

private:
    std::unique_ptr<Gl> gl_;
};

} // namespace graphicsMod::cloudShadow
