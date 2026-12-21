// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "CaptureMask.h"
#include "DrawPoint.h"
#include "graphicsMod/CastShadow.h"
#include "graphicsMod/FloatingAid.h"
#include "graphicsMod/GBuffer.h"
#include "graphicsMod/ObjectList.h"
#include "graphicsMod/SpriteHook.h"
#include "graphicsMod/WallLight.h"
#include "graphicsMod/core/UnwindCheck.h"
#include "graphicsMod/farview/FarViewGame.h"
#include "graphicsMod/lavafoot/LavaFoot.h"
#include "graphicsMod/millsails/MillSails.h"
#include "graphicsMod/wind/ForestWind.h"
#include "graphicsMod/wind/TreePace.h"
#include "hd/HdAssets.h"
#include "gameTypes/MapCoordinates.h"
#include <optional>

class FOWObject;
class GameWorldBase;
class GameWorldView;
class GameWorldViewer;
class noBase;

namespace graphicsMod::fire {
struct Stats;
} // namespace graphicsMod::fire
namespace graphicsMod::smoke {
struct Stats;
} // namespace graphicsMod::smoke

/// Object hook of the graphics mod (adapter): the one place where GameWorldView hands the objects of the world it draws
/// to the mod. GameWorldView opens a scope around every object it draws (node objects, figures, objects in the fog of
/// war, boundary stones, the catapult stone) and marks the begin and the end of the objects. The scopes set what the
/// parts of the mod need while the object is drawn:
///
/// - the layer of the mask of the capture mode (captureMask),
/// - the node of the object for the wall light and the G-buffer (wallLight::NodeScope, gbuffer::NodeScope and
///   gbuffer::FigureScope),
/// - the ships for their wake (shipWake), before the terrain,
/// - how the object casts its shadow (castShadow): objects whose whole drawing casts with their foot (signs, static
///   objects, building sites, ship yards, trees in the fog of war) get their Caster here, fields their Receiver, and
///   buildings a BodyScope for their image, granite a RockScope, the nature of the map an EdgeScope. Figures, ships
///   and buildings (mill sails, pigs) get an OwnShadowScope: their sprites cast where they draw a shadow bitmap of
///   the original on their own,
/// - the sprites of the original that an effect of the mod replaces (spriteHook::ReplaceScope): the smoke of working
///   buildings and charcoal piles (smoke::Renderer::draw), the fire sprites of a noFire (the charred heap, then
///   fire::Renderer::draw); the hook owns both renderers and releases them with the GL context,
/// - the HD variant of a tree and of the decoration of the map (environment and static objects, granite), chosen by
///   their node (hdAssets::VariantScope and hdAssets::NodeVariantScope, switch hd_variants),
/// - the smooth sway of a tree with HD images (treePace::TreeScope, switch tree_smooth),
/// - the object list of the mask pass (objectList): the image records its objects, the mask pass of the same frame
///   draws the list instead of going through the objects again (beginObjects),
/// - whether granite and the decoration of the map stand in lava (lavaFoot).
///
/// Display only: the scopes read the objects, never change them, and do nothing while the parts are switched off. The
/// objects themselves know nothing of the mod.
namespace graphicsMod::objectHook {

/// GameWorldView::Draw, before the terrain: the ships of all players the viewer sees (Visibility::Visible at the node a
/// ship is drawn at), in the view or not, leave their trail for the wake on the water (shipWake::observeShip) at the
/// position they are drawn at; the part of the world drawn now (nodes firstPt to lastPt) is its view. Nothing while
/// the wake is off. now: game seconds (default graphicsMod::gameTime)
void observeShips(const GameWorldViewer& viewer, const Position& firstPt, const Position& lastPt);
void observeShips(const GameWorldViewer& viewer, const Position& firstPt, const Position& lastPt, double now);

/// GameWorldView::Draw: after the terrain and the roads, before the objects (cast shadows take the ground snapshot).
/// In an image of the world the object list records the objects if a mask pass asked for it. In a mask whose image
/// recorded them the objects are drawn from the list: returns false, GameWorldView does not draw them itself.
bool beginObjects(const GameWorldView& view);
/// GameWorldView::Draw: after the objects, before the world look is applied (cast shadows, bodies of the G-buffer)
void endObjects();

/// Margin pass of the G-buffer (gbuffer::MaskScope::drawMargin, after GameWorldView::Draw in the mask pass): the
/// terrain heights and the objects of the strips left of and above the view, with the matrices of GameWorldView::Draw
/// (the margin pass moves the projection only)
void drawGBufferMargin(const GameWorldView& view);

/// Plumes of the rendered smoke and their CPU time since the last call (for the status)
smoke::Stats takeSmokeStats();
/// Fires and plumes of the rendered fire and their CPU time since the last call (for the status)
fire::Stats takeFireStats();
/// The cast shadows of the objects (owned by the hook, released with the GL context)
const castShadow::Renderer& getCastShadows();

/// After the world look: the signs between the objects of the image (symbols of the construction aid, signLayer)
void drawSigns();

/// GameWorldView::drawObject: the object at node pt, drawn at pos. Left by an exception, the effects of the mod that
/// follow the object (the flames of a fire) are not drawn.
class NodeScope
{
public:
    NodeScope(const GameWorldBase& world, MapPoint pt, const DrawPoint& pos, noBase& obj);
    ~NodeScope();
    NodeScope(const NodeScope&) = delete;
    NodeScope& operator=(const NodeScope&) = delete;
    /// GameWorldView draws the object (the plan look of the far view leaves out the nature of the map)
    bool isObjectDrawn() const { return isObjectDrawn_; }

private:
    /// While it lives, the far view lights the wares of a flag as the flag draws them (farView::FlagWaresScope), it
    /// replaces none of them
    class FlagWaresLight final : public spriteHook::Replacement
    {
    public:
        FlagWaresLight();
        bool replace(const glArchivItem_Bitmap& bmp, const Position& origin, unsigned color) override;

    private:
        spriteHook::ReplaceScope scope_;
    };

    objectList::Scope list_;
    captureMask::ScopedLayer maskLayer_;
    wallLight::NodeScope wallLight_;
    gbuffer::NodeScope gbuffer_;
    farView::HighlightScope highlight_;
    farView::FlagWaresScope flagWares_;
    std::optional<FlagWaresLight> flagWaresLight_;
    std::optional<castShadow::Caster> caster_;
    std::optional<castShadow::Receiver> receiver_;
    std::optional<castShadow::BodyScope> body_;
    std::optional<castShadow::FacadeScope> facade_;
    std::optional<castShadow::OwnShadowScope> ownShadow_;
    std::optional<castShadow::RockScope> rock_;
    std::optional<castShadow::EdgeScope> edge_;
    std::optional<castShadow::DecoScope> deco_;
    /// Plumes of smoke drawn before the object (objects that can smoke, while the object list records)
    std::optional<unsigned> plumes_;
    /// Smoke or fire of the mod instead of sprites of the object
    std::optional<spriteHook::ReplaceScope> effects_;
    /// HD variant of a tree
    std::optional<hdAssets::VariantScope> variant_;
    /// HD variant of the decoration of the map and of granite, each of its graphics among its own variants
    std::optional<hdAssets::NodeVariantScope> decoVariant_;
    /// Granite and the decoration of the map standing in lava
    std::optional<lavaFoot::NodeScope> lavaFoot_;
    /// A tree leaning in the gusts
    std::optional<forestWind::TreeScope> wind_;
    /// A tree swaying smoothly
    std::optional<treePace::TreeScope> pace_;
    /// An object whose ground patch was drawn before the objects draws its body only
    std::optional<spriteHook::BodyScope> patchBody_;
    /// The idle catapult on the roof of a catapult house sits on its HD body
    std::optional<spriteHook::AttachmentScope> attachment_;
    bool isObjectDrawn_;
    UnwindCheck unwind_;
};

/// GameWorldView::drawFigures and the objects drawn between the rows: the figure (settler, animal, ship, fight) drawn
/// at pos, standing on pt (MapPoint::Invalid(): its position, see gbuffer::FigureScope)
class FigureScope
{
public:
    FigureScope(const GameWorldBase& world, noBase& figure, const DrawPoint& pos, MapPoint pt = MapPoint::invalid());
    FigureScope(const FigureScope&) = delete;
    FigureScope& operator=(const FigureScope&) = delete;

private:
    /// While it lives, the fight the military view lights is told of each sprite it draws (farView::FightLight)
    class FightSprites final : public spriteHook::Observer
    {
    public:
        explicit FightSprites(farView::FightLight& fight);
        void onSprite(unsigned playerColor, const spriteHook::Arrays* arrays, GLsizei numVertices) override;

    private:
        farView::FightLight& fight_;
        spriteHook::ObserveScope scope_;
    };

    /// While it lives, the sails of the mill of a working miller are drawn turning smoothly (millSails::Sails)
    class TurningSails final : public spriteHook::Replacement
    {
    public:
        TurningSails(const millSails::SailImages& images, float workStep);
        bool replace(const glArchivItem_Bitmap& bmp, const Position& origin, unsigned color) override;

    private:
        millSails::Sails sails_;
        spriteHook::ReplaceScope scope_;
    };

    objectList::Scope list_;
    captureMask::ScopedLayer maskLayer_;
    gbuffer::FigureScope gbuffer_;
    farView::CarrierScope carrier_;
    farView::SoldierScope soldier_;
    std::optional<FightSprites> fightSprites_;
    /// An animal lit in a work area of the workshops view
    farView::HighlightScope highlight_;
    std::optional<castShadow::OwnShadowScope> ownShadow_;
    /// A figure on the node of a building (the worker at work in its windows) stands on its facade
    std::optional<castShadow::FacadeScope> facade_;
    /// The sails of the mill of a working miller turn smoothly
    std::optional<TurningSails> sails_;
    /// The catapult a working catapult man turns on the roof sits on the HD body of the catapult house
    std::optional<spriteHook::AttachmentScope> attachment_;
};

/// GameWorldView::Draw: the object in the fog of war at node pt, drawn at pos
class FowScope
{
public:
    FowScope(const GameWorldBase& world, const FOWObject& obj, MapPoint pt, const DrawPoint& pos);
    FowScope(const FowScope&) = delete;
    FowScope& operator=(const FowScope&) = delete;
    /// GameWorldView draws the object (as NodeScope::isObjectDrawn)
    bool isObjectDrawn() const { return isObjectDrawn_; }

private:
    objectList::Scope list_;
    captureMask::ScopedLayer maskLayer_;
    /// Light of the walls and G-buffer as for a visible object: the fog only darkens it
    wallLight::NodeScope wallLight_;
    gbuffer::NodeScope gbuffer_;
    std::optional<castShadow::Caster> caster_;
    std::optional<castShadow::RockScope> rock_;
    /// HD variant of a tree (the same as when it is visible)
    std::optional<hdAssets::VariantScope> variant_;
    /// HD variant of granite (the same as when it is visible)
    std::optional<hdAssets::NodeVariantScope> decoVariant_;
    bool isObjectDrawn_;
};

/// GameWorldView::drawBoundaryStone: the boundary stones of a node (mask layer of the borders)
class BorderScope
{
public:
    BorderScope();
    BorderScope(const BorderScope&) = delete;
    BorderScope& operator=(const BorderScope&) = delete;

private:
    // (not in the object list: its sprites keep their layer, a node without stones draws nothing)
    captureMask::ScopedLayer maskLayer_;
};

/// One boundary stone of node pt, its foot at foot on the ground altitude altitude (upright in the G-buffer like a
/// flag)
class StoneScope
{
public:
    StoneScope(const GameWorldBase& world, MapPoint pt, const DrawPoint& foot, float altitude);
    StoneScope(const StoneScope&) = delete;
    StoneScope& operator=(const StoneScope&) = delete;

private:
    objectList::Scope list_;
    gbuffer::FigureScope gbuffer_;
};

/// GameWorldView::drawConstructionAid of node pt: the symbols of the building qualities are a help over the world, not
/// a part of it: they neither cast nor take on shadows (castShadow::Unshaded) and stay out of the mask pass
/// (objectList::Unrecorded); a symbol with an HD shadow floats over it (floatingAid), or they are those of the
/// original (floatingAid::SymbolChoiceScope)
class ConstructionAidScope
{
public:
    explicit ConstructionAidScope(MapPoint pt);
    ConstructionAidScope(const ConstructionAidScope&) = delete;
    ConstructionAidScope& operator=(const ConstructionAidScope&) = delete;

private:
    /// A symbol with an HD shadow is drawn floating over it instead of the bitmap (floatingAid::getSymbol)
    class FloatingSymbols final : public spriteHook::Replacement
    {
    public:
        explicit FloatingSymbols(MapPoint pt);
        bool replace(const glArchivItem_Bitmap& bmp, const Position& origin, unsigned color) override;

    private:
        MapPoint pt_;
        spriteHook::ReplaceScope scope_;
    };

    castShadow::Unshaded shadow_;
    objectList::Unrecorded list_;
    floatingAid::SymbolChoiceScope choice_;
    FloatingSymbols floating_;
};

/// GameWorldView::Draw: the flying stone of a catapult (mask layer of the other objects)
class CatapultScope
{
public:
    CatapultScope();
    CatapultScope(const CatapultScope&) = delete;
    CatapultScope& operator=(const CatapultScope&) = delete;

private:
    captureMask::ScopedLayer maskLayer_;
};

} // namespace graphicsMod::objectHook
