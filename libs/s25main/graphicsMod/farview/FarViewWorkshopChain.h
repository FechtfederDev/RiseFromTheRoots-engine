// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include <vector>

/// What the types of workshops need and make, from which the economy view builds its chain
/// (graphicsMod::farView::chain)
namespace graphicsMod::farView::workshopChain {

/// The goods a type of building needs (it consumes them in the chain of the good)
std::vector<GoodType> getInputs(BuildingType type);
/// The goods a type of building makes
std::vector<GoodType> getOutputs(BuildingType type);
/// The types of buildings that make the good (no stores)
std::vector<BuildingType> getProducers(GoodType good);
/// The types of buildings that need the good straight on (no stores)
std::vector<BuildingType> getConsumers(GoodType good);

} // namespace graphicsMod::farView::workshopChain
