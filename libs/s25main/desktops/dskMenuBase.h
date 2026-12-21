// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Desktop.h"
#include <string>

class ctrlTextButton;
class glArchivItem_Bitmap;
namespace graphicsMod::uiMenuTree {
enum class Symbol;
} // namespace graphicsMod::uiMenuTree

/// Base class for all the desktops making up the menus
/// Adds the basic background logo and title and version texts at the bottom
class dskMenuBase : public Desktop
{
public:
    /// Create using the basic menu background
    dskMenuBase();
    /// Create using the specified background
    dskMenuBase(glArchivItem_Bitmap* background);

    enum ControlIds
    {
        ID_txtVersion,
        ID_txtURL,
        ID_txtCopyright,
        /// First free ID to use for own controls
        ID_FIRST_FREE
    };

    /// Left edge of the column of buttons in the units of the layout of RttR (800 x 600)
    static constexpr int BUTTON_COLUMN_LEFT = 115;

    void msgPaintBefore() override;

protected:
    /// The buttons with the IDs first to last form the column of buttons at BUTTON_COLUMN_LEFT. The graphics mod moves
    /// it as a whole, so that all menus keep it where the main menu has it
    void SetButtonColumn(unsigned firstId, unsigned lastId);
    /// A text button of the column at the top y of the layout. When the graphics mod draws the menu beside its tree
    /// (AddMenuTree), the button shows the symbol left of its text and stands in the column of the tree
    ctrlTextButton* AddColumnButton(unsigned id, int y, TextureColor tc, const std::string& text,
                                    graphicsMod::uiMenuTree::Symbol symbol);
    /// The graphics mod may draw its tree with the heading of the menu (none on the main menu) in place of the logo
    void AddMenuTree(unsigned id, unsigned logoId, const std::string& heading);

private:
    void addBottomTexts();
    /// With the interface theme the line of the graphics mod below the version texts, both on the bottom edge
    void PlaceBottomTexts();
    /// Puts the column beside the tree of the graphics mod while it is shown, else back into the layout of RttR. True
    /// while the tree is shown
    bool PlaceBesideTree();

    unsigned columnFirstId_ = 1, columnLastId_ = 0;
    int columnLeft_ = BUTTON_COLUMN_LEFT;
    bool isModFooterShown_ = false;
    bool hasTree_ = false, isTreeShown_ = false;
    unsigned logoId_ = 0;
};
