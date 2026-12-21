// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include "Point.h"
#include "graphicsMod/farview/FarViewMapTable.h"
#include "graphicsMod/farview/FarViewMilitaryPlan.h"
#include "graphicsMod/frame/SpriteDraw.h"
#include "gameTypes/MapCoordinates.h"
#include <glad/glad.h>
#include <cstdint>
#include <optional>
#include <vector>

class GameWorldBase;
class GameWorldViewer;
class glArchivItem_Bitmap;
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
namespace graphicsMod::farView::goods {
class Threads;
}
namespace graphicsMod::farView::workshops {
class ViewState;
}

namespace graphicsMod::farView {

/// An object the world view draws, with its foot at pos: if it is one of the own buildings of the viewer and the far
/// view shows a view that draws for it, the spots of that view go into the overlay of the far view (FarViewOverlay).
/// Reads the game state only, of the buildings of the viewer and nothing of other players (so nothing the fog of war
/// hides).
/// While it lives, what is drawn of an object at node pt (MapPoint::Invalid() for a figure that knows its own) is
/// highlighted for the colour pass of the map look if the plan look shows it so: a building of the viewer the view
/// highlights (isHighlightedBuilding), in the economy view also a resource lit in a work area of workshopView
/// (workshops::ViewState::isLit). A worker at work in its building is highlighted with it (getShownObject)
class HighlightScope
{
public:
    HighlightScope(const frame::FrameContext& context, const noBase& object, MapPoint pt,
                   const workshops::ViewState& workshopView);
    ~HighlightScope();
    HighlightScope(const HighlightScope&) = delete;
    HighlightScope& operator=(const HighlightScope&) = delete;
    /// The object is highlighted: it is drawn even where the plan look leaves out the nature (hidesObject)
    bool isHighlighted() const { return isHighlighted_; }

private:
    bool isHighlighted_ = false;
};

/// GameWorldView draws a flag: in the economy view as a plan the wares of the chain lying at a flag on the own land of
/// the viewer keep their colour and glow (chain::isLit), the other wares and the flag do not
class FlagWaresScope
{
public:
    FlagWaresScope(const frame::FrameContext& context, const noBase& object);
    ~FlagWaresScope();
    FlagWaresScope(const FlagWaresScope&) = delete;
    FlagWaresScope& operator=(const FlagWaresScope&) = delete;

    /// The flag has wares the view lights: while the scope lives, the object hook of the adapter tells lightWare of
    /// each bitmap the flag draws
    bool isActive() const { return isActive_; }
    /// Highlights the bitmap of a ware drawn with its origin at origin if it is one of the chosen goods, as the flag
    /// draws them one by one
    static void lightWare(const glArchivItem_Bitmap& bmp, const Position& origin);

private:
    bool isActive_ = false;
};

/// GameWorldView draws a figure at pos: in the economy view as a plan a carrier (a donkey, a boat) carrying a ware that
/// is lit (chain::isLit) keeps its colour and glows where it is drawn (walking, as far on its way as its Draw puts it).
/// While it lives, what is drawn is highlighted.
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

/// How the military view as a plan lights a soldier: he keeps his colours as much as highlight (above 0 to 1) and has
/// spot round him
struct SoldierLight
{
    float highlight;
    Spot spot;
};
/// The settings the soldiers are lit by: those of the plan and of the map table
struct SoldierLighting
{
    militaryPlan::Params plan;
    mapTable::Params table;
};
/// How the military view as a plan lights a soldier of the player ownerId with his foot at foot for the viewer, who
/// sees his node as visibility: an own soldier keeps his colours and has the light of the plan
/// (militaryPlan::getSoldierSpot); one of a player the viewer is not allied with, seen now, while the map table lights
/// them (mapTable::lightsEnemySoldier), keeps his colours as much as set and glows in the colour of his owner
/// (militaryPlan::getEnemySoldierSpot); std::nullopt: not lit
std::optional<SoldierLight> getSoldierLight(const GameWorldBase& world, const SoldierLighting& lighting,
                                            unsigned viewerId, unsigned ownerId, Visibility visibility,
                                            const PointF& foot);

/// The two soldiers of a fight are drawn by the fight at its node (GO_Type::Fighting), not as figures. Told of the
/// sprites of the fight one by one, it highlights those of each fighter (by the colour of his player, a sprite without
/// one as the sprite before it: his armour) as he is lit and keeps where he is drawn for his spot.
class FightLight final
{
public:
    /// A fighter drawn in the colour of his player, lit as light (with his foot at the node; std::nullopt: not lit)
    struct Fighter
    {
        unsigned color;
        std::optional<SoldierLight> light;
    };
    /// The fight drawn at pos (its node)
    FightLight(const DrawPoint& pos, std::vector<Fighter> fighters);
    /// A sprite in playerColor (0: none) is drawn from numVertices vertices of arrays (nullptr: not known), told by the
    /// object hook of the adapter
    void onSprite(unsigned playerColor, const frame::SpriteArrays* arrays, GLsizei numVertices);
    /// How much the sprite told last is highlighted, 0 not
    float getHighlight() const;
    /// The spots of the lit fighters drawn so far, each at his side of the node: of two the one drawn first stands left
    /// (as the fight draws them), a single one (dying) at the side his sprite is drawn
    std::vector<Spot> getSpots() const;

private:
    struct Drawn
    {
        size_t fighter;
        bool isLeft;
    };
    DrawPoint pos_;
    std::vector<Fighter> fighters_;
    std::vector<Drawn> drawn_;
    std::optional<size_t> current_;
};

/// GameWorldView draws a figure at pos standing on pt (MapPoint::Invalid(): walking, at his position): in the military
/// view as a plan a soldier walking (to a building, to an attack, to defend) that is lit (getSoldierLight) keeps his
/// colour and glows where he is drawn (walking, as far on his way as his Draw puts him), a soldier fighting the same at
/// his side of the fight (FightLight). While it lives, what is drawn of him is highlighted.
class SoldierScope
{
public:
    SoldierScope(const frame::FrameContext& context, const noBase& figure, const DrawPoint& pos, MapPoint pt);
    ~SoldierScope();
    SoldierScope(const SoldierScope&) = delete;
    SoldierScope& operator=(const SoldierScope&) = delete;
    /// The fight drawn, its fighters lit: the object hook of the adapter tells it of each sprite while the scope lives.
    /// nullptr for none.
    FightLight* getFight() { return fight_ ? &*fight_ : nullptr; }

private:
    bool isLit_ = false;
    std::optional<FightLight> fight_;
};

/// The object is one of the buildings the plan look of the far view highlights for the viewer (a player number): an
/// own building in the chain of the economy view (a store only with the goods chosen, holding some of them), every own
/// workshop while nothing is chosen and the productivity of all is shown, or an own military building in the military
/// view as a plan (on its map table the own headquarters too)
bool isHighlightedBuilding(unsigned viewerId, const noBase& object);

/// The object whose highlight the sprites of object, drawn at node pt, take: for a worker standing in its building the
/// building, as it draws parts of it (the turning sails of the mill, the catapult on the roof, the work in the
/// windows), otherwise the object itself. pt is invalid for a figure on its way.
const noBase& getShownObject(const GameWorldBase& world, const noBase& object, MapPoint pt);

/// The plan look of the far view leaves out the nature of the map drawn in layer (trees, granite, static and
/// environment objects such as ruins and grass): its slate blue map shows only what the economy built and moves
bool hidesObject(const frame::FrameContext& context, captureMask::Layer layer);
/// As hidesObject for an object of the type got on a node of the map: the economy view and the military view as a plan
/// leave out the signs of the geologists too, they stand in the way of the chains of goods and of the circles
bool hidesObject(const frame::FrameContext& context, captureMask::Layer layer, GO_Type got);

/// The flags glow in the colour of their player only where the far map shows the roads: in the economy view (and
/// without the views, where the far map is the light of the roads alone), not over the other views
bool glowsFlags();
/// The economy view as a plan: the own flags drawn go into threads for its threads and the lights of its flow, the own
/// buildings of its chain give the light of their roles and its workshops their gauges; the military view as a plan:
/// the light of the own military buildings, on its map table the circles of the headquarters
void observeObject(const frame::FrameContext& context, goods::Threads& threads, const GameWorldBase& world,
                   const noBase& object, const DrawPoint& pos);

/// The glow of a building reaches into the screen from beyond its edge: the buildings of the viewer in the ring of
/// nodes round [firstPt, lastPt] (the nodes the world view draws, the world view draws the ring not) add their spots
/// too, else a glow comes and goes at the edge of the drawn nodes when the map scrolls. The ring is as wide as the
/// reach of the glow of the view shown; no view, no ring. offset is the one of the world view (as for DrawPoint of a
/// node).
/// How much a building of another player is highlighted (mapLook::setHighlight), 0 not: a military building, catapult
/// or headquarters of a player the viewer is not allied with, where the viewer sees it now (visibility of its node),
/// while the map table highlights enemies (mapTable::highlightsEnemy). The same for every such building, nothing of its
/// troops; never a light, a band or the troops of a building of another player.
float getEnemyHighlight(const GameWorldBase& world, const mapTable::Params& params, unsigned viewerId,
                        Visibility visibility, const noBaseBuilding& building);
/// The mark of an enemy instead of the highlight (mapTable::marksEnemy) for such a building of another player at foot
/// (world pixels), round the middle of its ground in the colour of its owner; the same for every such building, but a
/// headquarters bears the circle of the own one in its place (militaryPlan::getHeadquartersCircle), it too the same
/// whatever its troops
std::optional<Spot> getEnemyMark(const GameWorldBase& world, const mapTable::Params& params, unsigned viewerId,
                                 Visibility visibility, const noBaseBuilding& building, const PointF& foot);

/// The grid of the map table follows the ground and the zones of the land lie on it: the altitudes of the nodes the
/// world view draws for viewer ([firstPt, lastPt], a node more round them) and their zones for the frame
/// (mapTable::GroundTexture::setNodes of ground), none while neither is shown
void observeGround(mapTable::GroundTexture& ground, const GameWorldViewer& viewer, const Position& firstPt,
                   const Position& lastPt);

void observeSurroundings(const frame::FrameContext& context, goods::Threads& threads, const GameWorldBase& world,
                         const TerrainRenderer& terrainRenderer, const DrawPoint& offset, const Position& firstPt,
                         const Position& lastPt);

} // namespace graphicsMod::farView
