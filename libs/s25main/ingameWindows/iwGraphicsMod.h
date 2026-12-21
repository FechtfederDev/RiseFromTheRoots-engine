// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "IngameWindow.h"

/// Developer menu of the graphics mod (setting dev_menu, opened by the HD key): the items of graphicsMod::menu (one
/// per building block or group of them) with their stages, by group, the top group (new look, colour world)
/// above, and the HD package (hdAssets::getPackages). A change acts at once in the running game (as the control channel
/// does) and is saved in the settings file. Display only: nothing here touches game state, savegames, replays or
/// network, and the game runs on while the window is open.
class iwGraphicsMod : public IngameWindow
{
public:
    iwGraphicsMod();

private:
    void msgOptionGroupChange(unsigned ctrl_id, unsigned selection) override;
    void msgGroupOptionGroupChange(unsigned group_id, unsigned ctrl_id, unsigned selection) override;
    void msgButtonClick(unsigned ctrl_id) override;
    void msgPaintBefore() override;

    void addRow(Window& parent, unsigned index, const DrawPoint& pos);
    void setItem(unsigned index, unsigned value);
    void showGroup(unsigned group);
    /// Loads the next HD package and saves the choice in the settings
    void selectNextPackage();
    /// Selection of every row from the value in the running game (keys and control channel change it too)
    void updateRows();
    void updatePackageRow();

    unsigned shownGroup_;
};
