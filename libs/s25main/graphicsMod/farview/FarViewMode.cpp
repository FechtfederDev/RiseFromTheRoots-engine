// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/GraphicsModSwitches.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/ui/UiTheme.h"
#include <algorithm>

namespace graphicsMod::farView {

namespace {
    unsigned indexOf(const View view)
    {
        return static_cast<unsigned>(std::find(ALL_VIEWS.begin(), ALL_VIEWS.end(), view) - ALL_VIEWS.begin());
    }
} // namespace

View after(const View view)
{
    return ALL_VIEWS[(indexOf(view) + 1u) % NUM_VIEWS];
}

View before(const View view)
{
    return ALL_VIEWS[(indexOf(view) + NUM_VIEWS - 1u) % NUM_VIEWS];
}

const char* getKey(const View view)
{
    switch(view)
    {
        case View::Off: return "Off";
        case View::Transport: return "Transport";
        case View::Military: return "Military";
        case View::Economy: return "Economy";
        case View::Blueprint: return "Blueprint";
    }
    return "Off";
}

bool isEnabled()
{
    return reg::value(reg::Key::far_view) != 0 && uiTheme::isShown();
}

bool sitesShown()
{
    return reg::value(reg::Key::far_view_sites) != 0;
}

View current()
{
    // Without the views the far map is as it is without them: only the light of the roads
    if(!isEnabled())
        return View::Transport;
    // Without the building sites no view, whatever the zoom
    if(!sitesShown())
        return View::Off;
    const int value = reg::value(reg::Key::far_view_mode);
    return static_cast<View>(std::clamp(value, 0, static_cast<int>(NUM_VIEWS) - 1));
}

bool set(const View view)
{
    return switches::setByKey("far_view_mode", static_cast<int>(view)).empty();
}

void setSitesShown(const bool shown)
{
    switches::setByKey("far_view_sites", shown ? 1 : 0);
    if(!shown)
        set(View::Off);
}

bool showsView()
{
    return isEnabled() && current() != View::Off;
}

bool showsConstructionAid()
{
    return !showsView();
}

bool showsRoadLight()
{
    return current() == View::Transport;
}

bool showsBlueprint()
{
    return isEnabled() && current() == View::Blueprint;
}

bool showsGoodsPlan()
{
    // (with the views off the transport view is the light of the roads alone)
    return isEnabled() && current() == View::Transport && reg::value(reg::Key::far_view_goods_plan) != 0;
}

bool showsMilitaryPlan()
{
    return isEnabled() && current() == View::Military && reg::value(reg::Key::far_view_military_plan) != 0;
}

bool showsEconomyPlan()
{
    return isEnabled() && current() == View::Economy && reg::value(reg::Key::far_view_economy_plan) != 0;
}

bool showsPlanLook()
{
    return showsBlueprint() || showsGoodsPlan() || showsMilitaryPlan() || showsEconomyPlan();
}

bool isOwnLand(const unsigned viewerId, const unsigned nodeOwnerPlusOne)
{
    return nodeOwnerPlusOne == viewerId + 1u;
}

View next()
{
    set(after(current()));
    return current();
}

View previous()
{
    set(before(current()));
    return current();
}

} // namespace graphicsMod::farView
