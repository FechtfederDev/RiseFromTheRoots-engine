// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "UiMenuTree.h"
#include "UiPainter.h"
#include "UiSettingsPage.h"
#include "Window.h"
#include "helpers/EnumArray.h"
#include <array>
#include <functional>
#include <optional>
#include <string>
#include <vector>

class ctrlCheck;
class ctrlText;
class glArchivItem_Bitmap;

/// The game lobby (dskGameLobby) in the compact layout of the interface theme: the title, the players as rows of a
/// table with a heading for each column, the settings of the game in two columns below it, the map with its name, the
/// chat and the buttons at the right, the roots and the footer at the bottom. The controls stay the ones of RttR with
/// their messages, only their places change; the rows of the players are made anew by the lobby and placed again.
namespace graphicsMod::uiLobbyPage {

/// The compact layout is shown (see uiSettingsPage::isShown)
bool isShown();

/// Columns of the table of the players
enum class Column
{
    /// Button to swap the own place with that of the row
    Swap,
    Name,
    Nation,
    Portrait,
    Color,
    Team,
    Ready,
    Ping,
    /// Player of a saved game who takes the row
    PastPlayer
};
constexpr auto maxEnumValue(Column)
{
    return Column::PastPlayer;
}

/// Which parts the lobby has
struct Shape
{
    unsigned numRows;
    bool hasSwap;
    bool hasReadyAndPing;
    bool hasPastPlayer;
    /// The map or the text that there is no preview of it
    bool hasMap;
    bool hasChat;
    /// The chat has tabs for the game and the lobby
    bool hasChatTabs;
};

/// Widths of the texts of the page in units of the desktop, measured with the fonts of the controls. Where the design
/// leaves less room on a small screen, a column grows to them: the table takes it from the name and the map, the
/// settings from each other.
struct TextWidths
{
    /// Widest text of the fields of a column (without its symbol) and of its heading
    helpers::EnumArray<float, Column> fields{};
    helpers::EnumArray<float, Column> headers{};
    /// Each column of the settings: the widest text left of a choice, the widest content of a choice (its text and
    /// the button of its list), the widest text left of a switch
    std::array<float, 2> settingLabels{};
    std::array<float, 2> settingTexts{};
    std::array<float, 2> switchLabels{};
};

/// The places of the parts of the page in units of the desktop, on a canvas of the height of the visible part
class Geometry
{
public:
    /// lineHeight: height of the text of the controls; the rows grow if it does not fit
    Geometry(const uiPainter::RectF& visible, float lineHeight, const Shape& shape, const TextWidths& texts = {});

    const uiSettingsPage::Geometry& getPage() const { return page_; }
    float getScale() const { return page_.getScale(); }

    bool isShown(Column column) const;
    float getTableLeft() const;
    float getTableRight() const;
    float getColumnLeft(Column column) const;
    float getColumnRight(Column column) const;
    /// Height of the heading of a section
    float getHeadingHeight() const;
    float getPlayersTop() const;
    float getHeaderMiddle() const;
    float getHeaderBottom() const;
    float getHeaderSize() const;
    float getRowTop(unsigned row) const;
    float getRowHeight() const;
    /// The control of a row in a column
    uiPainter::RectF getCell(unsigned row, Column column) const;
    /// Side of the cell of the symbol of the nation, at least about a line of text
    float getNationSymbolSize() const;
    /// Middle of the symbol of the nation at the left of its field, the name stays centred right of it
    float getNationSymbolMiddle() const;
    /// Side of the cell of the symbol that marks the start of a player on the map
    float getStartSymbolSize() const;

    float getSettingsTop() const;
    float getSettingsLeft(unsigned column) const;
    float getSettingsRight(unsigned column) const;
    float getSettingRowTop(unsigned index) const;
    float getSettingRowHeight() const;
    /// The control of a row of the settings right of texts of this width
    uiPainter::RectF getSettingControl(unsigned column, unsigned index, float labelWidth) const;
    uiPainter::RectF getSettingSwitch(unsigned column, unsigned index) const;
    float getSettingControlHeight() const;
    /// Right edge of the word of the state left of a switch
    float getStateWordRight(unsigned column) const;
    /// Bottom of the settings, the lowest part of the left side
    float getLeftBottom() const;

    float getRightLeft() const;
    float getRightRight() const;
    uiPainter::RectF getMap() const;
    float getMapNameTop() const;
    float getMapNameSize() const;
    uiPainter::RectF getChatTab(unsigned index) const;
    uiPainter::RectF getChat() const;
    uiPainter::RectF getChatEdit() const;
    /// The buttons below the right side: 0 back, 1 start
    uiPainter::RectF getButton(unsigned index) const;

    /// Lowest part of the page
    float getBottom() const;
    /// Top of the footer: the page must end above it
    float getFooterTop() const;

private:
    float getFieldHeight() const;
    float getMapNameBottom() const;
    /// Width the column needs for its texts, in pixels of the canvas
    float getNeededWidth(Column column, const TextWidths& texts) const;
    float getSettingNeed(unsigned column, const TextWidths& texts) const;
    /// Width a choice of the settings needs for its texts, in units of the desktop
    float getChoiceNeed(unsigned column, const TextWidths& texts) const;

    uiPainter::RectF visible_;
    float lineHeight_;
    Shape shape_;
    uiSettingsPage::Geometry page_;
    /// Width of the table, the left column of the settings and the gap between them, in pixels of the canvas
    float tableWidth_;
    float settingsLeftWidth_;
    float settingsGap_;
    std::array<float, 2> choiceNeeds_;
    helpers::EnumArray<float, Column> columnLeft_;
    helpers::EnumArray<float, Column> columnWidth_;
};

/// A row of the settings of the game: its text and its control (a choice, a check box shown as a switch or a button)
struct Setting
{
    ctrlText* label;
    Window* control;
};

/// The controls of the lobby the page places
struct Controls
{
    ctrlText* title;
    std::string mapTitle;
    /// Texts of RttR above the columns, nullptr where there is none
    helpers::EnumArray<ctrlText*, Column> headers;
    /// The rows are groups of the desktop with consecutive IDs, the controls of a column have the same ID in each
    unsigned firstRowGroupId;
    helpers::EnumArray<unsigned, Column> cellIds;
    /// The swap buttons are controls of the desktop with consecutive IDs, one for each row
    unsigned firstSwapId;
    /// The row is the one of the local player, who cannot swap with himself
    std::function<bool(unsigned row)> isOwnRow;
    /// Symbol of the nation of the player of the row, shown before its name and at his start on the map
    std::function<uiMenuTree::Symbol(unsigned row)> getNationSymbol;
    /// Colour of the player of the row, nothing for an open or closed place
    std::function<std::optional<unsigned>(unsigned row)> getPlayerColor;
    /// Names of all nations: the column of the nation is wide enough for each
    std::vector<std::string> nationNames;
    /// Names the rows get (the computer players): the column of the name grows for them where the screen allows
    std::vector<std::string> nameSamples;
    std::array<std::vector<Setting>, 2> settings;
    Window* map;
    ctrlText* mapName;
    Window* chatTabs;
    std::vector<Window*> chats;
    Window* chatEdit;
    Window* returnButton;
    Window* startButton;
};

/// IDs the page takes after its own, for the switches of the check boxes of the settings
constexpr unsigned NUM_SWITCH_IDS = 3;

/// Places the controls of the lobby and draws the title, the headings, the symbols and the footer. A control of the
/// desktop with an ID after all others (the rows and the swap buttons), so that it is drawn above them.
class Page : public Window
{
public:
    Page(Window* parent, unsigned id, Controls controls, const Shape& shape);

    /// Puts the controls into the compact layout while it is shown, else back where they were made. Before each
    /// frame.
    void place();
    /// Puts every control back where it was made, before the desktop scales them to a new size
    void restore();
    /// The lobby makes the row anew: its controls are placed again with the next frame
    void forgetRow(unsigned row);
    /// Adds the roots at the bottom of the desktop with this background, as a control with the lowest id
    void addDecoration(unsigned id, const glArchivItem_Bitmap& background);

    bool isPlaced() const { return isPlaced_; }
    Geometry getGeometry() const;

protected:
    void drawImpl() override;

private:
    void placeFixed(const Geometry& geometry);
    void placeRow(const Geometry& geometry, unsigned row);
    void drawTable(const Geometry& geometry, const DrawPoint& origin) const;
    void drawSettings(const Geometry& geometry, const DrawPoint& origin) const;
    void drawRight(const Geometry& geometry, const DrawPoint& origin) const;
    void drawFooter(const DrawPoint& origin) const;
    Window* getRowControl(unsigned row, Column column) const;
    TextWidths measureTexts(const uiPainter::RectF& visible) const;
    /// Text of the heading of the column, empty if it has none
    std::string getHeader(Column column) const;
    void drawNationSymbol(const Geometry& geometry, unsigned row, const DrawPoint& origin) const;
    void drawStarts(const Geometry& geometry) const;

    Controls controls_;
    Shape shape_;
    uiSettingsPage::Placements placements_;
    std::vector<uiSettingsPage::Placements> rowPlacements_;
    std::vector<bool> isRowPlaced_;
    std::vector<uiSettingsPage::CheckSwitch*> switches_;
    bool isPlaced_ = false;
    Extent placedSize_;
    /// Measured when the page is placed
    TextWidths texts_;
};

} // namespace graphicsMod::uiLobbyPage
