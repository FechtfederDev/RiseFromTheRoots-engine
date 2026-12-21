// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "graphicsMod/farview/FarViewReachPulse.h"
#include "gameTypes/BuildingQuality.h"
#include "gameTypes/MapCoordinates.h"
#include <optional>

class GameWorldView;
class nobUsual;
namespace graphicsMod::frame {
struct FrameContext;
}
namespace graphicsMod::farView::workshops {
class Rest;
}

/// The reach of an own workshop the mouse rests on in the workshops view as a plan (register
/// far_view_workshop_reach_rest_ms): once the mouse has stayed on the workshop that long, a pulse of light runs out
/// from it to the rim of its reach, flares there and dies away, and again while the mouse stays, as the pulse of a
/// catapult in the military view (reachPulse, its loop), with its own brightness (far_view_workshop_reach_percent: the
/// pulses of the catapults run all the time, this one only on demand). The wait keeps it quiet while the mouse only
/// crosses the map. The reach is that the game shows with its addon "Show building radius"
/// (GameWorldView::getBuildingRadius), shown here with the addon off as well; with the new look the game shows it
/// under the mouse no more (uiRadiusPreview::showsOutlineUnderMouse), as in the original game.
///
/// Display only: the buildings of the viewer only (never those of other players), the time that of the overlay.
namespace graphicsMod::farView::reachHover {

/// The setting in its unit: milliseconds the mouse rests on a workshop before its pulse starts
unsigned getRestMs();
/// The pulse: "far_view_workshop_reach_percent" as its strength (0 none), the loop that of the catapults
reachPulse::Params getPulseParams();

/// The phase of the pulse (0 to 1) after the mouse has rested restS seconds on a workshop: none before restMs, then 0
/// as the first pulse leaves the workshop, running round with the loop of the pulse
std::optional<float> getPhase(double restS, unsigned restMs, const reachPulse::Params& params);

/// The mouse at mouse is on the workshop of size whose foot is at foot (both in pixels of the world view): on its plate
/// (plateRadiusPx half its width, half as high) or on the building standing on it (half as wide as the plate, up to
/// the top of its roof, a quarter above militaryPlan::getTopHeight). The node under the mouse
/// (GameWorldView::getSelectedPt) is the one nearest to it: on the building it is mostly a node above the workshop.
bool isOnWorkshop(const PointF& mouse, const PointF& foot, BuildingQuality size, float plateRadiusPx);

/// A new frame of the objects starts in view: the own workshop with a reach the mouse was on in the last frame
/// (observe), in the workshops view as a plan with the mouse on the map, how long it rests there kept by mouseRest
/// (workshops::ViewState::getMouseRest). Nothing in the mask pass (it keeps the workshop of the image).
void beginFrame(const frame::FrameContext& context, const GameWorldView& view, workshops::Rest& mouseRest);

/// An own workshop of the workshops view drawn with its foot at (x, y) in pixels of the world view: notes whether the
/// mouse is on it (isOnWorkshop, the one drawn last in front) and gives its pulse if it is the one the mouse rests
/// on (SpotKind::BandPulse in the copper of the work areas)
std::optional<Spot> observe(const nobUsual& building, float x, float y);

} // namespace graphicsMod::farView::reachHover
