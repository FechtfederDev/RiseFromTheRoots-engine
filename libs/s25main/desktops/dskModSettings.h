// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Desktop.h"
#include <memory>
#include <string>
#include <vector>

struct WorldDescription;
namespace graphicsMod::assetViewer {
class SetPreview;
}
namespace hdAssets {
struct PackageInfo;
}

/// Page "Options" of the workshop of the graphics mod: all settings of the mod outside of a game for the players, in
/// the same settings ([graphics_mod]) the developer menu (iwGraphicsMod) changes, which alone has the single switches.
/// The switches of graphicsMod::playerOptions, the asset set with a preview of a few buildings in it ("Original": the
/// new look off), the switch of the texture packs and the choice of each landscape (the original files or a texture
/// pack; while the switch is off locked as the new look with its HD ground, as the original files with the new look off
/// too) with its terrain. The new look and the texture packs exclude each other. Turning the interface off tells first
/// that the all key in the main menu turns it back on. A change acts at once (an asset set is loaded when the page is
/// left) and is saved. The page is usable with and without the theme of the interface; with its new menus the same
/// controls stand in the compact layout of the settings (graphicsMod::uiSettingsPage).
class dskModSettings : public Desktop
{
public:
    dskModSettings();
    ~dskModSettings() override;

    /// Start reading the pictures of the preview in the background, so that the page opens at once
    static void prefetchPreview();

private:
    void msgButtonClick(unsigned ctrl_id) override;
    void msgGroupOptionGroupChange(unsigned group_id, unsigned ctrl_id, unsigned selection) override;
    void msgGroupComboSelectItem(unsigned group_id, unsigned ctrl_id, unsigned selection) override;
    void msgPaintBefore() override;
    void msgScreenResize(const ScreenResizeEvent& sr) override;
    void drawImpl() override;
    void msgMsgBoxResult(unsigned msgbox_id, MsgboxResult mbr) override;

    void addContent(Window& content);
    /// Adds the frames of the preview of the asset set, returns the top below them
    int addPreview(Window& content, int top);
    /// Adds the switch of the texture packs and the choice of each landscape with its terrain
    void addLandscapeRows(Window& group, int top);
    /// Describes the controls for the compact layout
    void addCompactPage();
    /// Switches the graphics of the new look in the settings and at once
    void setNewLook(bool isOn);
    /// Choose the asset set (saved), loaded when the page is left (loadChosenSet); after the sets: the original
    void selectSet(unsigned index);
    /// The set chosen on the page, else the one loaded
    const hdAssets::PackageInfo* getShownSet() const;
    /// Load the set chosen on the page, if it cannot be read the one before stays (also in the settings)
    void loadChosenSet();
    void selectLandscape(unsigned landscape, unsigned index);
    /// Every switch and choice from the running game (the keys and the developer menu change it too)
    void updateRows();
    void updateLandscapeRows(Window& group);
    /// The preview follows the asset set and the choices of the landscapes in the running game
    void updatePreview();

    /// Choices of each landscape after the original files: the names of the packs
    std::vector<std::vector<std::string>> landscapePacks_;
    /// Graphics of the chosen set and terrain of the landscapes
    std::unique_ptr<graphicsMod::assetViewer::SetPreview> preview_;
    /// Description of the world for the textures of the terrain, nullptr if it cannot be loaded
    std::unique_ptr<WorldDescription> world_;
    /// Asset set chosen on the page and not loaded yet
    const hdAssets::PackageInfo* chosenSet_ = nullptr;
};
