// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/GraphicsModSwitches.h"
#include "graphicsMod/Register.h"
#include <algorithm>

namespace graphicsMod::farView {

View after(const View view)
{
    return static_cast<View>((static_cast<unsigned>(view) + 1u) % NUM_VIEWS);
}

View before(const View view)
{
    return static_cast<View>((static_cast<unsigned>(view) + NUM_VIEWS - 1u) % NUM_VIEWS);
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
    return reg::value(reg::Key::far_view) != 0;
}

View current()
{
    // Without the views the far map is as it is without them: only the light of the roads
    if(!isEnabled())
        return View::Transport;
    const int value = reg::value(reg::Key::far_view_mode);
    return static_cast<View>(std::clamp(value, 0, static_cast<int>(NUM_VIEWS) - 1));
}

bool set(const View view)
{
    return switches::setByKey("far_view_mode", static_cast<int>(view)).empty();
}

bool showsRoadLight()
{
    return current() == View::Transport;
}

bool showsBlueprint()
{
    return isEnabled() && current() == View::Blueprint;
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
