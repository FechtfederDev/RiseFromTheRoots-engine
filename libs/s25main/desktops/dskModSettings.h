// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Desktop.h"
#include <memory>
#include <string>
#include <vector>

struct WorldDescription;
namespace graphicsMod::menu {
struct Item;
}
namespace graphicsMod::assetViewer {
class SetPreview;
}

/// Pages "Graphics" and "Game options" of the workshop of the graphics mod: the settings of the mod outside of a game,
/// in the same settings ([graphics_mod]) the developer menu (iwGraphicsMod) changes. Tabs on the left, the rows of the
/// chosen tab on the right. For every player, the graphics: the new look as one switch, the graphics set, the ground
/// textures and the choice of each landscape (the graphics set, the original files or a texture pack); the game
/// options: the theme of the interface (turning it off tells first that the all key in the main menu turns it back on)
/// and the extensions of the play (graphicsMod::menu::getGameOptions), each on or off. With the developer menu (setting
/// dev_menu) also the single switches of the look by the groups of the menu (graphics) and the finer settings of the
/// zoom (game options). The graphics show a preview of a few buildings in the chosen set and of the terrain of each
/// landscape. A change acts at once and is saved. Offered while the theme of the interface is.
class dskModSettings : public Desktop
{
public:
    enum class Page
    {
        Graphics,
        GameOptions
    };

    explicit dskModSettings(Page page);
    ~dskModSettings() override;

    /// The page is offered: the theme of the interface is active
    static bool isOffered();

private:
    struct Tab
    {
        std::string name;
        /// Rows of the tab, in the graphics tab followed by the choices of the packages
        std::vector<const graphicsMod::menu::Item*> items;
        bool hasPackages = false;
    };

    void msgButtonClick(unsigned ctrl_id) override;
    void msgOptionGroupChange(unsigned ctrl_id, unsigned selection) override;
    void msgGroupOptionGroupChange(unsigned group_id, unsigned ctrl_id, unsigned selection) override;
    void msgGroupComboSelectItem(unsigned group_id, unsigned ctrl_id, unsigned selection) override;
    void msgPaintBefore() override;
    void drawImpl() override;
    void msgMsgBoxResult(unsigned msgbox_id, MsgboxResult mbr) override;

    void addTabs();
    /// The tabs of the graphics page: the graphics for the players, with the developer menu the groups of the look
    void addGraphicsTabs();
    /// The tabs of the game options: the options for the players, with the developer menu the finer zoom settings
    void addGameOptionTabs();
    /// Adds the choices of the graphics set, the ground and the landscapes below the rows of the tab
    void addPackageRows(Window& tab, int top);
    void showTab(unsigned index);
    void selectSet(unsigned index);
    void selectLandscape(unsigned landscape, unsigned index);
    /// Every row and choice of the shown tab from the running game (the keys and the developer menu change it too)
    void updateRows();
    void updatePackageRows(Window& tab);
    /// Adds the frames of the preview of the graphics set and of the terrain of each landscape
    void addPreview(Window& tab, int top);
    /// The preview follows the graphics set and the choices of the landscapes in the running game
    void updatePreview();

    const Page page_;
    std::vector<Tab> tabs_;
    unsigned shownTab_ = 0;
    /// Choices of each landscape after the graphics set and the original files: the names of the packs
    std::vector<std::vector<std::string>> landscapePacks_;
    /// Graphics of the chosen set and terrain of the landscapes, only on the page of the graphics
    std::unique_ptr<graphicsMod::assetViewer::SetPreview> preview_;
    /// Description of the world for the textures of the terrain, nullptr if it cannot be loaded
    std::unique_ptr<WorldDescription> world_;
};
