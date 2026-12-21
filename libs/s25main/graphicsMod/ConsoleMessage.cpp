// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ConsoleMessage.h"
#include "GraphicsModSwitches.h"
#include "NewLook.h"

namespace graphicsMod::switchConsole {

int getShownValue(const reg::Key key)
{
    // With the interface shown the main switch counts as on, the player sets it for the graphics
    if(key == reg::Key::new_look)
        return newLook::areGraphicsOn() ? 1 : 0;
    return static_cast<int>(switches::getByKey(reg::entry(key).key).value_or(0));
}

} // namespace graphicsMod::switchConsole
