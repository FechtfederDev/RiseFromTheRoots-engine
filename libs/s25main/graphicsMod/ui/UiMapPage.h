// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "UiMapGallery.h"
#include "UiMenuTree.h"
#include "UiPainter.h"
#include "UiSettingsPage.h"
#include "Window.h"
#include "helpers/EnumArray.h"
#include <functional>
#include <string>
#include <utility>
#include <vector>

class ctrlOptionGroup;
class ctrlTable;
class ctrlText;
class glArchivItem_Bitmap;

/// The selection of maps (dskSelectMap) in the compact layout of the interface theme: the title, the categories as a
/// narrow list with symbols at the left, the table of the maps in the middle, a large preview in a frame with the name
/// and the facts of the chosen map at the right, the buttons below and the roots with young branches at the left
/// bottom corner. The controls stay the ones of RttR with their messages, only their places change.
namespace graphicsMod::uiMapPage {

/// The compact layout is shown (see uiSettingsPage::isShown)
bool isShown();

/// Buttons below the page
enum class Button
{
    RandomMap,
    RandomMapSettings,
    LoadGame,
    Back,
    Continue
};
constexpr auto maxEnumValue(Button)
{
    return Button::Continue;
}

/// The places of the parts of the page in units of the desktop, on a canvas of the height of the visible part
class Geometry
{
public:
    /// lineHeight: height of the text of the controls; the rows grow if it does not fit
    Geometry(const uiPainter::RectF& visible, float lineHeight);

    const uiSettingsPage::Geometry& getPage() const { return page_; }
    float getScale() const { return page_.getScale(); }

    float getContentLeft() const;
    float getContentRight() const;
    float getSectionTop() const;
    float getHeadingHeight() const;

    float getCategoriesRight() const;
    uiPainter::RectF getCategory(unsigned index) const;
    /// The table of the maps below its heading and the line with their number below it
    uiPainter::RectF getTable() const;
    /// The two symbols to switch between the table and the pictures, at the right of the heading of the table
    uiPainter::RectF getViewSymbols() const;
    float getCountMiddle() const;

    float getPreviewLeft() const;
    uiPainter::RectF getPreview() const;
    float getMapNameTop() const;
    float getMapNameSize() const;
    /// A fact of the map below its name: the top and the height of its row
    float getFactTop(unsigned index) const;
    float getFactHeight() const;
    float getStartMarkSize() const;

    uiPainter::RectF getButton(Button button) const;
    /// Lowest part of the page: the bottom of the buttons
    float getBottom() const;

private:
    float getEntryHeight() const;
    float getButtonHeight() const;

    float lineHeight_;
    uiSettingsPage::Geometry page_;
};

/// The controls of the selection the page places
struct Controls
{
    ctrlText* title;
    ctrlOptionGroup* categories;
    /// Symbol of each button of the categories, by its ID in the group
    std::vector<uiMenuTree::Symbol> categorySymbols;
    ctrlTable* table;
    Window* preview;
    /// Texts of RttR with the name and the file of the chosen map, the page draws them anew
    ctrlText* mapName;
    ctrlText* mapFile;
    helpers::EnumArray<Window*, Button> buttons;
    /// Columns of the table the pictures of the maps show
    uiMapGallery::Columns galleryColumns;
    /// Facts of the chosen map: name and value, nothing without a chosen map
    std::function<std::vector<std::pair<std::string, std::string>>()> getFacts;
};

/// Places the controls of the selection and draws the title, the headings, the symbols, the facts and the footer. A
/// control of the desktop with an ID after all others, so that it is drawn above them; the next ID is the one of the
/// pictures of the maps (uiMapGallery::Gallery).
class Page : public Window
{
public:
    Page(Window* parent, unsigned id, Controls controls);

    /// Puts the controls into the compact layout while it is shown, else back where they were made. Before each
    /// frame.
    void place();
    /// Puts every control back where it was made, before the desktop scales them to a new size
    void restore();
    /// Adds the roots at the bottom of the desktop with this background, with young branches at the left bottom
    /// corner, as a control with the lowest id
    void addDecoration(unsigned id, const glArchivItem_Bitmap& background);

    bool isPlaced() const { return isPlaced_; }
    Geometry getGeometry() const;

protected:
    void drawImpl() override;

private:
    void drawCategories(const Geometry& geometry) const;
    void drawPreview(const Geometry& geometry) const;
    /// The start positions of the players on the map
    void drawStarts(const Geometry& geometry) const;
    const std::string& getOriginalText(const Window& control) const;

    Controls controls_;
    uiMapGallery::Gallery* gallery_;
    uiSettingsPage::Placements placements_;
    bool isPlaced_ = false;
    Extent placedSize_;
};

/// Draws facts as lines of their name and value (units of the screen) from the top down: the values in a column after
/// the longest name, a path too long for its line goes on in the next one after its folder
void drawFacts(const std::vector<std::pair<std::string, std::string>>& facts, float left, float right, float top,
               float lineHeight, float labelGap);

/// The path of a map file as the player knows it: relative to the folder with the folders of the game, or to the
/// folder of the user (with its name in front), else the whole path
std::string getShownPath(const std::string& path, const std::string& gameFolder, const std::string& userFolder);

} // namespace graphicsMod::uiMapPage
