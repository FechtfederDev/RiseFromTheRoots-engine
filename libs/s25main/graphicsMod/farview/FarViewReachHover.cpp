// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewReachHover.h"
#include "GlobalGameSettings.h"
#include "RTTR_Assert.h"
#include "WindowManager.h"
#include "addons/const_addons.h"
#include "buildings/noBaseBuilding.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewEconomy.h"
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
#include <cmath>

namespace graphicsMod::farView::reachHover {

namespace {
    /// The workshop whose pulse is drawn in this frame
    struct Shown
    {
        MapPoint pt;
        float reachNodes;
        float phase;
    };

    std::optional<Shown>& shown()
    {
        static std::optional<Shown> value;
        return value;
    }

    /// The mouse is on the map: on no window of the game nor of the views
    bool isMouseOnMap()
    {
        const Position mouse = VIDEODRIVER.getMousePos();
        return !WINDOWMANAGER.findWindowAtPos(mouse) && !switcher::isOverWindow(mouse);
    }

    /// The own workshop under the mouse with its reach in nodes, if the view shows its pulse
    const noBaseBuilding* getHovered(const frame::FrameContext& context, const GameWorldView& view, unsigned& reach)
    {
        if(uiRadiusPreview::showsOutlineUnderMouse() || !showsEconomyPlan() || !context.world.viewer
           || !mapLook::isGlowing(context) || !isMouseOnMap())
            return nullptr;
        const GameWorldBase& world = view.getWorld();
        if(!world.getGGS().isEnabled(AddonId::BUILDING_RADIUS))
            return nullptr;
        const auto* building = world.getSpecObj<noBaseBuilding>(view.getSelectedPt());
        // (only the workshops the view draws: of the viewer, with their spot)
        if(!building || !isUsualBuilding(building->getGOT())
           || !isOwnLand(context.world.viewer->getPlayerId(), building->getPlayer() + 1u)
           || building->getBuildingType() == BuildingType::Catapult
           || !hasProductivitySpot(building->getBuildingType()))
            return nullptr;
        reach = view.getBuildingRadius(building->getBuildingType());
        return reach > 0 ? building : nullptr;
    }
} // namespace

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

void beginFrame(const frame::FrameContext& context, const GameWorldView& view)
{
    if(context.isMaskPass())
        return;
    shown().reset();
    unsigned reach = 0;
    const noBaseBuilding* building = getHovered(context, view, reach);
    const double restS = workshops::getMouseRest().update(building ? building->getObjId() : 0u, overlay::getSeconds());
    const reachPulse::Params params = getPulseParams();
    if(!building || params.strength <= 0.f)
        return;
    if(const std::optional<float> phase = getPhase(restS, getRestMs(), params))
        shown() = Shown{building->getPos(), static_cast<float>(reach) + workshops::AREA_EDGE_BEYOND_NODES, *phase};
}

std::optional<Spot> getSpot(const MapPoint pt, const float x, const float y)
{
    if(!shown() || shown()->pt != pt)
        return std::nullopt;
    return reachPulse::getSpot(getPulseParams(), x, y, shown()->reachNodes, shown()->phase, workshops::AREA_COLOR);
}

} // namespace graphicsMod::farView::reachHover
