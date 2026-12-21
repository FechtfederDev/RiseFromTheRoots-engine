// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "graphicsMod/farview/FarViewReachPulse.h"
#include "graphicsMod/farview/FarViewRenderer.h"
#include "gameTypes/BuildingQuality.h"
#include "gameTypes/BuildingType.h"
#include <array>
#include <optional>
#include <set>
#include <vector>

namespace graphicsMod::frame {
struct FrameContext;
}

/// The military view as a plan (register far_view_military_plan): on the slate blue map of the blueprint view the own
/// military buildings are highlighted, glow white from below by the power of their troops, the catapults show their
/// reach as a band and the troops of a building stand over it as the symbols of their ranks. Own soldiers walking glow
/// like the wares of the goods and roads view.
///
/// Display only: what is shown is read of the buildings and soldiers of the viewer, nothing of other players.
namespace graphicsMod::farView::militaryPlan {

/// Reach of a catapult in nodes: it throws at buildings fewer than 14 nodes away (nofCatapultMan), so the band ends
/// halfway between the farthest node it reaches and the first it does not
constexpr float CATAPULT_REACH_NODES = 13.5f;

/// The power a headquarters shows, whatever soldiers stand in it: that of the strongest troops (getMilitaryStrength)
constexpr float HEADQUARTERS_POWER = 1.f;

/// The values of the settings in their units
struct Params
{
    float glow;        ///< "far_view_military_glow_percent" as a share
    float band;        ///< "far_view_military_band_percent" as a share
    float troopsScale; ///< "far_view_military_troops_percent" as a share of the size of the symbols
    /// The light under a building is the circle of the map table (FarViewMapTable), its strength the power
    bool hasRuneCircle = false;
    /// "far_view_military_band_rim": the reach of a catapult is a rim (SpotKind::BandRim), not an even band
    bool hasBandRim = false;
    /// The circle bears the ornament of the nation of its building (mapTable::getCircleKind)
    bool hasNationOrnament = false;
    /// The pulse of the reach of a catapult, drawn on its rim (reachPulse::isShown)
    reachPulse::Params pulse;
};
Params getParams();

/// The types of building of the military view, in the order of its window
constexpr std::array<BuildingType, 6> MILITARY_TYPES = {BuildingType::Barracks,   BuildingType::Guardhouse,
                                                        BuildingType::Watchtower, BuildingType::Fortress,
                                                        BuildingType::Catapult,   BuildingType::LookoutTower};

/// The type of building belongs to the military view: the military buildings, the catapult and the lookout tower
bool isMilitaryType(BuildingType type);
/// The type of building is a store of soldiers too: the headquarters, a storehouse, a harbour
bool isStoreType(BuildingType type);

/// What the window of the view chose to highlight: types of building and ranks, each click adding one or taking it out
/// again. A building is highlighted when it is of a type chosen or soldiers of a rank chosen stand in it (the stores
/// too); nothing chosen, all military buildings.
struct Choice
{
    std::set<BuildingType> types;
    std::set<unsigned> ranks;

    bool isEmpty() const { return types.empty() && ranks.empty(); }
    bool hasType(BuildingType type) const { return types.count(type) > 0u; }
    bool hasRank(unsigned rank) const { return ranks.count(rank) > 0u; }
};
/// The choice of the window (kept while the game runs, not in the settings)
const Choice& getChoice();
/// Adds the type to the choice, or takes it out when chosen
void chooseType(BuildingType type);
/// Adds the rank to the choice, or takes it out when chosen
void chooseRank(unsigned rank);
/// Nothing chosen: all military buildings are highlighted
void clearChoice();

/// The building is highlighted in the military view as a plan: it belongs to the viewer (owner and viewer are player
/// numbers), and with nothing chosen it is of a military type (on the map table the headquarters too: who loses it
/// loses the game), else it is of a type chosen or soldiers of a rank chosen stand in it (soldiersByRank, its troops or
/// the soldiers in a store). What others own is never highlighted.
bool isHighlighted(unsigned viewerId, unsigned ownerId, BuildingType type,
                   const std::array<unsigned, NUM_RANKS>& soldiersByRank, const Choice& choice,
                   bool isMapTable = false);

/// The circle of the map table under a headquarters, whoever owns it: that of a fortress at the full power whatever
/// soldiers stand in it, what rises from it in the colour of its owner
Spot getHeadquartersCircle(bool hasNationOrnament, const BuildingFacts& building);

/// The spots of the military view as a plan: a white light on the ground under a military building, the stronger and
/// wider the more power its troops have (getMilitaryStrength), or the circle of the map table of that size with the
/// power as its strength, the same at the full power under a headquarters (getHeadquartersCircle), and the band of the
/// reach of a catapult
class PlanRenderer final : public Renderer
{
public:
    explicit PlanRenderer(const Params& params) : params_(params) {}
    std::vector<Spot> getSpots(const BuildingFacts& building) const override;

private:
    Params params_;
};

/// The light of an own soldier walking at (x, y), its foot as drawn: white on the plan, on the map table (a circle
/// under the buildings) fainter and of the bronze of the circles
Spot getSoldierSpot(const Params& params, float x, float y);
/// The light of a soldier of an enemy at (x, y), his foot as drawn: as large as that of an own one, in the colour of
/// his owner (0xAARRGGBB), as strong as share (above 0 to 1, 1 about as the own on the map table)
Spot getEnemySoldierSpot(float share, float x, float y, unsigned color);

/// A symbol of a soldier over a building: the rank and the middle of its bitmap, in pixels of the world
struct SymbolPlace
{
    unsigned rank;
    PointF centre;
};
/// The symbols of the troops of a building in a row centred over top (the highest ranks first, as the window of the
/// building lists them), each width wide and the next one step further
std::vector<SymbolPlace> getSymbolPlaces(const PointF& top, const std::array<unsigned, NUM_RANKS>& soldiersByRank,
                                         float width, float step);

/// The middle of the ground a building of a size and nation stands on, from its foot in pixels of the world: the circle
/// under it lies round it, as much of it in front of the building as behind it. A hut and a house stand on the ground
/// round their node, a castle and a harbour cover the nodes west, north-west and north-east of it too: its middle lies
/// west of the foot.
PointF getGroundMiddle(BuildingQuality size, Nation nation);

/// The height of the top of a building of a size above its foot, in pixels of the world: where its troops stand (a
/// hut and a mine are some 40 pixels high, a house 55, a castle and a harbour 75)
float getTopHeight(BuildingQuality size);

/// The frame starts: no troops yet
void beginFrame();
/// A highlighted military building of the viewer drawn now, the top of its body at top in pixels of the world
void addTroops(const PointF& top, const std::array<unsigned, NUM_RANKS>& soldiersByRank);
/// Draws the symbols of the troops added this frame over their buildings, after the map look (in the coordinates of
/// the world view; their size stays that of the window of a building whatever the zoom)
void drawTroops(const frame::FrameContext& context);

} // namespace graphicsMod::farView::militaryPlan
