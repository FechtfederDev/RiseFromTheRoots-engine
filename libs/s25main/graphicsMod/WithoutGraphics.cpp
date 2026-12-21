// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "WithoutGraphics.h"

namespace graphicsMod::withoutGraphics {

namespace {
    bool isRunningWithout = false;
} // namespace

void setOn(const bool isOn)
{
    isRunningWithout = isOn;
}

bool isOn()
{
    return isRunningWithout;
}

} // namespace graphicsMod::withoutGraphics
