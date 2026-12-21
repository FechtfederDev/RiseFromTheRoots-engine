// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include "graphicsMod/ObjectHook.h"
#include "graphicsMod/WorldLook.h"
#include "graphicsMod/core/FrameProfile.h"
#include "graphicsMod/zoom/SmoothZoom.h"
#include "hd/HdAssets.h"
#include "gameTypes/FoWNode.h"
#include "gameTypes/MapCoordinates.h"
#include "gameTypes/MapTypes.h"
#include <optional>
#include <string>

class GameWorldBase;
class GameWorldView;
class noBaseBuilding;

/// The graphics mod in GameWorldView (adapter): the only interface the view of the world draws through. Draw opens a
/// DrawScope and marks the terrain and the objects in it; each object it draws gets a scope of the object hook
/// (graphicsMod::objectHook); the texts over the buildings go through the overlay font. Without the mod switched on,
/// everything is drawn as the original.
namespace graphicsMod::worldViewHook {

/// GameWorldView::Draw from its start to its end: the frame profiler times the world and its parts, the HD graphics
/// treat what is drawn as the game world (hdAssets::WorldScope), and the world look brackets the drawing of the world
/// (worldLook::DrawScope; the names and the GUI after endObjects are not part of it).
class DrawScope
{
public:
    explicit DrawScope(GameWorldView& view);
    ~DrawScope();
    DrawScope(const DrawScope&) = delete;
    DrawScope& operator=(const DrawScope&) = delete;

    /// False while the world look draws the world a second time for its mask: the view must not advance its zoom then
    bool isZoomAdvancing() const;
    /// Before the terrain: the ships the player sees leave their trail for the wake, also out of the view
    void beginTerrain();
    /// After the terrain, before the objects. False if the view must not go through its objects: a mask whose image
    /// recorded them draws them from its object list (objectHook::beginObjects)
    bool beginObjects();
    /// After the objects: the world look is applied to the world drawn so far, the GUI of the view follows
    void endObjects();
    /// The construction aid of the view is drawn: not while a view of the far view (other than the building sites)
    /// is shown
    bool drawsConstructionAid() const;
    /// What the viewer sees of the node in this frame (cached per frame for the terrain and the objects)
    Visibility getVisibility(MapPoint pt) const;

private:
    GameWorldView& view_;
    frameProfile::Scope profileWorld_;
    hdAssets::WorldScope hdWorld_;
    /// The part of the frame timed now
    std::optional<frameProfile::Scope> profile_;
    worldLook::DrawScope look_;
};

/// While the texts over the buildings are drawn: the zoom of the view scales the projection, the overlay font picks
/// the atlas of the size really drawn
class OverlayScope
{
public:
    explicit OverlayScope(const GameWorldView& view);
    ~OverlayScope();
    OverlayScope(const OverlayScope&) = delete;
    OverlayScope& operator=(const OverlayScope&) = delete;
};

/// Text over the buildings, centered at pos: with the overlay font if it is shown (overlay_font), else with the small
/// font of the game
void drawOverlayText(const DrawPoint& pos, const std::string& text, unsigned color);
/// Distance of the lines of the texts over the buildings (name, then productivity or soldiers)
unsigned getOverlayLineHeight();
/// The line of the productivity overlay (GameWorldView::toggleShowProductivity) over the building is drawn: not for a
/// workshop or a military building while a view of the far view (other than the building sites) is shown, the views
/// tell its productivity and its soldiers by marks of their own. The progress of a building site stays.
bool drawsProductivityOf(const noBaseBuilding& building);
/// That line (the progress, the productivity or the soldiers of the building) as drawOverlayText, where it is drawn
void drawStatus(const noBaseBuilding& building, const DrawPoint& pos, const std::string& text, unsigned color);
/// The reach of a building the view shows (GameWorldView::getRadiusPreview) drawn by the interface theme round the
/// copy of its centre nearest the middle of the view (uiRadiusPreview). False: the view draws its original outline.
/// Without the outline under the mouse (uiRadiusPreview::showsOutlineUnderMouse) only the reach of a building to build
/// in the action window under the mouse, else none: DrawScope::endObjects draws that of the own building the mouse
/// rests on (farView::reachHover).
bool drawRadiusPreview(const GameWorldView& view);

/// One boundary stone of node pt at its position bPos, drawn with its foot at foot (objectHook::StoneScope on the
/// altitude of the ground there: of the node, or halfway to the neighbour the stone stands towards)
class StoneScope
{
public:
    StoneScope(const GameWorldBase& world, MapPoint pt, const DrawPoint& foot, BorderStonePos bPos);

private:
    objectHook::StoneScope scope_;
};

/// GameWorldView::setNextZoomFactor: the zoom of this frame on the way to the target of the view while the smooth zoom
/// is active (graphicsMod::smoothZoom), nothing for the original animation
using smoothZoom::getNextZoom;

using objectHook::BorderScope;
using objectHook::CatapultScope;
using objectHook::ConstructionAidScope;
using objectHook::FigureScope;
using objectHook::FowScope;
using objectHook::NodeScope;

} // namespace graphicsMod::worldViewHook
