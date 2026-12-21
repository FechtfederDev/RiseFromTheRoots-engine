// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/farview/FarViewReachPulse.h"
#include "gameTypes/MapCoordinates.h"
#include <optional>

class GameWorldView;
namespace graphicsMod::frame {
struct FrameContext;
}

/// The reach of an own workshop the mouse rests on in the workshops view as a plan (register
/// far_view_workshop_reach_rest_ms): once the mouse has stayed on the workshop that long, a pulse of light runs out
/// from it to the rim of its reach, flares there and dies away, and again while the mouse stays, as the pulse of a
/// catapult in the military view (reachPulse, its loop), with its own brightness (far_view_workshop_reach_percent: the
/// pulses of the catapults run all the time, this one only on demand). The wait keeps it quiet while the mouse only
/// crosses the map. The reach is that the game shows with its addon "Show building radius"
/// (GameWorldView::getBuildingRadius); with the new look the game shows it under the mouse no more
/// (uiRadiusPreview::showsOutlineUnderMouse), as in the original game.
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

/// A new frame of the objects starts in view: the own workshop at the node under the mouse (GameWorldView::
/// getSelectedPt, the node the game shows the reach of) with a reach, in the workshops view as a plan, with the addon
/// "Show building radius" and the mouse on the map. Nothing in the mask pass (it keeps the workshop of the image).
void beginFrame(const frame::FrameContext& context, const GameWorldView& view);

/// The pulse of the workshop at node pt drawn with its foot at (x, y) in pixels of the world view, if it is the one
/// the mouse rests on (SpotKind::BandPulse in the copper of the work areas)
std::optional<Spot> getSpot(MapPoint pt, float x, float y);

} // namespace graphicsMod::farView::reachHover
