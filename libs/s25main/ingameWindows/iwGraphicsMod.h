// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "IngameWindow.h"
#include "graphicsMod/LandscapeChoice.h"
#include <memory>
#include <vector>

namespace graphicsMod::reg {
enum class Key : unsigned;
} // namespace graphicsMod::reg
namespace graphicsMod::menu {
struct Item;
} // namespace graphicsMod::menu

/// Developer menu of the graphics mod (setting dev_menu, opened by the HD key): the items of graphicsMod::menu (one
/// per building block or group of them) with their stages. One page is shown, the window is as high as that page
/// needs. The overview holds the few most used items (menu::getOverview), the graphics set and the ground textures
/// (hdAssets::getTexturePacks, getGroundPackages); the prototypes to check list every prototype, the newest first
/// (menu::getPrototypesToCheck). A button shows the groups of all settings: one page per group, the colour balance
/// and the pages of the values in units. A change acts at once in the running game (as the control channel does) and
/// is saved in the settings file. Display only: nothing here touches game state, savegames, replays or network, and
/// the game runs on while the window is open.
class ctrlOptionGroup;
namespace graphicsMod::colourBalance {
class SlotRows;
}

class iwGraphicsMod : public IngameWindow
{
public:
    iwGraphicsMod();
    ~iwGraphicsMod() override;

    /// Opens or closes the window of the graphics mod that belongs to the key (graphicsMod::modKeys): this one or the
    /// console. Returns false for another key.
    static bool toggleWindowOfKey(const KeyEvent& ke);

    void msgOptionGroupChange(unsigned ctrl_id, unsigned selection) override;
    void msgGroupOptionGroupChange(unsigned group_id, unsigned ctrl_id, unsigned selection) override;
    void msgGroupComboSelectItem(unsigned group_id, unsigned ctrl_id, unsigned selection) override;
    void msgButtonClick(unsigned ctrl_id) override;
    void msgGroupProgressChange(unsigned group_id, unsigned ctrl_id, unsigned short position) override;
    void msgGroupButtonClick(unsigned group_id, unsigned ctrl_id) override;
    void msgPaintBefore() override;
    bool msgLeftUp(const MouseCoords& mc) override;
    bool msgMouseMove(const MouseCoords& mc) override;

private:
    /// The group of the colour balance (graphicsMod::colourBalance): a slider per value in its unit, per class a
    /// button for the measured start
    void addColourBalance(ctrlOptionGroup* groups, const DrawPoint& buttonPos, DrawPoint pos);
    void updateColourBalance();
    /// The pages of the prototypes with values in units: their switch and a slider per value
    void addSliderPages(ctrlOptionGroup* groups, const DrawPoint& buttonPos);
    void updateSliderPages();
    /// Sets a value of a page of sliders in the settings and in the running game
    void setSliderValue(graphicsMod::reg::Key key, int value);
    /// Places the rows of the colour balance: per class a header, the sliders only for the class opened
    void layoutBalance();
    /// Sizes the window for the group shown and moves the buttons at its bottom
    void relayout();
    /// Hides the window while a slider is held, so that the effect on the world can be seen; shows it again after
    void setSeeThrough(bool seeThrough);
    /// The page of the overview and the one of the prototypes to check
    void addOverview();
    void addCheckList();
    /// Shows or hides the buttons of the groups of all settings and the button of the defaults
    void showAllSettings(bool shown);
    void addRow(Window& parent, unsigned index, const DrawPoint& pos);
    void setItem(unsigned index, unsigned value);
    void choose(const graphicsMod::menu::Item& item, unsigned value);
    void showGroup(unsigned group);
    /// Chooses the graphics set with this index of sets_ and saves the choice in the settings
    void selectSet(unsigned index);
    /// Chooses the ground textures with this index in the list and saves the choice in the settings
    void selectGround(unsigned index);
    /// Selection of every row from the value in the running game (keys and control channel change it too)
    void updateRows();
    void updatePackageRows();

    unsigned shownGroup_;
    unsigned openClass_;
    bool isSeeThrough_;
    std::vector<graphicsMod::landscapeChoice::Entry> sets_;
    std::unique_ptr<graphicsMod::colourBalance::SlotRows> slotRows_;
};
