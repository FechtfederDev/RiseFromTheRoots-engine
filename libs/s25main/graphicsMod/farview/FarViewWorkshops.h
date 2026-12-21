// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "gameTypes/BuildingType.h"
#include "gameTypes/MapCoordinates.h"
#include <map>
#include <optional>
#include <vector>

class GamePlayer;
class GameWorldBase;
class GlobalGameSettings;
class GameWorldView;
class noBase;
class nobUsual;
namespace graphicsMod::frame {
struct FrameContext;
}

/// The workshops view as a plan as a workshop: the highlighted workshops pulse by their productivity, the work areas of
/// the chosen types (or of the type under the mouse in the window of the workshops) lie on the map with the resources
/// in them lit that their workers use. Display only: it reads the own workshops and what stands on the own land the
/// viewer sees, nothing of other players.
namespace graphicsMod::farView::workshops {

/// The copper of the shimmer of the plan (MapLook.blueprint.glsl, COPPER): the edge and the fill of the work areas
constexpr unsigned AREA_COLOR = 0xFFC97B48;
/// The band of an area ends halfway between the farthest node in its radius and the first beyond
constexpr float AREA_EDGE_BEYOND_NODES = 0.5f;

/// What the workers of a workshop use in its work area
enum class Resource
{
    Trees,      ///< grown trees giving wood (woodcutter)
    YoungTrees, ///< trees still growing (forester)
    Granite,    ///< (quarry)
    Water,      ///< the water the fisher fishes (the fish in it nobody sees)
    Game,       ///< animals that can be hunted (hunter)
    Carcasses,  ///< hunted animals lying dead (skinner)
    Grain,      ///< grain fields (farm)
    Grapes,     ///< vines (vineyard)
    Charcoal    ///< charcoal piles (charburner)
};
/// What the workers of a type use, none for the types without a work area (those working in their building, a mine)
std::optional<Resource> getResource(BuildingType type);
/// The work area of a type with a resource in nodes as the game counts them: the radius of the farmhand (with the
/// addons of the game) or the reach of a hunter and a skinner for animals. Needs the game (the addons).
unsigned getWorkRadius(const GlobalGameSettings& ggs, BuildingType type);

/// A work area of an own workshop: its node, its radius in nodes and what its workers use in it
struct WorkArea
{
    MapPoint pt;
    unsigned radius;
    Resource resource;
};
/// The object is a resource of that kind as the workers use it (a grown tree for wood, a tree still growing for the
/// forester, an animal alive or dead)
bool isResourceOf(Resource resource, const noBase& object);
/// The object drawn at node pt is lit for the viewer (a player number): a resource in one of the areas that use its
/// kind, standing on the own land of the viewer. An animal counts where it stands (pt may be MapPoint::Invalid() for
/// it).
bool isLitIn(const GameWorldBase& world, unsigned viewerId, const std::vector<WorkArea>& areas, MapPoint pt,
             const noBase& object);

/// The value of the setting in its unit: "far_view_workshop_area_percent" as a share, the opacity of the fill of the
/// work areas (0: no areas, no resources lit)
float getAreaShare();
/// Pixels of the world drawn for one pixel of the interface over the map: far the marks keep their size on the screen,
/// near they grow with the world
float getWorldPxPerInterfacePx(const frame::FrameContext& context);

/// The values of the settings in their units
struct PulseParams
{
    float share;   ///< "far_view_workshop_pulse_percent" as a share: the lift of the brightness at full productivity
    float periodS; ///< "far_view_workshop_pulse_period_s": seconds of a pulse at full productivity
};
PulseParams getPulseParams();

/// Seconds of a pulse of a workshop of this productivity (per cent): the period at full productivity, as much longer as
/// it works less, at most the period of a tenth of the productivity
double getPeriod(const PulseParams& params, unsigned productivity);

/// The level of the pulse of a workshop of this productivity (per cent) at its phase (cycles): it rises smoothly from 0
/// at the start of a cycle to the share of the productivity in its middle and falls again. Above 100 per cent as 100.
float getLevel(double phase, unsigned productivity);

/// The phases of the pulses of the workshops, each running on by its own period: a change of the productivity changes
/// the speed of a pulse, never its phase (no jump of the brightness)
class PulseClock
{
public:
    /// The phase (cycles, 0 to 1) of the workshop with this id at seconds, run on from the last call by the period of
    /// its productivity. A workshop not seen before starts at a phase of its id, so that neighbours do not pulse in
    /// step.
    double getPhase(unsigned objId, double periodS, double seconds);
    /// Forgets the workshops not asked for since a while before seconds (gone or out of the view)
    void forget(double seconds);
    size_t size() const { return phases_.size(); }

private:
    struct Phase
    {
        double cycles;
        double seconds;
    };
    std::map<unsigned, Phase> phases_;
};

/// How long the mouse has rested on one thing
class Rest
{
public:
    /// The thing under the mouse now (an object id, 0 for none) at seconds: the seconds it has been under the mouse
    /// without a break (0 for none, and when it has just come)
    double update(unsigned objId, double seconds);

private:
    unsigned objId_ = 0;
    double since_ = 0.;
};

/// The type of workshop under the mouse in the window of the workshops for the player, none elsewhere
using HoveredType = std::optional<BuildingType> (*)(const GamePlayer& player);

/// What the workshops view keeps from frame to frame: the clock of the pulses, the rest of the mouse and the work areas
/// of the frame. The adapter keeps it.
class ViewState
{
public:
    /// The rest of the mouse on a workshop, kept beside the clock of the pulses (farView::reachHover)
    Rest& getMouseRest() { return mouseRest_; }

    /// A new frame of the objects starts in view: the work areas of the own workshops of the chosen types and of the
    /// type getHovered tells are collected, those reaching into the view laid on the overlay as bands (the band of a
    /// fisher fills the water only). Nothing in the mask pass or without the workshops view as a plan.
    void beginFrame(const frame::FrameContext& context, const GameWorldView& view, HoveredType getHovered);

    /// The work areas collected for this frame
    const std::vector<WorkArea>& getAreas() const { return areas_; }

    /// The object drawn at node pt is lit in the work areas of this frame (isLitIn)
    bool isLit(const frame::FrameContext& context, MapPoint pt, const noBase& object) const;

    /// The level of the pulse of a highlighted workshop as it is drawn now: its productivity and the time of the views
    /// (overlay::getSeconds), 0 without the pulse (setting 0)
    float getPulseLevel(const nobUsual& building);

private:
    PulseClock pulses_;
    Rest mouseRest_;
    std::vector<WorkArea> areas_;
};

} // namespace graphicsMod::farView::workshops
