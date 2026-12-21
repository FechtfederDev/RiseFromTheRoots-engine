// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "UiMenuTree.h"
#include "Window.h"
#include "controls/ctrlTextButton.h"

/// Controls of the main menu as a tree (uiMenuTree). Without the tree they draw as the controls of RttR or nothing.
namespace graphicsMod::uiMenuTree {

/// A text button of the column of the main menu. Beside the tree it shows a symbol left of its text and stands where
/// the tree puts it (placeBesideTree); otherwise it is the text button of RttR.
class SymbolButton : public ctrlTextButton
{
public:
    /// originalTop: top of the button in the layout of RttR (800 x 600), its place in the column
    SymbolButton(Window* parent, unsigned id, const DrawPoint& pos, const Extent& size, TextureColor tc,
                 const std::string& text, const glFont* font, Symbol symbol, int originalTop);

    /// Moves the button to its place in the column beside the tree on the visible part of the desktop
    void placeBesideTree(const uiPainter::RectF& visible);

protected:
    void drawContent() const override;

private:
    Symbol symbol_;
    int originalTop_;
};

/// The tree, its roots and the chronicle beside the column, drawn over the whole desktop
class TreePicture : public Window
{
public:
    TreePicture(Window* parent, unsigned id);

protected:
    void drawImpl() override;
};

/// The visible part of the desktop of the size in units
uiPainter::RectF getVisible(const Extent& desktopSize);

} // namespace graphicsMod::uiMenuTree
