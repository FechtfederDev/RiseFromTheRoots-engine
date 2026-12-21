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
namespace hdAssets {
struct PackageInfo;
}

/// Pages "Graphics" and "Game options" of the workshop of the graphics mod: the settings of the mod outside of a game
/// for the players, in the same settings ([graphics_mod]) the developer menu (iwGraphicsMod) changes, which alone has
/// the single switches. Tabs on the left, the rows of the chosen tab on the right. The graphics: the new look as one
/// switch, the graphics set with a preview of a few buildings in it, the switch of the texture packs and the choice of
/// each landscape (the original files or a texture pack; while the switch is off locked as the new look with its HD
/// ground, as the original files with the new look off too) with its terrain below it; the new look and the texture
/// packs exclude each other. The game options: the theme of the interface (turning it off tells first that the all key
/// in the main menu turns it back on) and the extensions of the play (graphicsMod::menu::getGameOptions), each on or
/// off. A change acts at once (a graphics set is loaded when the page is left) and is saved. Offered while the theme of
/// the interface is. With the new menus of the theme the same controls stand in the compact layout of the settings
/// (graphicsMod::uiSettingsPage).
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
    /// Start reading the pictures of the preview of the graphics page in the background, so that it opens at once
    static void prefetchPreview();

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
    void msgGroupProgressChange(unsigned group_id, unsigned ctrl_id, unsigned short position) override;
    void msgPaintBefore() override;
    void msgScreenResize(const ScreenResizeEvent& sr) override;
    void drawImpl() override;
    void msgMsgBoxResult(unsigned msgbox_id, MsgboxResult mbr) override;

    void addTabs();
    /// Describes the controls of the tabs for the compact layout
    void addCompactPage();
    /// The tab of the graphics page
    void addGraphicsTabs();
    /// The tab of the game options
    void addGameOptionTabs();
    /// Adds the choice of the graphics set with its preview and the group of the landscapes below the rows of the tab
    void addPackageRows(Window& tab, int top);
    void showTab(unsigned index);
    /// Choose the graphics set (saved), loaded when the page is left (loadChosenSet)
    void selectSet(unsigned index);
    /// The set chosen on the page, else the one loaded
    const hdAssets::PackageInfo* getShownSet() const;
    /// Load the set chosen on the page, if it cannot be read the one before stays (also in the settings)
    void loadChosenSet();
    void selectLandscape(unsigned landscape, unsigned index);
    /// Every row and choice of the shown tab from the running game (the keys and the developer menu change it too)
    void updateRows();
    void updatePackageRows(Window& tab);
    void updateLandscapeRows(Window& group);
    /// Adds the slider of the strength of the wall light (percent) below the choice of the graphics set
    void addWallLightRow(Window& tab, int top);
    /// Sets the strength of the wall light in percent (saved)
    void setWallLight(unsigned percent);
    /// Adds the choice of the colour world of the new look
    void addColourWorldRow(Window& tab, int top);
    /// Adds the switch of the texture packs and the choice of each landscape with its terrain below it
    void addLandscapeRows(Window& group, int top);
    /// Adds the frames of the preview of the graphics set, returns the top below them
    int addPreview(Window& tab, int top);
    /// The preview follows the graphics set and the choices of the landscapes in the running game
    void updatePreview();

    const Page page_;
    std::vector<Tab> tabs_;
    unsigned shownTab_ = 0;
    /// Choices of each landscape after the original files: the names of the packs
    std::vector<std::vector<std::string>> landscapePacks_;
    /// Graphics of the chosen set and terrain of the landscapes, only on the page of the graphics
    std::unique_ptr<graphicsMod::assetViewer::SetPreview> preview_;
    /// Description of the world for the textures of the terrain, nullptr if it cannot be loaded
    std::unique_ptr<WorldDescription> world_;
    /// Graphics set chosen on the page and not loaded yet
    const hdAssets::PackageInfo* chosenSet_ = nullptr;
};
