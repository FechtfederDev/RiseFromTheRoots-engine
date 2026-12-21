// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "IngameWindow.h"
#include "graphicsMod/SwitchConsole.h"
#include <string>
#include <vector>

/// Console of the graphics mod, opened with the HD key (graphicsMod::modKeys) or from the developer menu
/// (iwGraphicsMod, button "Set switches..."): below the answers a line that sets switches by their key, also those
/// without an item of a menu (prototypes), e.g. "lava_look=2 water_color=1", pasted with Ctrl+V. "help" lists all
/// commands and keys, "reset graphics" restores the factory settings. Tab completes the key, up calls up earlier lines
/// and down later ones (on a fresh line the newest one), the lines are kept in the user data folder between runs.
/// Return sets, Escape closes; a right click does not. A value acts at once in the running game and is saved in the
/// settings file (graphicsMod::switchConsole). Display only: nothing here touches game state, savegames, replays or
/// network.
class iwGraphicsModConsole : public IngameWindow
{
public:
    iwGraphicsModConsole();

    bool msgKeyDown(const KeyEvent& ke) override;
    void msgEditEnter(unsigned ctrl_id) override;
    void msgEditChange(unsigned ctrl_id) override;

private:
    void setLine(const std::string& line);
    void addMessages(const std::vector<graphicsMod::switchConsole::Message>& messages);

    graphicsMod::switchConsole::Session session_;
    /// Line before the first completion step and the number of steps, so Tab steps through the matching keys
    std::string completionBase_;
    unsigned completionStep_ = 0;
    /// Line after the last completion step: typing something else starts a new completion
    std::string completedLine_;
};
