// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Register.h"
#include <string>

/// What the console of the graphics mod shows (graphicsMod::switchConsole, graphicsMod::consoleHelp)
namespace graphicsMod::switchConsole {

/// How a message is shown
enum class Style
{
    Result,
    Heading,
    Entry
};

struct Message
{
    /// The command was done; false for an unknown key or a value that is no number or out of the range
    bool ok = false;
    Style style = Style::Result;
    /// May have several lines
    std::string text;
};

/// Value of the switch in the running game, for the main switch that of the graphics alone (newLook::choose)
int getShownValue(reg::Key key);

} // namespace graphicsMod::switchConsole
