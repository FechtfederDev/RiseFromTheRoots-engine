// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/farview/FarViewRenderer.h"
#include "gameTypes/BuildingType.h"

namespace graphicsMod::farView {

/// Colour of a building that runs badly (0 per cent) and one that runs well (100 per cent), 0xAARRGGBB
constexpr unsigned PRODUCTIVITY_BAD_COLOR = 0xFFD9382B;
constexpr unsigned PRODUCTIVITY_GOOD_COLOR = 0xFF4CC45A;

/// Colour of the spot of a building with this productivity in per cent (0 to 100, more counts as 100): from red over
/// orange and yellow to green, the colours between by their shares
unsigned getProductivityColor(unsigned productivity);

/// A building of this type is a workshop: one of the types the window of the productivities of the game lists (the
/// catapult, the lookout tower, the military buildings and the stores are none)
bool isWorkshop(BuildingType type);

/// The workshops view as a plan highlights the own buildings of this type
bool isHighlightedWorkshop(BuildingType type);

/// The economy view: a spot under every production building, red where it runs badly, green where it runs well
class EconomyRenderer final : public Renderer
{
public:
    /// radius of the spot in nodes, opacity from 0 to 1
    EconomyRenderer(float spotRadiusNodes, float opacity) : spotRadiusNodes_(spotRadiusNodes), opacity_(opacity) {}
    std::vector<Spot> getSpots(const BuildingFacts& building) const override;

private:
    float spotRadiusNodes_, opacity_;
};

} // namespace graphicsMod::farView
