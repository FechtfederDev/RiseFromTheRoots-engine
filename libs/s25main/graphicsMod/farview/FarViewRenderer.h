// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/farview/FarViewMode.h"
#include "gameTypes/BuildingQuality.h"
#include "gameTypes/Nation.h"
#include <array>
#include <string>
#include <vector>

namespace graphicsMod::farView {

/// Number of ranks of a soldier (private to general)
constexpr unsigned NUM_RANKS = 5;
/// Width of a node in world pixels: the radii of the views are given in nodes
constexpr float NODE_WIDTH = 56.f;

/// What a building is in the chain of a good (the goods and roads view)
enum class ChainRole
{
    None,
    Supplier, ///< makes what the producers need
    Producer, ///< makes the good
    Consumer, ///< needs the good
    Store     ///< holds the good
};

/// What a view needs to know of one of the own buildings of the viewer. Read from the game state by FarViewGame, the
/// renderers see nothing else (and so nothing of other players or of the fog of war).
struct BuildingFacts
{
    enum class Kind
    {
        Military,    ///< a military building: soldiersByRank is valid
        Production,  ///< a building that produces: productivity is valid
        Chain,       ///< a building in the chain of the chosen good: role, stage and stored are valid
        Catapult,    ///< a catapult: only where it stands
        Headquarters ///< a headquarters: only where it stands and whose it is, nothing of its soldiers
    };
    Kind kind = Kind::Production;
    /// Foot of the building in world pixels as the objects draw it
    float x = 0.f, y = 0.f;
    /// Size of the building: how much ground it covers behind its foot
    BuildingQuality size = BuildingQuality::Hut;
    /// Nation of the building as the game draws it (that of its builder, also when taken by another player)
    Nation nation = Nation::Romans;
    /// Colour of the owner (0xAARRGGBB)
    unsigned color = 0;
    std::array<unsigned, NUM_RANKS> soldiersByRank{};
    /// Phase of the pulse of the building in cycles (0 to 1), from the clock of its view (mapTable::getPulsePhase)
    float pulsePhase = 0.f;
    /// Productivity in per cent as the window of the building shows it (0 to 100)
    unsigned productivity = 0;
    ChainRole role = ChainRole::None;
    /// Stage along the flow of the good (suppliers by their links before the producers negative)
    int stage = 0;
    /// Pieces of the good a store holds
    unsigned stored = 0;
};

/// What a Spot looks like on the map
enum class SpotKind : unsigned
{
    Round, ///< a soft round light of the colour, on the ground only (radius in world pixels)
    Band,  ///< an even band of a reach with a fixed edge, on the ground only (radius in nodes as the game counts them)
    WaterBand,   ///< a band as Band whose fill lies on the water only, its edge everywhere
    RuneCircle,  ///< the pulsing circle of the map table on the ground (radius in whole world pixels, its fraction the
                 ///< phase of the pulse, strength the power)
    BandRim,     ///< a band as Band without its fill: a strong edge with a glow inwards (strength that of the glow)
    EnemyMark,   ///< the mark of the map table under a military building of an enemy (radius in world pixels, strength
                 ///< its opacity)
    PlinthGears, ///< the plate of a workshop on the map table with a ring of gears, on the ground only (radius
                 ///< across in whole world pixels, half of it in depth, its fraction the productivity; strength the
                 ///< opacity)
    PlinthEars,  ///< the plate as PlinthGears with a ring of ears of corn
    /// The circle as RuneCircle with an ornament of a nation between its rings instead of the ticks: a meander (the
    /// Romans), a zigzag over triangles (the Africans), waves of the sea as scales (the Japanese), rosettes (the
    /// Babylonians). The ticks of RuneCircle are those of the Vikings.
    CircleMeander,
    CircleZigzag,
    CircleWaves,
    CircleRosettes,
    /// The reach as BandRim with a pulse of light running out to its rim (FarViewReachPulse, radius in nodes, strength
    /// in whole percent with the phase of the pulse as the fraction)
    BandPulse,
    /// The pulse of BandPulse alone, without a rim: the light runs out up to the line drawn along the reach
    /// (FarViewReachHover)
    PulseFront
};

/// A mark of a view on the map, drawn by the overlay of the far view (FarViewOverlay): centre in world pixels, radius
/// (pixels or nodes by the kind), strength 0 to 1 (its meaning by the kind), colour 0xAARRGGBB (alpha ignored)
struct Spot
{
    float x, y, radius, strength;
    unsigned color;
    SpotKind kind = SpotKind::Round;
    /// A circle of the map table: the color is only that of what rises from it (the ornament risen, the sparks and the
    /// motes), the circle on the ground stays bronze
    bool risesInColor = false;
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

/// The renderer of a view, nullptr for the views without spots (off, the blueprint and transport without its plan: the
/// light of the roads is the transport view)
/// The radius of a circle in whole pixels with the phase of its pulse as the fraction (SpotKind::RuneCircle and the
/// plates of the workshops)
float packRadiusAndPhase(float radiusPx, float phase);

} // namespace graphicsMod::farView
