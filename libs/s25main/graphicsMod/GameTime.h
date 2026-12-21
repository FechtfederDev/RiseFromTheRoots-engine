// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

/// Common clock of the animated surfaces of the graphics mod (water, coast, lava): the game time instead of the wall
/// clock. Display only, it reads the game frame counter but never changes the game.
///
/// The game frames at the nominal speed (GAME_FRAME_S each), interpolated between two game frames by the time since the
/// last one. So the animation
///  - shows the same image at the same game frame in every session (comparisons in the game are reproducible),
///  - stands still while the game is paused, like the animated textures of the original (their clock stops too),
///  - runs faster with a faster game speed (at normal speed it runs at real time).
/// The time within a game frame is the one the figures of the original are interpolated with, so with reproducible
/// frames (the game held at a game frame) it is the time the holder asks for and the animations stay in step with the
/// figures there too.
namespace graphicsMod::gameTime {

/// Nominal length of a game frame in seconds (normal speed)
constexpr double GAME_FRAME_S = 0.05;

/// Time of the animations in seconds (see above)
double getSeconds();
/// The same from a game frame number and the share of the time to the next game frame (clamped to 0..1)
double getSeconds(unsigned gameFrame, double fraction);

} // namespace graphicsMod::gameTime
