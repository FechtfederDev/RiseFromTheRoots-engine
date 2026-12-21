// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include "Point.h"
#include "graphicsMod/SpriteHook.h"
#include "graphicsMod/farview/FarViewMapTable.h"
#include "gameTypes/MapCoordinates.h"
#include <cstdint>
#include <optional>

class GameWorldBase;
enum class GO_Type : uint16_t;
namespace captureMask {
enum class Layer : uint8_t;
}
class noBase;
class noBaseBuilding;
class TerrainRenderer;
enum class Visibility : uint8_t;
namespace graphicsMod::frame {
struct FrameContext;
}

namespace graphicsMod::farView {

/// An object the world view draws, with its foot at pos: if it is one of the own buildings of the viewer and the far
/// view shows a view that draws for it, the spots of that view go into the overlay of the far view (FarViewOverlay).
/// Reads the game state only, of the buildings of the viewer and nothing of other players (so nothing the fog of war
/// hides).
/// While it lives, what is drawn of an object at node pt (MapPoint::Invalid() for a figure that knows its own) is
/// highlighted for the colour pass of the map look if the plan look shows it so: a building of the viewer the view
/// highlights (isHighlightedBuilding), in the workshops view also a resource lit in a work area (workshops::isLit)
class HighlightScope
{
public:
    HighlightScope(const frame::FrameContext& context, const noBase& object, MapPoint pt);
    ~HighlightScope();
    HighlightScope(const HighlightScope&) = delete;
    HighlightScope& operator=(const HighlightScope&) = delete;
    /// The object is highlighted: it is drawn even where the plan look leaves out the nature (hidesObject)
    bool isHighlighted() const { return isHighlighted_; }

private:
    bool isHighlighted_ = false;
};

/// GameWorldView draws a flag: in the goods and roads view as a plan the wares of the chosen goods lying at a flag on
/// the own land of the viewer keep their colour and glow (goods::isLit), the other wares and the flag do not
class FlagWaresScope
{
public:
    FlagWaresScope(const frame::FrameContext& context, const noBase& object);
    ~FlagWaresScope();
    FlagWaresScope(const FlagWaresScope&) = delete;
    FlagWaresScope& operator=(const FlagWaresScope&) = delete;

private:
    /// Highlights the bitmaps of the wares of the chosen goods as the flag draws them, one by one
    class Light final : public spriteHook::Replacement
    {
    public:
        bool replace(const glArchivItem_Bitmap& bmp, const Position& origin, unsigned color) override;
    };
    std::optional<Light> light_;
    std::optional<spriteHook::ReplaceScope> scope_;
};

/// GameWorldView draws a figure at pos: in the goods and roads view as a plan a carrier (a donkey, a boat) carrying a
/// ware that is lit (goods::isLit) keeps its colour and glows where it is drawn (walking, as far on its way as its Draw
/// puts it). While it lives, what is drawn is highlighted.
class CarrierScope
{
public:
    CarrierScope(const frame::FrameContext& context, const noBase& figure, const DrawPoint& pos);
    ~CarrierScope();
    CarrierScope(const CarrierScope&) = delete;
    CarrierScope& operator=(const CarrierScope&) = delete;

private:
    bool isLit_ = false;
};

/// GameWorldView draws a figure at pos: in the military view as a plan an own soldier walking (to a building, to an
/// attack, to defend) keeps his colour and glows where he is drawn (walking, as far on his way as his Draw puts him).
/// While it lives, what is drawn is highlighted.
class SoldierScope
{
public:
    SoldierScope(const frame::FrameContext& context, const noBase& figure, const DrawPoint& pos);
    ~SoldierScope();
    SoldierScope(const SoldierScope&) = delete;
    SoldierScope& operator=(const SoldierScope&) = delete;

private:
    bool isLit_ = false;
};

/// The object is one of the buildings the plan look of the far view highlights for the viewer (a player number): an
/// own building of the goods chosen in the view, or an own military building in the military view as a plan
bool isHighlightedBuilding(unsigned viewerId, const noBase& object);

/// The plan look of the far view leaves out the nature of the map drawn in layer (trees, granite, static and
/// environment objects such as ruins and grass): its slate blue map shows only what the economy built and moves
bool hidesObject(const frame::FrameContext& context, captureMask::Layer layer);
/// As hidesObject for an object of the type got on a node of the map: the goods and roads view and the military view as
/// a plan leave out the signs of the geologists too, they stand in the way of the chains of goods and of the circles
bool hidesObject(const frame::FrameContext& context, captureMask::Layer layer, GO_Type got);

/// The flags glow in the colour of their player only where the far map shows the roads: in the view of the goods and
/// roads (and without the views, where the far map is the light of the roads alone), not over the other views
bool glowsFlags();
void observeObject(const frame::FrameContext& context, const GameWorldBase& world, const noBase& object,
                   const DrawPoint& pos);

/// The glow of a building reaches into the screen from beyond its edge: the buildings of the viewer in the ring of
/// nodes round [firstPt, lastPt] (the nodes the world view draws, the world view draws the ring not) add their spots
/// too, else a glow comes and goes at the edge of the drawn nodes when the map scrolls. The ring is as wide as the
/// reach of the glow of the view shown; no view, no ring. offset is the one of the world view (as for DrawPoint of a
/// node).
/// How much a building of another player is highlighted (mapLook::setHighlight), 0 not: a military building or
/// catapult of a player the viewer is not allied with, where the viewer sees it now (visibility of its node), while the
/// map table highlights enemies (mapTable::highlightsEnemy). The same for every such building, nothing of its troops;
/// never a light, a circle, a band or the troops of a building of another player.
float getEnemyHighlight(const GameWorldBase& world, const mapTable::Params& params, unsigned viewerId,
                        Visibility visibility, const noBaseBuilding& building);
/// The mark of an enemy instead of the highlight (mapTable::marksEnemy) for such a building of another player at foot
/// (world pixels), round the middle of its ground in the colour of its owner; the same for every such building
std::optional<Spot> getEnemyMark(const GameWorldBase& world, const mapTable::Params& params, unsigned viewerId,
                                 Visibility visibility, const noBaseBuilding& building, const PointF& foot);

/// The grid of the map table follows the ground: the altitudes of the nodes the world view draws ([firstPt, lastPt],
/// a node more round them) for the frame (mapTable::setGround), none while the grid is not shown
void observeGround(const GameWorldBase& world, const TerrainRenderer& terrainRenderer, const Position& firstPt,
                   const Position& lastPt);

void observeSurroundings(const frame::FrameContext& context, const GameWorldBase& world,
                         const TerrainRenderer& terrainRenderer, const DrawPoint& offset, const Position& firstPt,
                         const Position& lastPt);

} // namespace graphicsMod::farView
