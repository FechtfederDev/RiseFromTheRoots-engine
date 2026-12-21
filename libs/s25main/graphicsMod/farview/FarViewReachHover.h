// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include "Point.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewReachPulse.h"
#include "graphicsMod/farview/FarViewRenderer.h"
#include "gameTypes/BuildingQuality.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/MapCoordinates.h"
#include <optional>

class GameWorldView;
class noBaseBuilding;
namespace graphicsMod::frame {
struct FrameContext;
}

/// The reach of an own building the mouse rests on (register far_view_workshop_reach_rest_ms): once the mouse has
/// stayed on the building that long and the map has not moved under it, the line of the reach fades in as the action
/// window shows it for a building to build (uiRadiusPreview). Every building the game knows a reach of has it: the
/// area a workshop works in, the land a military building, the headquarters and a harbour hold, the sight of a
/// lookout tower, the shots of a catapult. In the military view only those that hold land (showsReachIn). In the
/// economy view as a plan a pulse of light runs out from a workshop to that line with it, and again while the mouse
/// stays, as the pulse of a catapult in the military view (reachPulse, its loop) but without a rim of its own, with
/// its own brightness (far_view_workshop_reach_percent: the pulses of the catapults run all the time, this one only
/// on demand). The wait keeps both quiet while the mouse only crosses the map. The reach is that the game shows with
/// its addon "Show building radius" (GameWorldView::getBuildingRadius), shown here with the addon off as well; with the
/// new look the game does not show it under the mouse itself (uiRadiusPreview::showsOutlineUnderMouse), so there is one
/// line only.
///
/// Display only: the buildings of the viewer only (never those of other players), the time that of the overlay.
namespace graphicsMod::farView::reachHover {

/// The setting in its unit: milliseconds the mouse rests on a building before its reach shows
unsigned getRestMs();
/// The pulse: "far_view_workshop_reach_percent" as its strength (0 none), the loop that of the catapults
reachPulse::Params getPulseParams();

/// The phase of the pulse (0 to 1) after the mouse has rested restS seconds on a workshop: none before restMs, then 0
/// as the first pulse leaves the workshop, running round with the loop of the pulse
std::optional<float> getPhase(double restS, unsigned restMs, const reachPulse::Params& params);

/// The pulse at the phase round the workshop at foot (in world pixels) with its reach of radius nodes: it ends at the
/// line of the reach, which runs through the outermost nodes (SpotKind::PulseFront)
Spot getPulseSpot(const reachPulse::Params& params, const PointF& foot, unsigned radius, float phase);

/// The mouse at mouse is on the building of size whose foot is at foot (both in pixels of the world view): on the
/// building (half as wide as a plate of the economy view, plateRadiusPx half its width, up to the top of its roof, a
/// quarter above militaryPlan::getTopHeight) or on the ground it stands on (an ellipse half as high as wide): the
/// whole plate where it is drawn (onPlate), as wide as the building elsewhere. The node under the mouse
/// (GameWorldView::getSelectedPt) is the one nearest to it: on the building it is mostly a node above its foot.
bool isOnBuilding(const PointF& mouse, const PointF& foot, BuildingQuality size, float plateRadiusPx, bool onPlate);

/// The view is the map of the game, none in a window on it (iwObservate)
bool isMainView(const GameWorldView& view);
/// The mouse in pixels of the view where the reach of the building under it may show. None while a road is built, on a
/// window of the game or of the views, in a view that is not the map of the game (isMainView), and where the game
/// shows the reach under the mouse itself.
std::optional<PointF> getMouse(const GameWorldView& view);
/// The view shows the line for an own building of the type that has a reach: every view but the military one for all,
/// that one for the buildings that hold land (its catapults have their own pulse, the workshops are not its business)
bool showsReachIn(View view, BuildingType type);
/// The own building with a reach under the mouse (isOnBuilding) the view shown has the line for (showsReachIn), nullptr
/// for none: of the own buildings round the node near the one in front. One without a line, as a building site, hides
/// those behind it.
const noBaseBuilding* findBuilding(const GameWorldView& view, MapPoint around, const PointF& mouse, bool onPlate);

/// How long the mouse has rested on one thing while the map stood still
class Rest
{
public:
    /// The thing under the mouse now (an object id, 0 for none) in a view with this offset and zoom at seconds: the
    /// seconds it has been under the mouse without a break (0 for none, when it has just come and while the map moves)
    double update(unsigned objId, const DrawPoint& offset, float zoom, double seconds);

private:
    unsigned objId_ = 0;
    DrawPoint offset_ = DrawPoint(0, 0);
    float zoom_ = 0.f;
    double since_ = 0.;
};

/// A reach round a node of the map in nodes
struct Reach
{
    MapPoint center;
    unsigned radius;

    bool operator==(const Reach& other) const { return center == other.center && radius == other.radius; }
};

/// The line of the reach: it fades in softly and out fast, one at a time
class Line
{
public:
    /// The reach to show at seconds, none if the mouse rests on no building (long enough)
    void update(const std::optional<Reach>& reach, double seconds);
    /// The reach drawn now, none while nothing is seen of it
    const std::optional<Reach>& getReach() const { return reach_; }
    /// Its opacity, above 0 up to 1
    float getOpacity() const { return opacity_; }

private:
    std::optional<Reach> reach_;
    float opacity_ = 0.f;
    double lastSeconds_ = 0.;
};

/// The building under the mouse from frame to frame. The adapter keeps it.
class Hover
{
public:
    /// A new frame of the objects starts in view: looks for the building under the mouse and lays the pulse of a
    /// workshop on the overlay in the economy view as a plan. Nothing in the mask pass (it keeps what the image has)
    /// and in a view that is not the map of the game.
    void beginFrame(const frame::FrameContext& context, const GameWorldView& view);
    /// The building under the mouse (nullptr: none) in view at seconds: the line follows. The seconds the mouse has
    /// rested on it.
    double update(const GameWorldView& view, const noBaseBuilding* building, double seconds);
    /// The line to draw over the map of the game
    const Line& getLine() const { return line_; }

private:
    Rest rest_;
    Line line_;
};

} // namespace graphicsMod::farView::reachHover
