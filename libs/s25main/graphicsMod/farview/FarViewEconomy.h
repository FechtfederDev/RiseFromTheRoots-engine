// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/farview/FarViewRenderer.h"
#include "gameTypes/BuildingType.h"
#include <cstdint>
#include <vector>

enum class GO_Type : uint16_t;

namespace graphicsMod::farView {

/// Colour of a building that runs badly (0 per cent) and one that runs well (100 per cent), 0xAARRGGBB
constexpr unsigned PRODUCTIVITY_BAD_COLOR = 0xFFD9382B;
constexpr unsigned PRODUCTIVITY_GOOD_COLOR = 0xFF4CC45A;

/// Share of the full productivity of a building with this productivity in per cent (more counts as full)
double getProductivityShare(unsigned productivity);

/// How the workshops view shows the productivity of a building (register far_view_workshop_look)
enum class EconomyLook : unsigned
{
    Traffic,    ///< a soft spot from red over orange and yellow to green
    Patina,     ///< a soft spot from the red brown of oxidised copper over bare copper to verdigris
    CopperGlow, ///< a soft glow of copper, brighter the better the building works, turning red below a third
    Plinth      ///< a plate engraved in bronze under the building, a gauge round it from red over green to verdigris
};
constexpr unsigned NUM_ECONOMY_LOOKS = 4;
/// The look of the register (far_view_workshop_look)
EconomyLook getEconomyLook();

/// The ornament engraved on the plate of the look Plinth (register far_view_workshop_plinth_ornament)
enum class PlinthOrnament : unsigned
{
    Gears,
    Ears
};
/// Half the width of the plate of the look Plinth by default in world pixels (that of far_view_workshop_plinth_px): a
/// little more than a node, the plates of neighbours stay apart
constexpr float DEFAULT_PLINTH_RADIUS_PX = 64.f;
/// The plate of the look Plinth: half its width in world pixels and its ornament
struct PlinthParams
{
    float radiusPx;
    PlinthOrnament ornament;
};
/// The plate of the registers (far_view_workshop_plinth_px, far_view_workshop_plinth_ornament)
PlinthParams getPlinthParams();

/// Colour of the spot of a building with this productivity in per cent (0 to 100, more counts as 100) in a look: the
/// colours between the steps of the look by their shares (Traffic: red over orange and yellow to green)
unsigned getProductivityColor(unsigned productivity, EconomyLook look = EconomyLook::Traffic);

/// A building of this type is a workshop: one of the types the window of the productivities of the game lists (the
/// catapult, the lookout tower, the military buildings and the stores are none)
bool isWorkshop(BuildingType type);
/// An object of this type is a building of the class nobUsual or of one derived from it (the shipyard, the temple):
/// every workshop is one, and the catapult and the lookout tower
bool isUsualBuilding(GO_Type got);

/// The types of workshops chosen in the tab of the workshops of the economy view (economyPanel), in the order they were
/// chosen. The choice lasts while the game runs, it is not saved.
const std::vector<BuildingType>& getChosenWorkshops();
bool hasChosenWorkshops();
bool isChosenWorkshop(BuildingType type);
/// Adds a type of workshop to the chosen ones, or takes it out if it was chosen
void chooseWorkshop(BuildingType type);
/// No type is chosen any more
void clearChosenWorkshops();

/// The economy view shows the gauge of the productivity over every own workshop while nothing is chosen in the tab
/// shown: the state of the button both tabs have, on each time the view opens (chain::leave), not saved
bool showsAllProductivity();
void setAllProductivity(bool isShown);

/// The workshops view as a plan highlights the own buildings of this type: the chosen workshops, all with none chosen
bool isHighlightedWorkshop(BuildingType type);
/// The workshops view as a plan lays the spot of the productivity under the own buildings of this type: all with none
/// chosen, the chosen workshops only with some
bool hasProductivitySpot(BuildingType type);

/// The economy view: a spot under every production building, red where it runs badly, green where it runs well
class EconomyRenderer final : public Renderer
{
public:
    /// radius of the spot in nodes, opacity from 0 to 1, the look of the productivity and the plate of the look Plinth
    EconomyRenderer(float spotRadiusNodes, float opacity, EconomyLook look = EconomyLook::Traffic,
                    PlinthParams plinth = {DEFAULT_PLINTH_RADIUS_PX, PlinthOrnament::Gears})
        : spotRadiusNodes_(spotRadiusNodes), opacity_(opacity), look_(look), plinth_(plinth)
    {}
    std::vector<Spot> getSpots(const BuildingFacts& building) const override;

private:
    float spotRadiusNodes_, opacity_;
    EconomyLook look_;
    PlinthParams plinth_;
};

} // namespace graphicsMod::farView
