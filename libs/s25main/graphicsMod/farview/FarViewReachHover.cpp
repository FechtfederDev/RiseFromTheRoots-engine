// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewReachHover.h"
#include "RTTR_Assert.h"
#include "WindowManager.h"
#include "buildings/noBaseBuilding.h"
#include "desktops/dskGameInterface.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewEconomy.h"
#include "graphicsMod/farview/FarViewMilitaryPlan.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewOverlay.h"
#include "graphicsMod/farview/FarViewSwitcher.h"
#include "graphicsMod/farview/FarViewWorkshops.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/maplook/MapLook.h"
#include "graphicsMod/ui/UiRadiusPreview.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldView.h"
#include "world/GameWorldViewer.h"
#include "gameData/BuildingProperties.h"
#include "gameData/MapConsts.h"
#include <algorithm>
#include <cmath>

namespace graphicsMod::farView::reachHover {

namespace {
    /// The building on its plate is half as wide as the plate
    constexpr float BODY_PER_PLATE_WIDTH = 0.5f;
    /// The plate is half as high as wide (as its spot, SpotKind::PlinthGears)
    constexpr float PLATE_HEIGHT_PER_WIDTH = 0.5f;
    /// The roof reaches above the top where the troops stand by a quarter of its height (a hut 40 pixels, a house 55,
    /// a castle 75: militaryPlan::getTopHeight)
    constexpr float BODY_HEIGHT_PER_TOP = 1.25f;
    /// The feet of the buildings the mouse can be on are at most this many nodes from the node nearest to it: a castle
    /// is three rows high on flat ground, more on a slope that falls away from the viewer
    constexpr unsigned SEARCH_RADIUS_NODES = 8;
    /// Seconds the line takes to appear and to go: softly in, out of the way at once
    constexpr float FADE_IN_S = 0.15f;
    constexpr float FADE_OUT_S = 0.06f;

    /// The game whose map the view is, nullptr: a view in a window or without a game
    const dskGameInterface* getGame(const GameWorldView& view)
    {
        const auto* game = dynamic_cast<const dskGameInterface*>(WINDOWMANAGER.getCurrentDesktop());
        return game && &game->getView() == &view ? game : nullptr;
    }

    /// The mouse is on the map: on no window of the game nor of the views
    bool isMouseOnMap()
    {
        const Position mouse = VIDEODRIVER.getMousePos();
        return !WINDOWMANAGER.findWindowAtPos(mouse) && !switcher::isOverWindow(mouse);
    }

    /// Where the view draws the node: the copy of it nearest to the mouse, in pixels of the view
    PointF getFoot(const GameWorldView& view, const MapPoint pt, const PointF& mouse)
    {
        const GameWorldBase& world = view.getWorld();
        const Extent mapPx = world.getSize() * Extent(TR_W, TR_H);
        const DrawPoint mouseInWorld = view.getOffset() + DrawPoint(mouse);
        return PointF(GameWorldView::snapToNearestCopy(world.getNodePos(pt), mouseInWorld, mapPx) - view.getOffset());
    }
} // namespace

bool isOnBuilding(const PointF& mouse, const PointF& foot, const BuildingQuality size, const float plateRadiusPx,
                  const bool onPlate)
{
    RTTR_Assert(plateRadiusPx > 0.f);
    const float bodyRadiusPx = plateRadiusPx * BODY_PER_PLATE_WIDTH;
    const float groundRadiusPx = onPlate ? plateRadiusPx : bodyRadiusPx;
    const PointF d = mouse - foot;
    const float groundY = d.y / PLATE_HEIGHT_PER_WIDTH;
    if(d.x * d.x + groundY * groundY <= groundRadiusPx * groundRadiusPx)
        return true;
    return std::abs(d.x) <= bodyRadiusPx && d.y <= 0.f
           && d.y >= -BODY_HEIGHT_PER_TOP * militaryPlan::getTopHeight(size);
}

unsigned getRestMs()
{
    return static_cast<unsigned>(reg::value(reg::Key::far_view_workshop_reach_rest_ms));
}

reachPulse::Params getPulseParams()
{
    return reachPulse::Params{static_cast<float>(reg::value(reg::Key::far_view_workshop_reach_percent))
                                / reachPulse::STRENGTH_STEPS,
                              reachPulse::getParams().loopSeconds};
}

std::optional<float> getPhase(const double restS, const unsigned restMs, const reachPulse::Params& params)
{
    RTTR_Assert(params.loopSeconds > 0.f);
    const double runS = restS - static_cast<double>(restMs) / 1000.;
    if(runS < 0.)
        return std::nullopt;
    const double loops = runS / params.loopSeconds;
    return static_cast<float>(loops - std::floor(loops));
}

Spot getPulseSpot(const reachPulse::Params& params, const PointF& foot, const unsigned radius, const float phase)
{
    Spot spot = reachPulse::getSpot(params, foot.x, foot.y, static_cast<float>(radius), phase, workshops::AREA_COLOR);
    spot.kind = SpotKind::PulseFront;
    return spot;
}

bool isMainView(const GameWorldView& view)
{
    return getGame(view) != nullptr;
}

std::optional<PointF> getMouse(const GameWorldView& view)
{
    if(uiRadiusPreview::showsOutlineUnderMouse())
        return std::nullopt;
    const dskGameInterface* game = getGame(view);
    if(!game || game->getRoadMode() != RoadBuildMode::Disabled || !isMouseOnMap())
        return std::nullopt;
    return PointF(view.viewPosToMap(VIDEODRIVER.getMousePos()));
}

bool showsReachIn(const View view, const BuildingType type)
{
    return view != View::Military || BuildingProperties::isMilitary(type) || type == BuildingType::Headquarters
           || type == BuildingType::HarborBuilding;
}

const noBaseBuilding* findBuilding(const GameWorldView& view, const MapPoint around, const PointF& mouse,
                                   const bool onPlate)
{
    const GameWorldBase& world = view.getWorld();
    const unsigned viewerId = view.getViewer().getPlayerId();
    const float plateRadiusPx = getPlinthParams().radiusPx;
    const noBaseBuilding* front = nullptr;
    float frontY = 0.f;
    for(const MapPoint pt : world.getPointsInRadiusWithCenter(around, SEARCH_RADIUS_NODES))
    {
        const auto* building = world.getSpecObj<noBaseBuilding>(pt);
        if(!building || !isOwnLand(viewerId, building->getPlayer() + 1u))
            continue;
        const PointF foot = getFoot(view, pt, mouse);
        if((!front || foot.y > frontY) && isOnBuilding(mouse, foot, building->getSize(), plateRadiusPx, onPlate))
        {
            front = building;
            frontY = foot.y;
        }
    }
    // (a building site has the type of the building it becomes)
    if(!front || front->getGOT() == GO_Type::Buildingsite || !showsReachIn(current(), front->getBuildingType())
       || view.getBuildingRadius(front->getBuildingType()) == 0)
        return nullptr;
    return front;
}

double Rest::update(const unsigned objId, const DrawPoint& offset, const float zoom, const double seconds)
{
    // (the time of the overlay may start anew with a game: no rest from before it)
    const bool isAtRest = objId != 0 && objId == objId_ && offset == offset_ && zoom == zoom_ //-V550
                          && seconds >= since_;
    if(!isAtRest)
    {
        objId_ = objId;
        offset_ = offset;
        zoom_ = zoom;
        since_ = seconds;
    }
    return seconds - since_;
}

void Line::update(const std::optional<Reach>& reach, const double seconds)
{
    const float passedS = static_cast<float>(std::max(0., seconds - lastSeconds_));
    lastSeconds_ = seconds;
    // (the line of another reach goes first)
    if(reach && (!reach_ || *reach_ == *reach))
    {
        reach_ = reach;
        opacity_ = std::min(1.f, opacity_ + (passedS / FADE_IN_S));
        return;
    }
    opacity_ = std::max(0.f, opacity_ - (passedS / FADE_OUT_S));
    if(opacity_ <= 0.f)
        reach_.reset();
}

void Hover::beginFrame(const frame::FrameContext& context, const GameWorldView& view)
{
    if(context.isMaskPass() || !isMainView(view))
        return;
    const bool onPlan = showsEconomyPlan() && mapLook::isGlowing(context);
    const std::optional<PointF> mouse = getMouse(view);
    const noBaseBuilding* building = mouse ? findBuilding(view, view.getSelectedPt(), *mouse, onPlan) : nullptr;
    const double restS = update(view, building, overlay::getSeconds());
    const reachPulse::Params params = getPulseParams();
    // (the pulse is that of the work of a workshop, the others have the line alone)
    if(!building || !isWorkshop(building->getBuildingType()) || !onPlan || params.strength <= 0.f)
        return;
    if(const std::optional<float> phase = getPhase(restS, getRestMs(), params))
    {
        const PointF foot = getFoot(view, building->getPos(), *mouse);
        overlay::add(getPulseSpot(params, foot, view.getBuildingRadius(building->getBuildingType()), *phase));
    }
}

double Hover::update(const GameWorldView& view, const noBaseBuilding* building, const double seconds)
{
    const double restS =
      rest_.update(building ? building->getObjId() : 0u, view.getOffset(), view.getZoomFactor(), seconds);
    std::optional<Reach> reach;
    if(building && restS * 1000. >= getRestMs())
        reach = Reach{building->getPos(), view.getBuildingRadius(building->getBuildingType())};
    line_.update(reach, seconds);
    return restS;
}

} // namespace graphicsMod::farView::reachHover
