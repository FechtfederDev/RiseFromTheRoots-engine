// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/WorldViewHook.h"
#include "CaptureMask.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "RTTR_Assert.h"
#include "ReturnMapPointWithRadius.h"
#include "WindowManager.h"
#include "buildings/noBaseBuilding.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/FarViewHooks.h"
#include "graphicsMod/FloatingAid.h"
#include "graphicsMod/FrameStats.h"
#include "graphicsMod/NewLook.h"
#include "graphicsMod/OverlayFont.h"
#include "graphicsMod/SpriteHook.h"
#include "graphicsMod/ViewVisibility.h"
#include "graphicsMod/farview/FarViewChainFlow.h"
#include "graphicsMod/farview/FarViewEconomyWindow.h"
#include "graphicsMod/farview/FarViewGame.h"
#include "graphicsMod/farview/FarViewMapTable.h"
#include "graphicsMod/farview/FarViewMilitaryPlan.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewReachHover.h"
#include "graphicsMod/farview/FarViewThreads.h"
#include "graphicsMod/farview/FarViewWorkshopCauses.h"
#include "graphicsMod/farview/FarViewWorkshopChain.h"
#include "graphicsMod/farview/FarViewWorkshops.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/maplook/MapLook.h"
#include "graphicsMod/ui/UiRadiusPreview.h"
#include "ingameWindows/iwAction.h"
#include "ogl/FontStyle.h"
#include "ogl/glFont.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldView.h"
#include "world/GameWorldViewer.h"
#include "gameData/MapConsts.h"
#include "s25util/colors.h"
#include <algorithm>
#include <vector>

namespace graphicsMod::worldViewHook {

namespace {
    /// The lines of the atlas of the overlay font leave room above and below the glyphs: the lines of a name and its
    /// productivity or soldiers stand closer, at this part of the height of a line
    constexpr double OVERLAY_LINE_SPACING = 0.78;

    /// The reach shown is that of a building to build in the action window under the mouse (iwAction, its icons),
    /// not that of the building under the mouse the game shows (GameWorldView::updateRadiusPreviewForMousePos)
    bool isReachToBuild(const MapPoint center)
    {
        const auto* action = dynamic_cast<const iwAction*>(WINDOWMANAGER.findWindowAtPos(VIDEODRIVER.getMousePos()));
        return action && action->getSelectedPt() == center;
    }

    /// The line of the reach round the copy of its centre nearest the middle of the view through the nodes at its edge
    /// (positions on the map, GameWorldView::RadiusPreview). False: not drawn (uiRadiusPreview::draw)
    bool drawReach(const GameWorldView& view, const MapPoint center, const std::vector<Position>& outline,
                   const float opacity)
    {
        const GameWorldBase& world = view.getWorld();
        const Extent mapPx = world.getSize() * Extent(TR_W, TR_H);
        const DrawPoint middle = view.getOffset() + DrawPoint(view.getSize() / 2u);
        const DrawPoint centre = GameWorldView::snapToNearestCopy(world.getNodePos(center), middle, mapPx);
        std::vector<DrawPoint> edge;
        edge.reserve(outline.size());
        for(const Position& pt : outline)
            edge.push_back(GameWorldView::snapToNearestCopy(pt, centre, mapPx) - view.getOffset());
        return uiRadiusPreview::draw(frame::current(), centre - view.getOffset(), edge, opacity);
    }

    /// The reach of the own building the mouse rests on
    void drawReachUnderMouse(const GameWorldView& view, const farView::reachHover::Line& line)
    {
        if(!line.getReach() || frame::current().isMaskPass() || captureMask::isActive()
           || !farView::reachHover::isMainView(view))
            return;
        const auto [center, radius] = *line.getReach();
        const GameWorldBase& world = view.getWorld();
        std::vector<Position> outline;
        for(const auto& [pt, distance] : world.getPointsInRadius(center, radius, ReturnMapPointWithRadius{}))
        {
            if(distance == radius)
                outline.push_back(world.getNodePos(pt));
        }
        drawReach(view, center, outline, line.getOpacity());
    }
} // namespace

namespace {
    /// The shadow of a floating symbol of the construction aid, then its body, with the sprite hook
    void drawFloatingSymbol(const floatingAid::Symbol& symbol, const Position& origin)
    {
        for(const floatingAid::Layer* layer : {&symbol.shadow, &symbol.body})
        {
            spriteHook::Texture texture;
            texture.texture = layer->texture;
            texture.texSize = symbol.texSize;
            texture.margin = symbol.margin;
            texture.hd = true;
            texture.foot = origin;
            spriteHook::Arrays arrays;
            arrays.vertices = &layer->vertices[0].x;
            arrays.texCoords = &layer->texCoords[0].x;
            arrays.color = {static_cast<GLubyte>(getRed(layer->color)), static_cast<GLubyte>(getGreen(layer->color)),
                            static_cast<GLubyte>(getBlue(layer->color)), static_cast<GLubyte>(getAlpha(layer->color))};
            spriteHook::drawQuad(texture, arrays);
        }
    }
} // namespace

DrawScope::DrawScope(GameWorldView& view)
    : view_(view), profileWorld_(frameProfile::World), profile_(std::in_place, frameProfile::LookBegin), look_(view)
{
    profile_.reset();
    if(!worldLook::isMaskPass())
        frameStats::beginWorld(view.getZoomFactor(), newLook::isOn());
}

DrawScope::~DrawScope()
{
    profile_.reset();
    if(!worldLook::isMaskPass())
        frameStats::endWorld();
}

bool DrawScope::isZoomAdvancing() const
{
    return !worldLook::isMaskPass();
}

bool DrawScope::drawsConstructionAid() const
{
    return farView::showsConstructionAid();
}

void DrawScope::beginTerrain()
{
    objectHook::observeShips(view_.getViewer(), view_.getFirstPt(), view_.getLastPt());
}

bool DrawScope::beginObjects()
{
    RTTR_Assert(!profile_); // once per frame, before endObjects
    profile_.emplace(frameProfile::Objects);
    const bool drawObjects = objectHook::beginObjects(view_);
    farViewHooks::ViewsState& views = farViewHooks::getViewsState();
    views.threads.beginFrame();
    farView::militaryPlan::beginFrame();
    views.workshops.beginFrame(frame::current(), view_, farView::economyWindow::getHovered);
    farView::workshopCauses::beginFrame();
    views.reachHover.beginFrame(frame::current(), view_);
    farView::observeGround(views.ground, view_.getViewer(), view_.getFirstPt(), view_.getLastPt());
    // The views of the far view add the spots of the buildings round the drawn nodes (their glow reaches in)
    if(drawObjects)
        farView::observeSurroundings(frame::current(), views.threads, view_.getWorld(),
                                     view_.getViewer().getTerrainRenderer(), view_.getOffset(), view_.getFirstPt(),
                                     view_.getLastPt());
    return drawObjects;
}

void DrawScope::endObjects()
{
    RTTR_Assert(profile_); // after beginObjects
    objectHook::endObjects();
    profile_.reset();
    profile_.emplace(frameProfile::Look);
    look_.finish();
    // The floating symbols of the construction aid over the world and its look (signs of the interface); a mask pass
    // of the look draws the world again inside finish, its symbols wait for the image they belong to
    if(!captureMask::isActive())
    {
        for(const floatingAid::Deferred& deferred : floatingAid::takeDeferred())
            drawFloatingSymbol(deferred.symbol, deferred.origin);
    }
    // The map of the far view onto the world with its look
    mapLook::apply(frame::current());
    // The threads of the goods and roads view over the map
    const farViewHooks::ViewsState& views = farViewHooks::getViewsState();
    views.threads.draw(frame::current(), view_.getWorld());
    mapLook::endObjects();
    // The symbols of the troops of the military view over the map (after the sprites of the map look are collected)
    farView::militaryPlan::drawTroops(frame::current());
    // The lights of the chain, the gauges of the productivity and its causes over the workshops of the economy view
    farView::chainFlow::draw(frame::current(), views.threads);
    farView::workshopCauses::draw(frame::current(), PointF(view_.viewPosToMap(VIDEODRIVER.getMousePos())));
    drawReachUnderMouse(view_, views.reachHover.getLine());
    profile_.emplace(frameProfile::Gui);
}

Visibility DrawScope::getVisibility(const MapPoint pt) const
{
    return viewVisibility::get(view_.getViewer(), pt);
}

OverlayScope::OverlayScope(const GameWorldView& view)
{
    const float zoom = view.getEffectiveZoomFactor();
    const Extent size = view.getSize();
    const PointF shift((size.x - size.x / zoom) / 2.f, (size.y - size.y / zoom) / 2.f);
    overlayFont::setWorldZoom(zoom, shift.x, shift.y);
}

OverlayScope::~OverlayScope()
{
    overlayFont::setWorldZoom(1.0);
}

void drawOverlayText(const DrawPoint& pos, const std::string& text, const unsigned color)
{
    if(!overlayFont::draw(pos, text, FontStyle::CENTER | FontStyle::VCENTER, color))
        SmallFont->draw(pos, text, FontStyle::CENTER | FontStyle::VCENTER, color);
}

unsigned getOverlayLineHeight()
{
    const unsigned height = overlayFont::lineHeight();
    if(!height)
        return SmallFont->getHeight();
    return std::max(1u, static_cast<unsigned>(height * OVERLAY_LINE_SPACING));
}

bool drawsProductivityOf(const noBaseBuilding& building)
{
    return building.getGOT() == GO_Type::Buildingsite || !farView::showsView();
}

void drawStatus(const noBaseBuilding& building, const DrawPoint& pos, const std::string& text, const unsigned color)
{
    if(drawsProductivityOf(building))
        drawOverlayText(pos, text, color);
}

bool drawRadiusPreview(const GameWorldView& view)
{
    const auto& preview = view.getRadiusPreview();
    if(!preview)
        return false;
    // (the reach under the mouse: none, endObjects has drawn it, farView::reachHover)
    if(!uiRadiusPreview::showsOutlineUnderMouse() && !isReachToBuild(preview->center))
        return true;
    return drawReach(view, preview->center, preview->outline, 1.f);
}

namespace {
    float getStoneAltitude(const GameWorldBase& world, const MapPoint pt, const BorderStonePos bPos)
    {
        const float altitude = static_cast<float>(world.getNode(pt).altitude);
        if(bPos == BorderStonePos::OnPoint)
            return altitude;
        return (altitude + world.getNode(world.getNeighbour(pt, toDirection(bPos))).altitude) / 2.f;
    }

    /// Half the way from the neighbour a stone at bPos stands towards to node pt as drawn (across the edge of the map
    /// the short way), 0 for a stone on the node
    Position getHalfWayToNeighbour(const GameWorldBase& world, const MapPoint pt, const BorderStonePos bPos)
    {
        if(bPos == BorderStonePos::OnPoint)
            return Position(0, 0);
        Position way = world.getNodePos(pt) - world.getNodePos(world.getNeighbour(pt, toDirection(bPos)));
        const Position mapSize(world.getWidth() * TR_W, world.getHeight() * TR_H);
        if(2 * way.x > mapSize.x)
            way.x -= mapSize.x;
        else if(-2 * way.x > mapSize.x)
            way.x += mapSize.x;
        if(2 * way.y > mapSize.y)
            way.y -= mapSize.y;
        else if(-2 * way.y > mapSize.y)
            way.y += mapSize.y;
        return way / 2;
    }
} // namespace

StoneScope::StoneScope(const GameWorldBase& world, const MapPoint pt, const DrawPoint& foot, const BorderStonePos bPos)
    : scope_(world, pt, foot, getStoneAltitude(world, pt, bPos))
{
    // The boundary stones glow in the colour of their player in the map of the far view: only those the viewer sees
    // now (in the fog of war the border may have moved since)
    const frame::FrameContext& context = frame::current();
    if(!mapLook::isGlowing(context) || !context.world.viewer
       || context.world.viewer->getVisibility(pt) != Visibility::Visible)
        return;
    const unsigned char owner = world.getNode(pt).boundary_stones[BorderStonePos::OnPoint];
    if(owner == 0)
        return;
    const Position half = getHalfWayToNeighbour(world, pt, bPos);
    const mapLook::BorderLine line =
      farView::mapTable::isDashedBorder(farView::mapTable::getParams(), context.world.viewer->getPlayerId(), owner) ?
        mapLook::BorderLine::Dashed :
        mapLook::BorderLine::Solid;
    mapLook::addStone(context, static_cast<float>(foot.x), static_cast<float>(foot.y), static_cast<float>(half.x),
                      static_cast<float>(half.y), world.getPlayer(owner - 1).color, line);
}

} // namespace graphicsMod::worldViewHook
