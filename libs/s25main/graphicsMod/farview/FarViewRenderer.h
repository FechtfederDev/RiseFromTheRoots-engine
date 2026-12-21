// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/farview/FarViewMode.h"
#include <array>
#include <string>
#include <vector>

namespace graphicsMod::farView {

/// Number of ranks of a soldier (private to general)
constexpr unsigned NUM_RANKS = 5;
/// Width of a node in world pixels: the radii of the views are given in nodes
constexpr float NODE_WIDTH = 56.f;

/// What a view needs to know of one of the own buildings of the viewer. Read from the game state by FarViewGame, the
/// renderers see nothing else (and so nothing of other players or of the fog of war).
struct BuildingFacts
{
    enum class Kind
    {
        Military,  ///< a military building: soldiersByRank and coinsAccepted are valid
        Production ///< a building that produces: productivity is valid
    };
    Kind kind = Kind::Production;
    /// Foot of the building in world pixels as the objects draw it
    float x = 0.f, y = 0.f;
    /// Colour of the owner (0xAARRGGBB)
    unsigned color = 0;
    std::array<unsigned, NUM_RANKS> soldiersByRank{};
    bool coinsAccepted = false;
    /// Productivity in per cent as the window of the building shows it (0 to 100)
    unsigned productivity = 0;
};

/// A round light of a view, drawn into the glow of the far view: centre and radius in world pixels, strength 0 to 1,
/// colour 0xAARRGGBB (alpha ignored)
struct Spot
{
    float x, y, radius, strength;
    unsigned color;
};

/// The graphic side of a view: what it draws for a building. It knows nothing of how the view got chosen (FarViewMode,
/// the switch of the interface) and nothing of the game state (BuildingFacts).
class Renderer
{
public:
    virtual ~Renderer() = default;
    /// The spots a building adds to the map of the far view in this view
    virtual std::vector<Spot> getSpots(const BuildingFacts& building) const = 0;
    /// Hook for a side panel of the view (stage 2, not used yet): the name of the panel that slides in at the side
    /// while the view is shown, empty for none. A window factory joins it later, the renderers stay without content.
    virtual std::string getSidePanelName() const { return {}; }
};

/// The renderer of a view, nullptr for the views without spots (off and transport: the light of the roads is the
/// transport view)
const Renderer* getRenderer(View view);

} // namespace graphicsMod::farView
