// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/FarViewHooks.h"
#include "graphicsMod/farview/FarViewBlueprint.h"
#include "graphicsMod/farview/FarViewMapTable.h"
#include "graphicsMod/farview/FarViewMilitaryPlan.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/maplook/MapLook.h"

// What the frame and the map look ask of the views of the far view (graphicsMod::frame::FarViewHooks,
// graphicsMod::mapLook::PlanHooks). Part of the adapter: it knows the views, so the frame and the map look need not.
namespace graphicsMod {

namespace farViewHooks {
    ViewsState& getViewsState()
    {
        static ViewsState state;
        return state;
    }
} // namespace farViewHooks

namespace frame {
    const FarViewHooks& getFarViewHooks()
    {
        static const FarViewHooks hooks{farView::isEnabled, farView::showsView};
        return hooks;
    }
} // namespace frame

namespace mapLook {
    namespace {
        void uploadPlan(const unsigned program, const Style style)
        {
            farView::mapTable::upload(program, farView::militaryPlan::getParams().glow,
                                      farViewHooks::getViewsState().ground);
            if(style == Style::Blueprint)
                farView::blueprint::upload(program);
        }
    } // namespace

    const PlanHooks& getPlanHooks()
    {
        static const PlanHooks hooks{uploadPlan, farView::mapTable::unbind};
        return hooks;
    }
} // namespace mapLook

} // namespace graphicsMod
