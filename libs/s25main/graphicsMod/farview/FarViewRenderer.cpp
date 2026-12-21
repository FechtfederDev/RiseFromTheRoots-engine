// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewRenderer.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewMilitary.h"

namespace graphicsMod::farView {

namespace {
    /// Opacity of the spots from 0 to 1 (register far_view_opacity in tens of per cent)
    float getOpacity() { return static_cast<float>(reg::value(reg::Key::far_view_opacity)) / 10.f; }
} // namespace

const Renderer* getRenderer(const View view)
{
    // The renderers take their values from the register whenever a frame asks for them
    static MilitaryRenderer military(0.f, 0.f);
    switch(view)
    {
        case View::Military:
            military = MilitaryRenderer(static_cast<float>(reg::value(reg::Key::far_view_heat_radius)), getOpacity());
            return &military;
        case View::Off:
        case View::Transport:
        case View::Economy: break;
    }
    return nullptr;
}

} // namespace graphicsMod::farView
