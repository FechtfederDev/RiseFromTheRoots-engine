// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "IngameWindow.h"
#include "graphicsMod/LandscapeChoice.h"
#include <vector>

/// Developer menu of the graphics mod (setting dev_menu, opened by the HD key): the items of graphicsMod::menu (one
/// per building block or group of them) with their stages, by group, the top group (new look, colour world)
/// above, and the HD packages for the graphics and for the ground (hdAssets::getTexturePacks, getGroundPackages). A
/// change acts at once in the running game (as the control channel does) and is saved in the settings file. Display
/// only: nothing here touches game state, savegames, replays or network, and the game runs on while the window is open.
class iwGraphicsMod : public IngameWindow
{
public:
    iwGraphicsMod();

    void msgOptionGroupChange(unsigned ctrl_id, unsigned selection) override;
    void msgGroupOptionGroupChange(unsigned group_id, unsigned ctrl_id, unsigned selection) override;
    void msgComboSelectItem(unsigned ctrl_id, unsigned selection) override;
    void msgButtonClick(unsigned ctrl_id) override;
    void msgPaintBefore() override;

private:
    void addRow(Window& parent, unsigned index, const DrawPoint& pos);
    void setItem(unsigned index, unsigned value);
    void showGroup(unsigned group);
    /// Loads the texture pack with this index in hdAssets::getTexturePacks and saves the choice in the settings
    void selectPackage(unsigned index);
    /// Draws the terrain from the entry with this index of landscapes_ and saves the choice in the settings
    void selectLandscape(unsigned index);
    /// Selection of every row from the value in the running game (keys and control channel change it too)
    void updateRows();
    void updatePackageRows();

    unsigned shownGroup_;
    std::vector<graphicsMod::landscapeChoice::Entry> landscapes_;
};
