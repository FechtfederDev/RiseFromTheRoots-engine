// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewReachHover.h"
#include "RTTR_Assert.h"
#include "WindowManager.h"
#include "buildings/nobUsual.h"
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
#include <cmath>
#include <utility>

namespace graphicsMod::farView::reachHover {

namespace {
    /// The workshop whose pulse is drawn in this frame
    struct Shown
    {
        MapPoint pt;
        float reachNodes;
        float phase;
    };

    /// The workshop the mouse is on as the objects are drawn: its node and object
    struct Hit
    {
        MapPoint pt;
        unsigned objId;
    };

    std::optional<Shown>& shown()
    {
        static std::optional<Shown> value;
        return value;
    }

    /// The mouse in pixels of the world view while the view looks for the workshop under it in this frame
    std::optional<PointF>& frameMouse()
    {
        static std::optional<PointF> value;
        return value;
    }

    /// The workshop the mouse is on in the objects drawn so far (the next frame shows its pulse)
    std::optional<Hit>& frameHit()
    {
        static std::optional<Hit> value;
        return value;
    }

    /// The building on its plate is half as wide as the plate
    constexpr float BODY_PER_PLATE_WIDTH = 0.5f;
    /// The plate is half as high as wide (as its spot, SpotKind::PlinthGears)
    constexpr float PLATE_HEIGHT_PER_WIDTH = 0.5f;
    /// The roof reaches above the top where the troops stand by a quarter of its height (a hut 40 pixels, a house 55,
    /// a castle 75: militaryPlan::getTopHeight)
    constexpr float BODY_HEIGHT_PER_TOP = 1.25f;

    /// The mouse is on the map: on no window of the game nor of the views
    bool isMouseOnMap()
    {
        const Position mouse = VIDEODRIVER.getMousePos();
        return !WINDOWMANAGER.findWindowAtPos(mouse) && !switcher::isOverWindow(mouse);
    }

    /// The view looks for the workshop under the mouse: whatever the addon "Show building radius" of the game, which
    /// only rules the outline of the game under the mouse (most games are set up without it)
    bool looksForHovered(const frame::FrameContext& context)
    {
        return !uiRadiusPreview::showsOutlineUnderMouse() && showsEconomyPlan() && context.world.viewer
               && mapLook::isGlowing(context) && isMouseOnMap();
    }

    /// The own workshop the mouse was on in the last frame with its reach in nodes
    const nobUsual* getHovered(const GameWorldView& view, const std::optional<Hit>& hit, unsigned& reach)
    {
        if(!hit)
            return nullptr;
        const auto* building = view.getWorld().getSpecObj<nobUsual>(hit->pt);
        // (the same object still: the mouse may have been on one torn down since)
        if(!building || building->getObjId() != hit->objId)
            return nullptr;
        reach = view.getBuildingRadius(building->getBuildingType());
        return reach > 0 ? building : nullptr;
    }
} // namespace

bool isOnWorkshop(const PointF& mouse, const PointF& foot, const BuildingQuality size, const float plateRadiusPx)
{
    RTTR_Assert(plateRadiusPx > 0.f);
    const PointF d = mouse - foot;
    const float plateY = d.y / PLATE_HEIGHT_PER_WIDTH;
    if(d.x * d.x + plateY * plateY <= plateRadiusPx * plateRadiusPx)
        return true;
    return std::abs(d.x) <= plateRadiusPx * BODY_PER_PLATE_WIDTH && d.y <= 0.f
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

void beginFrame(const frame::FrameContext& context, const GameWorldView& view)
{
    if(context.isMaskPass())
        return;
    shown().reset();
    const std::optional<Hit> hit = std::exchange(frameHit(), std::nullopt);
    frameMouse().reset();
    if(!looksForHovered(context))
    {
        workshops::getMouseRest().update(0u, overlay::getSeconds());
        return;
    }
    frameMouse() = PointF(view.viewPosToMap(VIDEODRIVER.getMousePos()));
    unsigned reach = 0;
    const nobUsual* building = getHovered(view, hit, reach);
    const double restS = workshops::getMouseRest().update(building ? building->getObjId() : 0u, overlay::getSeconds());
    const reachPulse::Params params = getPulseParams();
    if(!building || params.strength <= 0.f)
        return;
    if(const std::optional<float> phase = getPhase(restS, getRestMs(), params))
        shown() = Shown{building->getPos(), static_cast<float>(reach) + workshops::AREA_EDGE_BEYOND_NODES, *phase};
}

std::optional<Spot> observe(const nobUsual& building, const float x, const float y)
{
    if(frameMouse() && isOnWorkshop(*frameMouse(), PointF(x, y), building.getSize(), getPlinthParams().radiusPx))
        frameHit() = Hit{building.getPos(), building.getObjId()};
    if(!shown() || shown()->pt != building.getPos())
        return std::nullopt;
    return reachPulse::getSpot(getPulseParams(), x, y, shown()->reachNodes, shown()->phase, workshops::AREA_COLOR);
}

} // namespace graphicsMod::farView::reachHover
