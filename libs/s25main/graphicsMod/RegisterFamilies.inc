// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// The lists of all families of the graphics mod, merged into the register (graphicsMod/Register.h). The order is that
// of the keys; within a tab of the developer menu it is the order of the rows.
// A page of values of the developer menu (graphicsMod::menu::getValuePages) follows the row of its switch:
// GM_VALUE_PAGE(toggle, order, values, title) with its place among all pages, the lowest first, and whether the
// further values that depend on the switch join its sliders (Listed, WithDependents), then a GM_SLIDER(key, toggle,
// name) per slider in the order shown. Only the menu reads these rows.
#include "graphicsMod/main/switches.inc"
#include "graphicsMod/sprites/switches.inc"
#include "graphicsMod/terrain/switches.inc"
#include "graphicsMod/water/switches.inc"
#include "graphicsMod/light/switches.inc"
