// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "UiMenuTree.h"
#include "UiPainter.h"
#include "Window.h"
#include "controls/ctrlButton.h"
#include <array>
#include <optional>
#include <string>
#include <vector>

class ctrlOptionGroup;
class ctrlText;
class glArchivItem_Bitmap;

/// The settings of RttR (dskOptions) in the compact layout of the interface theme: the tabs at the top under the title,
/// the rows in two columns with headings, a switch for each choice between on and off and the buttons below at a fixed
/// place. The controls of the page stay the ones of RttR with their messages, only their places change.
namespace graphicsMod::uiSettingsPage {

/// The compact layout is shown: the theme of the interface is shown and the new menus (switch ui_menu_tree) are on
bool isShown();

/// Switch between on and off for a group of two buttons: shows the state of the group as a pill and selects the other
/// button of the group when clicked, as a click on it would
class Switch : public ctrlButton
{
public:
    /// Button IDs of the group for on and off
    static constexpr unsigned ON_ID = 1;
    static constexpr unsigned OFF_ID = 0;

    Switch(Window* parent, unsigned id, ctrlOptionGroup& group);

    bool isOn() const;
    bool msgLeftUp(const MouseCoords& mc) override;

protected:
    void drawImpl() override;
    void drawContent() const override {}

private:
    /// The button of the group a click selects, nullptr if it is disabled
    ctrlButton* getOther() const;

    ctrlOptionGroup& group_;
};

/// The places of the parts of the page on the visible part of the desktop. The page is drawn on a canvas of the height
/// of the screen, the content stands in the middle of the visible width.
class Geometry
{
public:
    /// lineHeight: height of the text of the controls; the rows grow if it does not fit
    Geometry(const uiPainter::RectF& visible, float lineHeight);

    float toX(float canvasX) const;
    float toY(float canvasY) const;
    float getScale() const { return scale_; }
    /// Vertical scale of the rows and buttons: the canvas scale, larger if the text does not fit
    float getRowScale() const { return rowScale_; }

    uiPainter::RectF getTab(unsigned index, unsigned count) const;
    /// Button below the rows, side by side in the middle from the left, below the bottom of the content
    uiPainter::RectF getBottomButton(unsigned index, unsigned count, float contentBottom) const;
    /// Middle of the title and the top of its stroke
    float getTitleMiddleX() const;
    float getTitleTop() const;
    float getTitleSize() const;
    uiPainter::RectF getTitleStroke() const;

    float getColumnLeft(unsigned column) const;
    float getColumnRight(unsigned column) const;
    float getContentTop() const;
    float getHeadingHeight() const;
    float getSectionGap() const;
    float getRowHeight() const;
    float getHeadingSize() const;
    /// Control of a row (right-aligned in the column) with the top of the row
    uiPainter::RectF getControl(unsigned column, float rowTop, float width) const;
    float getControlWidth() const;
    uiPainter::RectF getSwitch(unsigned column, float rowTop) const;
    /// Right edge of the word of the state left of the switch
    float getStateWordRight(unsigned column) const;
    /// Picture beside the controls of a row and the one above it
    uiPainter::RectF getPicture(unsigned column, float rowTop) const;
    /// Middle of the symbol in a button
    float getSymbolCentre(const uiPainter::RectF& button) const;
    /// Places of count controls side by side over the width of the column, from top to bottom
    uiPainter::RectF getBelow(unsigned column, float top, float bottom, unsigned index, unsigned count) const;

private:
    uiPainter::RectF visible_;
    float scale_;
    float rowScale_;
    float left_;
};

/// The control of a row and how it is shown
enum class RowKind
{
    /// A choice, an input or a button right-aligned in the column; several controls of the row share the place (one of
    /// them is shown at a time)
    Control,
    /// Only the text of the row, for the controls below it
    Text,
    /// A group of the buttons on (ON_ID) and off (OFF_ID) shown as a switch
    Switch,
    /// The buttons of a group side by side in the place of a control, in the order given
    Segments,
    /// A slider of the volume with the group on/off as a switch right of it
    Volume,
    /// An input with a small one right of it (server and port)
    Pair,
    /// A button that opens something: the row is named with the text of the button, the button reads actionText
    Action
};

struct Row
{
    RowKind kind;
    /// Text of the row, nullptr for an action
    ctrlText* label;
    std::vector<Window*> controls;
    std::string actionText = {};
    std::optional<uiMenuTree::Symbol> symbol = {};
    /// Picture beside the controls of this row and of the one above it
    Window* picture = nullptr;
    /// A smaller text below the text of the row
    ctrlText* note = nullptr;
    /// Controls side by side over the width of the column below the row (pictures of a preview), in this many rows
    std::vector<Window*> below = {};
    float belowRows = 0.f;
};

struct Section
{
    std::string heading;
    std::vector<Row> rows;
};

struct Tab
{
    /// nullptr for the single tab of a page, the title names it
    Window* button;
    uiMenuTree::Symbol symbol;
    /// Group with the controls of the tab, visible while it is chosen
    Window* content;
    std::array<std::vector<Section>, 2> columns;
};

struct BottomButton
{
    Window* button;
    uiMenuTree::Symbol symbol;
};

/// Places the controls of the page and draws the title, the headings and the symbols. A control of the desktop with an
/// ID after all others, so that it is drawn above them.
class Page : public Window
{
public:
    /// onlyCompact: controls that are shown only in the compact layout
    Page(Window* parent, unsigned id, ctrlText& title, std::vector<Tab> tabs, std::vector<BottomButton> bottom,
         std::vector<Window*> onlyCompact);

    /// Puts the controls into the compact layout while it is shown, else back where they were made. Before each
    /// frame.
    void place();
    /// Puts every control back where it was made, before the desktop scales them to a new size
    void restore();

    /// Switch shown for the group of a row, nullptr if there is none
    Switch* getSwitch(const ctrlOptionGroup& group) const;
    /// A line of text at the left edge of the content beside the buttons below
    void setHint(ctrlText& hint) { hint_ = &hint; }

    /// Adds the roots at the bottom of the desktop with this background below the page (uiMenuTree::
    /// drawRootDecoration), as a control with the id: the lowest id of the desktop draws them below its controls
    void addDecoration(unsigned id, const glArchivItem_Bitmap& background);
    /// The page is in the compact layout
    bool isPlaced() const { return isPlaced_; }
    /// Bottom of the lowest control of the page on the screen, the buttons below the rows
    float getBottom() const;

protected:
    void drawImpl() override;

private:
    struct Saved
    {
        Window* window;
        DrawPoint pos;
        Extent size;
        bool isVisible;
    };
    void save(Window& window);
    void apply(const Geometry& geometry);
    void placeRow(const Geometry& geometry, unsigned column, float top, const Row& row);
    void placeBelow(const Geometry& geometry, unsigned column, float top, const Row& row);
    void drawSymbols(const Geometry& geometry) const;
    void setPlace(Window& window, const uiPainter::RectF& rect);
    void setLabelPlace(ctrlText& label, float left, float middle);

    ctrlText& title_;
    std::vector<Tab> tabs_;
    std::vector<BottomButton> bottom_;
    ctrlText* hint_ = nullptr;
    std::vector<Window*> onlyCompact_;
    std::vector<Switch*> switches_;
    std::vector<Saved> saved_;
    std::vector<std::pair<ctrlText*, std::string>> savedLabels_;
    std::vector<std::pair<Window*, std::string>> savedActionTexts_;
    bool isPlaced_ = false;
    Extent placedSize_;
};

/// The roots at the bottom of a page in the compact layout, below its controls, where they leave them free
class Decoration : public Window
{
public:
    Decoration(Window* parent, unsigned id, const Page& page, const glArchivItem_Bitmap& background);

protected:
    void drawImpl() override;

private:
    const Page& page_;
    const glArchivItem_Bitmap& background_;
};

} // namespace graphicsMod::uiSettingsPage
