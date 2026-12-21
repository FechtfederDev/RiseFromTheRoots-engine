// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include "Point.h"
#include <cstdint>

class GameWorldBase;
namespace captureMask {
enum class Layer : uint8_t;
}
class noBase;
class TerrainRenderer;
namespace graphicsMod::frame {
struct FrameContext;
}

namespace graphicsMod::farView {

/// An object the world view draws, with its foot at pos: if it is one of the own buildings of the viewer and the far
/// view shows a view that draws for it, the spots of that view go into the overlay of the far view (FarViewOverlay).
/// Reads the game state only, of the buildings of the viewer and nothing of other players (so nothing the fog of war
/// hides).
/// While it lives, what is drawn of an object is highlighted for the colour pass of the map look if the blueprint view
/// shows it so: an own building of the goods chosen in the view
class HighlightScope
{
public:
    HighlightScope(const frame::FrameContext& context, const noBase& object);
    ~HighlightScope();
    HighlightScope(const HighlightScope&) = delete;
    HighlightScope& operator=(const HighlightScope&) = delete;

private:
    bool isHighlighted_ = false;
};

/// The plan look of the far view leaves out the nature of the map drawn in layer (trees, granite, static and
/// environment objects such as ruins and grass): its slate blue map shows only what the economy built and moves
bool hidesObject(const frame::FrameContext& context, captureMask::Layer layer);
void observeObject(const frame::FrameContext& context, const GameWorldBase& world, const noBase& object,
                   const DrawPoint& pos);

/// The glow of a building reaches into the screen from beyond its edge: the buildings of the viewer in the ring of
/// nodes round [firstPt, lastPt] (the nodes the world view draws, the world view draws the ring not) add their spots
/// too, else a glow comes and goes at the edge of the drawn nodes when the map scrolls. The ring is as wide as the
/// reach of the glow of the view shown; no view, no ring. offset is the one of the world view (as for DrawPoint of a
/// node).
void observeSurroundings(const frame::FrameContext& context, const GameWorldBase& world,
                         const TerrainRenderer& terrainRenderer, const DrawPoint& offset, const Position& firstPt,
                         const Position& lastPt);

} // namespace graphicsMod::farView
