// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "UiMenuTree.h"
#include "Window.h"
#include "controls/ctrlText.h"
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
    /// Moves the button back to the place it was made at
    void placeAsOriginal();

protected:
    void drawContent() const override;

private:
    Symbol symbol_;
    int originalTop_;
    DrawPoint originalPos_;
    Extent originalSize_;
};

/// The tree, its roots and the chronicle beside the column, drawn over the whole desktop. A sub menu names itself in
/// a heading above the column.
class TreePicture : public Window
{
public:
    TreePicture(Window* parent, unsigned id, std::string heading);

    /// The tree was on the screen before this picture was made: it stays in place instead of entering with the desktop
    bool isContinued() const { return isContinued_; }

protected:
    void drawImpl() override;

private:
    std::string heading_;
    bool isContinued_;
};

/// A text of the footer: stays in place, like the tree, while the other controls of a desktop enter after a menu that
/// showed the tree
class SteadyText : public ctrlText
{
public:
    SteadyText(Window* parent, unsigned id, const DrawPoint& pos, const std::string& text, unsigned color,
               FontStyle format, const glFont* font);

    /// The tree was on the screen before this text was made
    bool isContinued() const { return isContinued_; }

protected:
    void drawImpl() override;

private:
    bool isContinued_;
};

/// The visible part of the desktop of the size in units
uiPainter::RectF getVisible(const Extent& desktopSize);

/// Draws the symbol in the column of the symbols of a button of the column whose left edge and vertical middle are
/// leftMiddle, and the text left-aligned beside it
void drawSymbolAndText(const uiPainter::RectF& visible, const DrawPoint& leftMiddle, Symbol symbol,
                       uiTokens::Rgba symbolColor, const glFont& font, const std::string& text, unsigned textColor);

/// Draws the heading above the column of buttons beside the tree: inscription capitals in bronze with a hairline after
/// them to the right edge of the column, smaller where the heading is wider than the column
void drawColumnHeading(const uiPainter::RectF& visible, const std::string& heading, float alpha);

/// Rectangle of a button of the column in units of the desktop (see getButtonRect), its edges on lines of the grid of
/// the background
uiPainter::RectF getColumnButtonRect(const uiPainter::RectF& visible, int originalTop);

} // namespace graphicsMod::uiMenuTree
