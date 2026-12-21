// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "UiMenuTree.h"
#include "UiPainter.h"
#include "Window.h"
#include "controls/ctrlButton.h"
#include <array>
#include <functional>
#include <optional>
#include <string>
#include <vector>

class ctrlBaseText;
class ctrlCheck;
class ctrlOptionGroup;
class ctrlText;
class glArchivItem_Bitmap;

/// The settings of RttR (dskOptions) in the compact layout of the interface theme: the tabs at the top under the title,
/// the rows in two columns with headings, a switch for each choice between on and off and the buttons below at a fixed
/// place. The controls of the page stay the ones of RttR with their messages, only their places change.
namespace graphicsMod::uiSettingsPage {

/// Measures of the pages in the compact layout on their canvas of 3840 x 2160 pixels, the same on every page
namespace design {
    constexpr float CANVAS_HEIGHT = 2160.f;
    constexpr float CANVAS_MIDDLE = 1920.f;
    constexpr float BUTTON_HEIGHT = 77.f;
    constexpr float HEADING_HEIGHT = 84.f;
    /// A switch with the word of its state left of it
    constexpr float SWITCH_WIDTH = 120.f;
    constexpr float SWITCH_HEIGHT = 56.f;
    constexpr float STATE_WORD_GAP = 22.f;
    /// Middle of the symbol of a button from its left edge
    constexpr float SYMBOL_LEFT = 52.f;
    /// A control is at least this many lines of its text high (RttR: 22 units for a line of about 14)
    constexpr float CONTROL_LINES = 1.5f;
    /// Space between the text of a row and its control; a control is never narrower than this part of its width
    constexpr float LABEL_GAP = 24.f;
    constexpr float MIN_CONTROL_PART = 0.4f;
    /// Pages with tables (lobby, maps, campaigns): the content this wide in the middle, the headings of its parts at
    /// SECTION_TOP and the buttons below it at BUTTON_TOP, above the roots at the bottom
    constexpr float CONTENT_WIDTH = 3200.f;
    constexpr float SECTION_TOP = 380.f;
    constexpr float BUTTON_TOP = 1700.f;
    /// The name of a map below its picture is this high on the canvas, and at least this many lines of the text of the
    /// controls
    constexpr float MAP_NAME_HEIGHT = 64.f;
    constexpr float MAP_NAME_LINES = 1.3f;
    /// A fact of a map below its name is at least this many lines of the text of the controls high
    constexpr float FACT_LINES = 1.3f;
    /// The preview of a map in the aspect of the design, 448 x 388
    constexpr float MAP_PREVIEW_ASPECT = 388.f / 448.f;
} // namespace design

/// The compact layout is shown: the theme of the interface is shown and the new menus (switch ui_menu_tree) are on
bool isShown();

/// The text of a row without the colon RttR puts after it
std::string withoutColon(std::string text);

/// Height of a line of the text of the controls, 0 before the fonts are loaded
float getControlLineHeight();

/// Draws a switch between on and off as a pill in the rectangle (units of the screen)
void drawSwitch(const uiPainter::RectF& rect, bool isOn, bool isEnabled, bool isHover);

/// Places of the controls of a desktop that a compact layout moved, to put them back where they were made
class Placements
{
public:
    explicit Placements(const Window& desktop) : desktop_(desktop) {}

    /// Puts the window to the rectangle in units of the desktop
    void setPlace(Window& window, const uiPainter::RectF& rect);
    /// Puts the text without its colon with its left edge and vertical middle there (units of the desktop)
    void setLabelPlace(ctrlText& label, float left, float middle);
    /// Remembers the place and visibility of the window, so that it can be changed
    void save(Window& window);
    /// Changes the text of a control, restore brings the old one back
    void setText(Window& window, ctrlBaseText& control, const std::string& text);
    template<class T>
    void setText(T& control, const std::string& text)
    {
        setText(static_cast<Window&>(control), static_cast<ctrlBaseText&>(control), text);
    }
    /// Changes the texture of a button, restore brings the old one back
    void setTexture(ctrlButton& button, TextureColor texture);
    /// The text a control had before setText, nullptr if it was not changed
    const std::string* getSavedText(const ctrlBaseText& control) const;
    /// Puts every saved control back
    void restore();
    /// Forgets the saved controls inside the window, before it is deleted
    void forget(const Window& parent);

private:
    struct Saved
    {
        Window* window;
        DrawPoint pos;
        Extent size;
        bool isVisible;
    };
    const Window& desktop_;
    std::vector<Saved> saved_;
    struct SavedText
    {
        const Window* window;
        ctrlBaseText* control;
        std::string text;
    };
    std::vector<SavedText> savedTexts_;
    struct SavedTexture
    {
        ctrlButton* button;
        TextureColor texture;
    };
    std::vector<SavedTexture> savedTextures_;
};

/// A switch for a check box: shows its state as a pill and passes a click on to it. The check box stays hidden at the
/// place of the switch.
class CheckSwitch : public Window
{
public:
    CheckSwitch(Window* parent, unsigned id, ctrlCheck& check);

    bool msgLeftDown(const MouseCoords& mc) override;
    bool msgMouseMove(const MouseCoords& mc) override;

protected:
    void drawImpl() override;

private:
    ctrlCheck& check_;
    bool isHover_ = false;
};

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

/// Draws the heading of a section in bronze capitals with a hair line after it to right (units of the screen)
void drawHeading(const Geometry& geometry, float left, float right, float top, const std::string& text);
/// Draws the title of the page with the stroke below it, the desktop at origin
void drawTitle(const Geometry& geometry, const DrawPoint& origin, const std::string& text);
/// Draws the frame of a picture like the edge of the plate of an engraving: two bronze lines with small squares at the
/// corners (units of the screen)
void drawPlateFrame(const Geometry& geometry, const uiPainter::RectF& picture);
/// Draws the symbol of a button at its left and its text left-aligned after it, for a button whose own text is empty
void drawSymbolButton(const Geometry& geometry, const uiPainter::RectF& visible, const Window& button,
                      uiMenuTree::Symbol symbol, const std::string& text);
/// Draws the two lines of the footer of the menus with the tree at the bottom of a desktop that has no footer of its
/// own (uiFooter::getTreeLines), nothing without them
void drawTreeFooter(const Window& desktop);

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
    /// Width of the controls in parts of the usual one, for long names in a list
    float controlWidth = 1.f;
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
    void apply(const Geometry& geometry);
    void placeRow(const Geometry& geometry, unsigned column, float top, const Row& row);
    void placeBelow(const Geometry& geometry, unsigned column, float top, const Row& row);
    void drawSymbols(const Geometry& geometry) const;

    ctrlText& title_;
    std::vector<Tab> tabs_;
    std::vector<BottomButton> bottom_;
    ctrlText* hint_ = nullptr;
    std::vector<Window*> onlyCompact_;
    std::vector<Switch*> switches_;
    Placements placements_;
    bool isPlaced_ = false;
    Extent placedSize_;
};

/// Height of the frame line above the footer of the menus with the tree (uiFooter::getTreeFooterPlacement) on the
/// visible part of a desktop, from its top: half a line above the upper line of the footer
float getLineAboveTreeFooter(const Extent& visibleSize, int lineHeight);

/// The roots at the bottom of a page in the compact layout, below its controls, where they leave them free
class Decoration : public Window
{
public:
    /// Bottom of the lowest control of the page on the screen, nothing while the page is not in the compact layout
    using ContentBottom = std::function<std::optional<float>()>;

    Decoration(Window* parent, unsigned id, ContentBottom getContentBottom, const glArchivItem_Bitmap& background);

    /// Left edge of the content on the screen: the roots come in at the left bottom corner beside it
    using ContentLeft = std::function<float()>;
    /// Shows the corner of the roots with young branches left of the roots along the bottom
    void setCorner(ContentLeft getContentLeft) { getContentLeft_ = std::move(getContentLeft); }
    /// For a desktop that draws the footer of the menus with the tree (drawTreeFooter) without a status line: the roots
    /// end on a frame line above the footer instead of running into its lines
    void setAboveTreeFooter() { isAboveTreeFooter_ = true; }

protected:
    void drawImpl() override;

private:
    /// Bottom of the roots on the screen: the frame of the theme, above the footer if it is shown
    float getRootsBottom(float frameBottom) const;

    ContentBottom getContentBottom_;
    ContentLeft getContentLeft_;
    const glArchivItem_Bitmap& background_;
    bool isAboveTreeFooter_ = false;
};

} // namespace graphicsMod::uiSettingsPage
