// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include <array>

/// Wake of the ships (graphics mod, prototype): a bow wave and a V of foam behind every sailing ship that runs out
/// slowly behind it; none at anchor.
///
/// Every ship the local player sees (objectHook, once per drawn frame, also the ships out of the view) leaves its
/// last positions as a short trail: one point every TRAIL_STEP_S seconds of the game time (graphicsMod::gameTime) while
/// it sails, the newest at its bow. So scrolling to a ship shows its whole wake at once. The water shader
/// (waterSurface) gets the trails of the ships in the view as points and draws the wake along them: the Kelvin V from
/// the bow (half angle KELVIN_DEG, wider the farther behind), the churned water along the keel line, the lace of the
/// foam of the surf (foamCells, foamLace) at the density of the wake, which fades with the age of the trail. A ship
/// that stops (at a harbor) or goes under the fog of war leaves no new points, and its whole wake ages faster from then
/// on, so it runs out within STOP_FADE_S seconds instead of standing behind it. Nothing is recorded of a ship the
/// player does not see: the wake never tells where a ship under the fog sails.
///
/// Display only: it reads the ships, never changes the game state, and keeps no state of the game. Off by
/// default (setting "water_wake" 0): then nothing is recorded and the water stays as before.
namespace graphicsMod::shipWake {

/// Setting "water_wake": 0 off (default), 1 wake behind sailing ships (prototype). Switching off keeps the
/// trails (they run out on their own), so switching on again shows the wake at once
constexpr unsigned MAX_LEVEL = 1;
void setLevel(unsigned level);
unsigned getLevel();

/// Ships and points per ship handed to the water shader (the ships seen last first, then the ones nearest to the middle
/// of the view)
constexpr unsigned MAX_SHIPS = 16;
constexpr unsigned POINTS_PER_SHIP = 8;
constexpr unsigned MAX_POINTS = MAX_SHIPS * POINTS_PER_SHIP;
/// Game seconds between two points of a trail, and the age at which the wake has run out
constexpr double TRAIL_STEP_S = 2.;
constexpr double LIFE_S = 14.;
/// A ship not seen sailing for longer than STOP_GRACE_S game seconds (stopped or out of view) lets its wake run out
/// within further STOP_FADE_S seconds: the ages of its trail grow LIFE_S / STOP_FADE_S times faster. Sailing on after
/// that starts a new trail
constexpr double STOP_GRACE_S = 0.25;
constexpr double STOP_FADE_S = 2.5;
/// Distance of the bow in front of the drawing position of the ship (screen pixels, along its course) for a course
/// along the screen (W/E) and for the diagonal ones: measured per direction at the waterline of the bow of the sprites
/// (bootZ 12 to 22), the sprites of the ships sailing up (NW, NE) and down (SW, SE) the screen differ
constexpr float BOW_PX = 16.f;
constexpr float BOW_DIAGONAL_UP_PX = 26.f;
constexpr float BOW_DIAGONAL_DOWN_PX = 22.f;
/// Distance of the bow for a course (unit vector on the screen), BOW_PX at dy 0 up to the value of the diagonal
float bowDistance(const PointF& course);
/// Shortest segment of a trail on the ground plane (world pixels): a stored point closer to the previous one is
/// skipped. The positions are whole pixels, at a high frame rate a ship stays on one for a few frames: the point stored
/// then and the ship a frame later would make a segment without direction, which the shader would spread over the
/// whole screen for 1-3 frames
constexpr float MIN_SEGMENT_PX = 0.5f;
/// Density of the foam of the wake at the bow (1: closed there, as the crest of the surf)
constexpr float STRENGTH = 1.f;
/// Ships not seen for this many game seconds (under the fog of war) are forgotten
constexpr double FORGET_S = 2. * LIFE_S;
/// Reach of the wake beyond the points of its trail (ground plane, world pixels): the Kelvin arms run out 140 px behind
/// the bow at a half angle of 19.5 degrees (50 px aside), plus their foam, the ripples and the bow ahead of the ship.
/// Trails farther than this outside the view are not handed to the shader
constexpr float VIEW_MARGIN_PX = 96.f;

/// Records a ship: its id, the position it is drawn at (world pixels), whether it sails and its course (unit vector on
/// the screen). The object hook of the adapter records every ship the local player sees, once per drawn frame before
/// the water (objectHook::observeShips), and sets the view (setView); nothing while the wake is off.
void observeShip(unsigned id, const PointF& pos, bool sailing, const PointF& course, double now);
/// The part of the world drawn (world pixels, may reach beyond the map): getPoints leaves out the trails farther than
/// VIEW_MARGIN_PX outside it. Until it is set (and after clear) all trails are handed on
void setView(const PointF& origin, const PointF& size);

/// Points of the trails for the water shader: per point (x, y) on the ground plane (world pixels, y times groundY,
/// wrapped into period), the distance behind the bow along the trail (0 at the bow of every trail) and the age in game
/// seconds (faster for a ship that stopped, see STOP_FADE_S). Returns the number of points written. Trails whose bow is
/// older than LIFE_S and trails outside the view (setView) are left out.
unsigned getPoints(std::array<float, 4 * MAX_POINTS>& out, const PointF& period, float groundY, double now);
/// Number of points the last call of getPoints returned (control channel)
unsigned getShownPoints();
/// Forgets all ships and the view (new game)
void clear();

} // namespace graphicsMod::shipWake
