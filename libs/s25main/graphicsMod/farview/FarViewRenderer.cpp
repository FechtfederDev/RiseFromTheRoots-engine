// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewRenderer.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewEconomy.h"
#include "graphicsMod/farview/FarViewGoods.h"
#include "graphicsMod/farview/FarViewMilitary.h"
#include "graphicsMod/farview/FarViewMilitaryPlan.h"
#include "graphicsMod/farview/FarViewMode.h"

namespace graphicsMod::farView {

namespace {
    /// Opacity of the spots from 0 to 1 (register far_view_opacity in tens of per cent)
    float getOpacity() { return static_cast<float>(reg::value(reg::Key::far_view_opacity)) / 10.f; }
} // namespace

const Renderer* getRenderer(const View view)
{
    // The renderers take their values from the register whenever a frame asks for them
    static MilitaryRenderer military(0.f, 0.f);
    static EconomyRenderer economy(0.f, 0.f);
    static goods::GoodsRenderer goodsPlan(0.f);
    static militaryPlan::PlanRenderer militaryPlan(militaryPlan::Params{});
    switch(view)
    {
        case View::Military:
            if(showsMilitaryPlan())
            {
                militaryPlan = militaryPlan::PlanRenderer(militaryPlan::getParams());
                return &militaryPlan;
            }
            military = MilitaryRenderer(static_cast<float>(reg::value(reg::Key::far_view_heat_radius)), getOpacity(),
                                        static_cast<MilitaryLook>(reg::value(reg::Key::far_view_military_look)));
            return &military;
        case View::Economy:
            economy = EconomyRenderer(static_cast<float>(reg::value(reg::Key::far_view_spot_radius)), getOpacity(),
                                      getEconomyLook(), getPlinthParams());
            return &economy;
        case View::Transport:
            if(!showsGoodsPlan())
                break;
            goodsPlan = goods::GoodsRenderer(goods::getParams().tint);
            return &goodsPlan;
        case View::Off: break;
    }
    return nullptr;
}

} // namespace graphicsMod::farView
