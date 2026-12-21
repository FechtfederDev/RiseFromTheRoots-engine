// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UiLobbyPage.h"
#include "Loader.h"
#include "RTTR_Assert.h"
#include "UiFont.h"
#include "UiFooter.h"
#include "UiMenuTree.h"
#include "UiMenuTreeControls.h"
#include "UiTheme.h"
#include "UiTokens.h"
#include "controls/ctrlBaseText.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlCheck.h"
#include "controls/ctrlComboBox.h"
#include "controls/ctrlMinimap.h"
#include "controls/ctrlPreviewMinimap.h"
#include "controls/ctrlText.h"
#include "graphicsMod/core/MathHelpers.h"
#include "helpers/EnumRange.h"
#include "ogl/FontStyle.h"
#include "ogl/glFont.h"
#include "gameTypes/TextureColor.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <mygettext/mygettext.h>

namespace graphicsMod::uiLobbyPage {

namespace {
    namespace tok = uiTokens;
    using uiPainter::RectF;
    using namespace uiSettingsPage::design;

    /// The design on its canvas of 3840 x 2160 pixels: a content of 3200 pixels in the middle of the visible width,
    /// the table of the players and the settings at the left, the map, the chat and the buttons at the right
    constexpr float CONTENT_WIDTH = 3200.f;
    constexpr float TABLE_WIDTH = 1900.f;
    constexpr float COLUMN_GAP = 120.f;
    /// The table grows for its texts on small screens, the map, the chat and the buttons keep at least this width
    constexpr float MIN_RIGHT_WIDTH = 950.f;
    /// The name keeps at least this many lines of text when other columns grow
    constexpr float MIN_NAME_LINES = 6.f;
    constexpr float SECTION_TOP = 380.f;
    constexpr float HEADER_HEIGHT = 72.f;
    constexpr float HEADER_SIZE = 28.f;
    constexpr float HEADER_LINES = 1.3f;
    /// Heading of a section: as in the settings, at least this many lines of the text of the controls
    constexpr float HEADING_LINES = 1.6f;
    constexpr float HEADER_TEXT_LINES = 0.85f;
    constexpr float MIN_HEADER_PART = 0.6f;
    /// The control of a row of the settings takes the room the longest text leaves, at most this part of the column
    constexpr float MAX_CONTROL_PART = 0.62f;
    constexpr float ROW_HEIGHT = 100.f;
    constexpr float FIELD_HEIGHT = 64.f;
    constexpr float ROW_PAD = 16.f;
    constexpr float CELL_INSET = 10.f;
    constexpr float PORTRAIT_INSET = 6.f;
    /// Portrait field of the design: 94 x 88 pixels
    constexpr float PORTRAIT_ASPECT = 94.f / 88.f;
    /// Symbol of the nation: the cell of the picture of the symbols on the canvas, at least this many lines of text
    constexpr float SYMBOL_CELL = 64.f;
    constexpr float NATION_SYMBOL_LINES = 1.6f;
    /// Start of a player on the map: the symbol of his nation in his colour with an edge, an open place as a ring
    constexpr float START_SYMBOL_CELL = 56.f;
    constexpr float START_SYMBOL_LINES = 1.4f;
    constexpr unsigned START_EDGE_STEPS = 8;
    constexpr float START_EDGE_PART = 1.f / 16.f;
    constexpr float START_EDGE_ALPHA = 0.85f;
    constexpr float OPEN_START_PART = 0.18f;
    constexpr float OPEN_START_ALPHA = 0.8f;
    /// Widths of the columns: as in the design for the single player game, narrower with more columns; the name gets
    /// the rest of the table
    constexpr helpers::EnumArray<float, Column> WIDE_COLUMNS = {100.f, 0.f, 360.f, 190.f, 220.f, 230.f, 0.f, 0.f, 0.f};
    constexpr helpers::EnumArray<float, Column> NARROW_COLUMNS = {100.f, 0.f,   300.f, 150.f, 180.f,
                                                                  170.f, 130.f, 150.f, 380.f};
    /// Settings: two columns below the table, a choice right-aligned, a switch with the word of its state
    constexpr float SETTINGS_GAP = 60.f;
    constexpr float SETTINGS_COLUMN_GAP = 100.f;
    /// The gap gets smaller down to this when the texts of both columns need the room
    constexpr float MIN_SETTINGS_COLUMN_GAP = 50.f;
    constexpr float SETTING_ROW_HEIGHT = 76.f;
    constexpr float SETTING_CONTROL_HEIGHT = 60.f;
    constexpr float SETTING_ROW_PAD = 16.f;
    /// Room of a choice besides its text and the button of its list: the margins of the text
    constexpr float CHOICE_PAD = 20.f;
    constexpr unsigned SETTING_ROWS = 4;
    /// Map in its frame with its name below it; smaller when the chat is below it
    constexpr float MAP_TOP_GAP = 10.f;
    constexpr float MAP_ASPECT = 388.f / 448.f;
    constexpr float MAP_HEIGHT_WITH_CHAT = 520.f;
    constexpr float MAP_NAME_GAP = 24.f;
    constexpr float MAP_NAME_SIZE = 60.f;
    constexpr float MAP_NAME_LINES = 1.3f;
    constexpr float CHAT_GAP = 40.f;
    constexpr float CHAT_TAB_GAP = 20.f;
    constexpr float CHAT_EDIT_GAP = 12.f;
    /// Buttons below the right side at a fixed place, as in the other pages
    constexpr float BUTTON_TOP = 1700.f;
    constexpr float BUTTON_GAP = 30.f;
    constexpr float CHEVRON_SIZE = 22.f;
    constexpr float CHEVRON_RIGHT = 30.f;
    constexpr float MIN_CHEVRON_SIZE = 6.f;

    constexpr tok::Rgba BRONZE(0xc4, 0xa0, 0x6a, 0xff);
    constexpr tok::Rgba BRONZE_LIGHT(0xd8, 0xb7, 0x80, 0xff);
    constexpr float HEADER_LINE_ALPHA = 0.55f;
    constexpr float ROW_LINE_ALPHA = 0.1f;
    constexpr float MAP_FRAME_ALPHA = 0.8f;
    /// Swap button of the design: a dark field with a bronze edge
    constexpr float SWAP_EDGE_ALPHA = 0.75f;
    constexpr float SWAP_EDGE_WIDTH = 1.5f;

    float getLineHeight()
    {
        const glFont* font = NormalFont;
        return font ? static_cast<float>(font->getHeight()) : 0.f;
    }

    RectF offsetBy(const RectF& rect, const DrawPoint& origin)
    {
        return RectF(rect.left + static_cast<float>(origin.x), rect.top + static_cast<float>(origin.y),
                     rect.right + static_cast<float>(origin.x), rect.bottom + static_cast<float>(origin.y));
    }

    DrawPoint toPoint(const float x, const float y)
    {
        return DrawPoint(static_cast<int>(std::round(x)), static_cast<int>(std::round(y)));
    }

    std::string toUpper(const std::string& text) { return uiFont::encode(uiFont::toUpper(uiFont::decode(text))); }

    /// Width of the text as the font of a control draws it
    float getTextWidth(const glFont& font, const std::string& text)
    {
        return static_cast<float>(uiTheme::getTextWidth(font, text).value_or(font.getWidth(text)));
    }

    /// A small angle pointing down: the field opens a choice
    void drawChevron(const RectF& field, const float scale, const float alpha)
    {
        const float size = std::max(MIN_CHEVRON_SIZE, CHEVRON_SIZE * scale);
        const float x = field.right - std::max(MIN_CHEVRON_SIZE, CHEVRON_RIGHT * scale);
        const float y = (field.top + field.bottom) / 2.f;
        const tok::Rgba color = tok::withAlpha(BRONZE_LIGHT, alpha);
        uiPainter::line(x - size / 2.f, y - size / 4.f, x, y + size / 4.f, 1.5f * tok::LINE_WIDTH, color);
        uiPainter::line(x, y + size / 4.f, x + size / 2.f, y - size / 4.f, 1.5f * tok::LINE_WIDTH, color);
    }
} // namespace

bool isShown()
{
    return uiSettingsPage::isShown();
}

Geometry::Geometry(const RectF& visible, const float lineHeight, const Shape& shape, const TextWidths& texts)
    : visible_(visible), lineHeight_(lineHeight), shape_(shape), page_(visible, lineHeight)
{
    const bool isNarrow = shape.hasReadyAndPing || shape.hasPastPlayer;
    const auto& widths = isNarrow ? NARROW_COLUMNS : WIDE_COLUMNS;
    // The columns beside the name get the width of the design or what their texts need
    float designed = 0.f;
    float grown = 0.f;
    for(const auto column : helpers::enumRange<Column>())
    {
        columnWidth_[column] = 0.f;
        if(column == Column::Name || !isShown(column))
            continue;
        columnWidth_[column] = std::max(widths[column], getNeededWidth(column, texts));
        designed += widths[column];
        grown += columnWidth_[column] - widths[column];
    }
    const float minName = MIN_NAME_LINES * lineHeight / getScale();
    const float nameNeed = std::max(minName, getNeededWidth(Column::Name, texts));
    const float settingsNeed = getSettingNeed(0, texts) + MIN_SETTINGS_COLUMN_GAP + getSettingNeed(1, texts);
    tableWidth_ = std::min(std::max({TABLE_WIDTH, designed + grown + nameNeed, settingsNeed}),
                           CONTENT_WIDTH - COLUMN_GAP - MIN_RIGHT_WIDTH);
    // Without room for the name the grown columns give back a part of what they grew
    if(const float missing = minName - (tableWidth_ - designed - grown); missing > 0.f && grown > 0.f)
    {
        const float kept = std::max(0.f, 1.f - missing / grown);
        for(const auto column : helpers::enumRange<Column>())
        {
            if(column != Column::Name && isShown(column))
                columnWidth_[column] = widths[column] + kept * (columnWidth_[column] - widths[column]);
        }
    }
    float rest = tableWidth_;
    for(const auto column : helpers::enumRange<Column>())
        rest -= columnWidth_[column];
    columnWidth_[Column::Name] = rest;
    RTTR_Assert(rest > 0.f);
    // The settings: two halves, or what the texts of each column need
    const float needLeft = getSettingNeed(0, texts);
    const float needRight = getSettingNeed(1, texts);
    settingsGap_ = std::clamp(tableWidth_ - needLeft - needRight, MIN_SETTINGS_COLUMN_GAP, SETTINGS_COLUMN_GAP);
    const float settingsWidth = tableWidth_ - settingsGap_;
    choiceNeeds_ = {getChoiceNeed(0, texts), getChoiceNeed(1, texts)};
    settingsLeftWidth_ = needLeft + needRight <= settingsWidth ?
                           std::clamp(settingsWidth / 2.f, needLeft, settingsWidth - needRight) :
                           settingsWidth * needLeft / (needLeft + needRight);
    float left = CANVAS_MIDDLE - CONTENT_WIDTH / 2.f;
    for(const auto column : helpers::enumRange<Column>())
    {
        columnLeft_[column] = left;
        left += columnWidth_[column];
    }
}

float Geometry::getNeededWidth(const Column column, const TextWidths& texts) const
{
    const float header = texts.headers[column] / getScale() + 2.f * CELL_INSET;
    // A centred text keeps clear of the symbol of the nation at the left and of the angle of the choice at the right
    float field = 0.f;
    if(column == Column::Nation)
        field = (texts.fields[column] + 2.f * getNationSymbolSize()) / getScale() + 4.f * CELL_INSET;
    else if(column == Column::Name && texts.fields[column] > 0.f)
        field = texts.fields[column] / getScale() + 2.f * (CHEVRON_RIGHT + CHEVRON_SIZE) + 2.f * CELL_INSET;
    return std::max(header, field);
}

float Geometry::getSettingNeed(const unsigned column, const TextWidths& texts) const
{
    const float switchWidth = std::max(SWITCH_HEIGHT * getScale(), lineHeight_) * SWITCH_WIDTH / SWITCH_HEIGHT;
    const float choiceRow = texts.settingLabels[column] + getChoiceNeed(column, texts);
    const float switchRow = texts.switchLabels[column] > 0.f ? texts.switchLabels[column] + switchWidth : 0.f;
    return std::max(choiceRow, switchRow) / getScale() + LABEL_GAP;
}

float Geometry::getChoiceNeed(const unsigned column, const TextWidths& texts) const
{
    return texts.settingTexts[column] > 0.f ? texts.settingTexts[column] + CHOICE_PAD * getScale() : 0.f;
}

float Geometry::getSettingControlHeight() const
{
    return std::max(SETTING_CONTROL_HEIGHT * getScale(), CONTROL_LINES * lineHeight_);
}

bool Geometry::isShown(const Column column) const
{
    switch(column)
    {
        case Column::Swap: return shape_.hasSwap;
        case Column::Ready:
        case Column::Ping: return shape_.hasReadyAndPing;
        case Column::PastPlayer: return shape_.hasPastPlayer;
        case Column::Name:
        case Column::Nation:
        case Column::Portrait:
        case Column::Color:
        case Column::Team: return true;
    }
    return false;
}

float Geometry::getTableLeft() const
{
    return page_.toX(CANVAS_MIDDLE - CONTENT_WIDTH / 2.f);
}

float Geometry::getTableRight() const
{
    return page_.toX(CANVAS_MIDDLE - CONTENT_WIDTH / 2.f + tableWidth_);
}

float Geometry::getColumnLeft(const Column column) const
{
    return page_.toX(columnLeft_[column]);
}

float Geometry::getColumnRight(const Column column) const
{
    return page_.toX(columnLeft_[column] + columnWidth_[column]);
}

float Geometry::getPlayersTop() const
{
    return page_.toY(SECTION_TOP);
}

float Geometry::getHeadingHeight() const
{
    return std::max(HEADING_HEIGHT * getScale(), HEADING_LINES * lineHeight_);
}

float Geometry::getHeaderSize() const
{
    return std::max(HEADER_SIZE * getScale(), HEADER_TEXT_LINES * lineHeight_);
}

float Geometry::getHeaderBottom() const
{
    return getPlayersTop() + getHeadingHeight() + std::max(HEADER_HEIGHT * getScale(), HEADER_LINES * lineHeight_);
}

float Geometry::getHeaderMiddle() const
{
    return (getPlayersTop() + getHeadingHeight() + getHeaderBottom()) / 2.f;
}

float Geometry::getFieldHeight() const
{
    return std::max(FIELD_HEIGHT * getScale(), CONTROL_LINES * lineHeight_);
}

float Geometry::getRowHeight() const
{
    return std::max(ROW_HEIGHT * getScale(), getFieldHeight() + ROW_PAD * getScale());
}

float Geometry::getRowTop(const unsigned row) const
{
    return getHeaderBottom() + static_cast<float>(row) * getRowHeight();
}

RectF Geometry::getCell(const unsigned row, const Column column) const
{
    const float top = getRowTop(row);
    const float middle = top + getRowHeight() / 2.f;
    const float left = getColumnLeft(column);
    const float right = getColumnRight(column);
    const float field = getFieldHeight();
    const float inset = CELL_INSET * getScale();
    switch(column)
    {
        case Column::Swap:
        case Column::Ready:
        {
            const float centre = column == Column::Swap ? left + inset + field / 2.f : (left + right) / 2.f;
            return RectF(centre - field / 2.f, middle - field / 2.f, centre + field / 2.f, middle + field / 2.f);
        }
        case Column::Portrait:
        {
            const float height = getRowHeight() - 2.f * PORTRAIT_INSET * getScale();
            const float width = std::min(height * PORTRAIT_ASPECT, right - left - 2.f * inset);
            const float centre = (left + right) / 2.f;
            return RectF(centre - width / 2.f, middle - height / 2.f, centre + width / 2.f, middle + height / 2.f);
        }
        case Column::Name:
        case Column::Nation:
        case Column::Color:
        case Column::Team:
        case Column::Ping:
        case Column::PastPlayer: break;
    }
    return RectF(left + inset, middle - field / 2.f, right - inset, middle + field / 2.f);
}

float Geometry::getNationSymbolSize() const
{
    return std::max(SYMBOL_CELL * getScale(), NATION_SYMBOL_LINES * lineHeight_);
}

float Geometry::getNationSymbolMiddle() const
{
    return getColumnLeft(Column::Nation) + CELL_INSET * getScale() + getNationSymbolSize() / 2.f;
}

float Geometry::getStartSymbolSize() const
{
    return std::max(START_SYMBOL_CELL * getScale(), START_SYMBOL_LINES * lineHeight_);
}

float Geometry::getSettingsTop() const
{
    return getRowTop(shape_.numRows) + SETTINGS_GAP * getScale();
}

float Geometry::getSettingsLeft(const unsigned column) const
{
    const float left = CANVAS_MIDDLE - CONTENT_WIDTH / 2.f;
    return page_.toX(column == 0u ? left : left + settingsLeftWidth_ + settingsGap_);
}

float Geometry::getSettingsRight(const unsigned column) const
{
    const float left = CANVAS_MIDDLE - CONTENT_WIDTH / 2.f;
    return page_.toX(column == 0u ? left + settingsLeftWidth_ : left + tableWidth_);
}

float Geometry::getSettingRowHeight() const
{
    const float control = getSettingControlHeight();
    return std::max(SETTING_ROW_HEIGHT * getScale(), control + SETTING_ROW_PAD * getScale());
}

float Geometry::getSettingRowTop(const unsigned index) const
{
    return getSettingsTop() + getHeadingHeight() + static_cast<float>(index) * getSettingRowHeight();
}

RectF Geometry::getSettingControl(const unsigned column, const unsigned index, const float labelWidth) const
{
    const float control = getSettingControlHeight();
    const float middle = getSettingRowTop(index) + getSettingRowHeight() / 2.f;
    const float right = getSettingsRight(column);
    const float columnWidth = right - getSettingsLeft(column);
    // A choice whose texts need it may be wider than the usual part of the column
    const float maxWidth = std::max(MAX_CONTROL_PART * columnWidth, choiceNeeds_[column]);
    const float width = std::clamp(columnWidth - labelWidth - LABEL_GAP * getScale(), MIN_CONTROL_PART * columnWidth,
                                   std::max(maxWidth, MIN_CONTROL_PART * columnWidth));
    return RectF(right - width, middle - control / 2.f, right, middle + control / 2.f);
}

RectF Geometry::getSettingSwitch(const unsigned column, const unsigned index) const
{
    const float height = std::max(SWITCH_HEIGHT * getScale(), lineHeight_);
    const float width = height * SWITCH_WIDTH / SWITCH_HEIGHT;
    const float middle = getSettingRowTop(index) + getSettingRowHeight() / 2.f;
    const float right = getSettingsRight(column);
    return RectF(right - width, middle - height / 2.f, right, middle + height / 2.f);
}

float Geometry::getStateWordRight(const unsigned column) const
{
    return getSettingSwitch(column, 0).left - STATE_WORD_GAP * getScale();
}

float Geometry::getLeftBottom() const
{
    return getSettingRowTop(SETTING_ROWS);
}

float Geometry::getRightLeft() const
{
    return getTableRight() + COLUMN_GAP * getScale();
}

float Geometry::getRightRight() const
{
    return page_.toX(CANVAS_MIDDLE + CONTENT_WIDTH / 2.f);
}

RectF Geometry::getButton(const unsigned index) const
{
    const float top = page_.toY(BUTTON_TOP);
    const float height = std::max(BUTTON_HEIGHT * getScale(), CONTROL_LINES * lineHeight_);
    const float gap = BUTTON_GAP * getScale();
    const float width = (getRightRight() - getRightLeft() - gap) / 2.f;
    const float left = getRightLeft() + static_cast<float>(index) * (width + gap);
    return RectF(left, top, left + width, top + height);
}

RectF Geometry::getMap() const
{
    if(!shape_.hasMap)
        return RectF(getRightLeft(), getPlayersTop(), getRightRight(), getPlayersTop());
    const float top = getPlayersTop() + getHeadingHeight() + MAP_TOP_GAP * getScale();
    const float width = getRightRight() - getRightLeft();
    // Without the chat the map takes the room down to its name above the buttons
    const float room = getButton(0).top - CHAT_GAP * getScale() - top - getMapNameSize() - MAP_NAME_GAP * getScale();
    const float height = std::min(width * MAP_ASPECT, shape_.hasChat ? MAP_HEIGHT_WITH_CHAT * getScale() : room);
    return RectF(getRightLeft(), top, getRightRight(), top + height);
}

float Geometry::getMapNameSize() const
{
    return std::max(MAP_NAME_SIZE * getScale(), MAP_NAME_LINES * lineHeight_);
}

float Geometry::getMapNameTop() const
{
    return getMap().bottom + MAP_NAME_GAP * getScale();
}

float Geometry::getMapNameBottom() const
{
    return shape_.hasMap ? getMapNameTop() + getMapNameSize() : getPlayersTop();
}

RectF Geometry::getChatTab(const unsigned index) const
{
    const float top = getMapNameBottom() + CHAT_GAP * getScale();
    const float gap = CHAT_TAB_GAP * getScale();
    const float width = (getRightRight() - getRightLeft() - gap) / 2.f;
    const float left = getRightLeft() + static_cast<float>(index) * (width + gap);
    return RectF(left, top, left + width, top + getFieldHeight());
}

RectF Geometry::getChatEdit() const
{
    const float bottom = getButton(0).top - CHAT_GAP * getScale();
    return RectF(getRightLeft(), bottom - getFieldHeight(), getRightRight(), bottom);
}

RectF Geometry::getChat() const
{
    const float top = shape_.hasChatTabs ? getChatTab(0).bottom + CHAT_TAB_GAP * getScale() :
                                           getMapNameBottom() + CHAT_GAP * getScale();
    return RectF(getRightLeft(), top, getRightRight(), getChatEdit().top - CHAT_EDIT_GAP * getScale());
}

float Geometry::getBottom() const
{
    return std::max(getLeftBottom(), getButton(0).bottom);
}

float Geometry::getFooterTop() const
{
    const Extent size(static_cast<unsigned>(visible_.getWidth()), static_cast<unsigned>(visible_.getHeight()));
    const auto lineHeight = static_cast<int>(lineHeight_);
    const uiFooter::TreeFooterPlacement footer = uiFooter::getTreeFooterPlacement(size, lineHeight);
    return visible_.top + static_cast<float>(footer.bottom[0] - lineHeight);
}

Page::Page(Window* parent, const unsigned id, Controls controls, const Shape& shape)
    : Window(parent, id, DrawPoint(0, 0)), controls_(std::move(controls)), shape_(shape), placements_(*parent),
      isRowPlaced_(shape.numRows, false)
{
    RTTR_Assert(controls_.title);
    rowPlacements_.reserve(shape.numRows);
    for(unsigned row = 0; row < shape.numRows; ++row)
        rowPlacements_.emplace_back(*parent);
    unsigned switchId = id + 1u;
    for(const auto& column : controls_.settings)
    {
        for(const Setting& setting : column)
        {
            auto* check = dynamic_cast<ctrlCheck*>(setting.control);
            if(!check)
                continue;
            RTTR_Assert(switchId <= id + NUM_SWITCH_IDS);
            auto* sw = parent->addCtrl(std::make_unique<uiSettingsPage::CheckSwitch>(parent, switchId++, *check));
            sw->setVisible(false);
            switches_.push_back(sw);
        }
    }
}

Geometry Page::getGeometry() const
{
    return Geometry(uiMenuTree::getVisible(getParent()->getSize()), getLineHeight(), shape_, texts_);
}

TextWidths Page::measureTexts(const RectF& visible) const
{
    TextWidths texts;
    const glFont* font = NormalFont;
    if(!font)
        return texts;
    const Geometry plain(visible, getLineHeight(), shape_);
    const float headerSize = plain.getHeaderSize();
    for(const auto column : helpers::enumRange<Column>())
    {
        const std::string text = getHeader(column);
        if(text.empty())
            continue;
        const std::string upper = toUpper(text);
        const std::optional<float> width = uiTheme::getLabelWidth(uiFont::Face::Text, headerSize, upper);
        texts.headers[column] = width ? *width : getTextWidth(*font, text);
    }
    for(const std::string& name : controls_.nationNames)
        texts.fields[Column::Nation] = std::max(texts.fields[Column::Nation], getTextWidth(*font, name));
    for(const std::string& name : controls_.nameSamples)
        texts.fields[Column::Name] = std::max(texts.fields[Column::Name], getTextWidth(*font, name));
    for(unsigned column = 0; column < controls_.settings.size(); ++column)
    {
        for(const Setting& setting : controls_.settings[column])
        {
            float& label = texts.settingLabels[column];
            float& choice = texts.settingTexts[column];
            if(const auto* check = dynamic_cast<const ctrlCheck*>(setting.control))
            {
                texts.switchLabels[column] = std::max(
                  texts.switchLabels[column], getTextWidth(*font, uiSettingsPage::withoutColon(check->getText())));
                continue;
            }
            if(setting.label)
                label = std::max(label, getTextWidth(*font, uiSettingsPage::withoutColon(setting.label->getText())));
            if(const auto* combo = dynamic_cast<const ctrlComboBox*>(setting.control))
            {
                // The button of the list is as wide as the choice is high
                for(unsigned item = 0; item < combo->getNumItems(); ++item)
                {
                    choice =
                      std::max(choice, getTextWidth(*font, combo->getText(item)) + plain.getSettingControlHeight());
                }
            } else if(const auto* text = dynamic_cast<const ctrlBaseText*>(setting.control))
                choice = std::max(choice, getTextWidth(*font, text->getText()));
        }
    }
    return texts;
}

std::string Page::getHeader(const Column column) const
{
    if(column == Column::Portrait)
        return _("Portrait");
    const ctrlText* header = controls_.headers[column];
    return header ? uiSettingsPage::withoutColon(header->getText()) : std::string();
}

void Page::addDecoration(const unsigned id, const glArchivItem_Bitmap& background)
{
    Window& desktop = *getParent();
    desktop.addCtrl(std::make_unique<uiSettingsPage::Decoration>(
      &desktop, id,
      [this]() {
          return isPlaced_ ?
                   std::optional<float>(getGeometry().getBottom() + static_cast<float>(getParent()->getDrawPos().y)) :
                   std::nullopt;
      },
      background));
}

Window* Page::getRowControl(const unsigned row, const Column column) const
{
    const auto* group = getParent()->getCtrl<Window>(controls_.firstRowGroupId + row);
    return group ? const_cast<Window*>(group->getCtrl<Window>(controls_.cellIds[column])) : nullptr;
}

void Page::place()
{
    if(!isShown())
    {
        restore();
        return;
    }
    const Extent size = getParent()->getSize();
    if(isPlaced_ && size != placedSize_)
        restore();
    if(!isPlaced_)
        texts_ = measureTexts(uiMenuTree::getVisible(size));
    const Geometry geometry = getGeometry();
    if(!isPlaced_)
    {
        placeFixed(geometry);
        placedSize_ = size;
        isPlaced_ = true;
    }
    for(unsigned row = 0; row < shape_.numRows; ++row)
    {
        if(!isRowPlaced_[row])
            placeRow(geometry, row);
    }
}

void Page::restore()
{
    if(!isPlaced_)
        return;
    for(unsigned row = 0; row < shape_.numRows; ++row)
    {
        rowPlacements_[row].restore();
        isRowPlaced_[row] = false;
    }
    placements_.restore();
    if(auto* preview = dynamic_cast<ctrlPreviewMinimap*>(controls_.map))
        preview->setStartPositionsShown(true);
    for(uiSettingsPage::CheckSwitch* sw : switches_)
        sw->setVisible(false);
    isPlaced_ = false;
}

void Page::forgetRow(const unsigned row)
{
    RTTR_Assert(row < shape_.numRows);
    if(const auto* group = getParent()->getCtrl<Window>(controls_.firstRowGroupId + row))
        rowPlacements_[row].forget(*group);
    isRowPlaced_[row] = false;
}

void Page::placeFixed(const Geometry& geometry)
{
    placements_.save(*controls_.title);
    controls_.title->setVisible(false);
    for(ctrlText* header : controls_.headers)
    {
        if(!header)
            continue;
        placements_.save(*header);
        header->setVisible(false);
    }
    const bool hasSwapSymbol =
      uiMenuTree::hasSymbol(uiMenuTree::Symbol::Swap, uiMenuTree::getVisible(getParent()->getSize()));
    for(unsigned row = 0; row < shape_.numRows; ++row)
    {
        auto* swap = getParent()->getCtrl<Window>(controls_.firstSwapId + row);
        if(!swap)
            continue;
        placements_.setPlace(*swap, geometry.getCell(row, Column::Swap));
        if(auto* text = dynamic_cast<ctrlBaseText*>(swap); text && hasSwapSymbol)
            placements_.setText(*swap, *text, "");
        // A dark field instead of the red one of RttR, its edge drawn with the table
        if(auto* button = dynamic_cast<ctrlButton*>(swap))
            placements_.setTexture(*button, TextureColor::Grey);
    }
    unsigned switchIndex = 0;
    for(unsigned column = 0; column < controls_.settings.size(); ++column)
    {
        // The controls of a column have the same width: the room the longest text leaves
        float labelWidth = 0.f;
        for(const Setting& setting : controls_.settings[column])
        {
            if(setting.label && setting.label->getFont())
            {
                labelWidth = std::max(labelWidth, static_cast<float>(setting.label->getFont()->getWidth(
                                                    uiSettingsPage::withoutColon(setting.label->getText()))));
            }
        }
        for(unsigned index = 0; index < controls_.settings[column].size(); ++index)
        {
            const Setting& setting = controls_.settings[column][index];
            const float middle = geometry.getSettingRowTop(index) + geometry.getSettingRowHeight() / 2.f;
            if(setting.label)
                placements_.setLabelPlace(*setting.label, geometry.getSettingsLeft(column), middle);
            if(dynamic_cast<ctrlCheck*>(setting.control))
            {
                // The check box stays hidden at the place of its switch, which passes clicks on to it
                const RectF rect = geometry.getSettingSwitch(column, index);
                placements_.setPlace(*setting.control, rect);
                setting.control->setVisible(false);
                placements_.setPlace(*switches_[switchIndex], rect);
                switches_[switchIndex++]->setVisible(true);
            } else
                placements_.setPlace(*setting.control, geometry.getSettingControl(column, index, labelWidth));
        }
    }
    if(controls_.map)
        placements_.setPlace(*controls_.map, geometry.getMap());
    if(auto* preview = dynamic_cast<ctrlPreviewMinimap*>(controls_.map))
        preview->setStartPositionsShown(false);
    if(controls_.mapName)
    {
        placements_.save(*controls_.mapName);
        controls_.mapName->setVisible(false);
    }
    if(controls_.chatTabs)
    {
        const std::vector<Window*> tabs = controls_.chatTabs->getCtrls<Window>();
        for(unsigned i = 0; i < tabs.size(); ++i)
            placements_.setPlace(*tabs[i], geometry.getChatTab(i));
    }
    for(Window* chat : controls_.chats)
        placements_.setPlace(*chat, geometry.getChat());
    if(controls_.chatEdit)
        placements_.setPlace(*controls_.chatEdit, geometry.getChatEdit());
    placements_.setPlace(*controls_.returnButton, geometry.getButton(0));
    placements_.setPlace(*controls_.startButton, geometry.getButton(1));
}

void Page::placeRow(const Geometry& geometry, const unsigned row)
{
    for(const auto column : helpers::enumRange<Column>())
    {
        if(column == Column::Swap || !geometry.isShown(column))
            continue;
        if(Window* control = getRowControl(row, column))
            rowPlacements_[row].setPlace(*control, geometry.getCell(row, column));
    }
    // The own row has no swap button, as in the design
    if(auto* swap = getParent()->getCtrl<Window>(controls_.firstSwapId + row); swap && controls_.isOwnRow)
        swap->setVisible(!controls_.isOwnRow(row));
    isRowPlaced_[row] = true;
}

void Page::drawImpl()
{
    if(!isPlaced_ || !NormalFont)
        return;
    const Geometry geometry = getGeometry();
    const uiSettingsPage::Geometry& page = geometry.getPage();
    const DrawPoint origin = getParent()->getDrawPos();
    const float alpha = uiTheme::getEntranceAlpha();
    const float scale = uiPainter::getScale();

    uiTheme::drawLabel(uiFont::Face::Title, page.getTitleSize(),
                       toPoint(page.getTitleMiddleX(), page.getTitleTop()) + origin, controls_.title->getText(),
                       FontStyle::CENTER | FontStyle::TOP, tok::toArgb(tok::withAlpha(tok::TEXT, alpha)));
    uiPainter::fillRect(uiPainter::snap(offsetBy(page.getTitleStroke(), origin), scale),
                        tok::withAlpha(tok::ACCENT, alpha));
    drawTable(geometry, origin);
    drawSettings(geometry, origin);
    drawRight(geometry, origin);
    drawFooter(origin);
}

void Page::drawTable(const Geometry& geometry, const DrawPoint& origin) const
{
    const float alpha = uiTheme::getEntranceAlpha();
    const float scale = uiPainter::getScale();
    const float ox = static_cast<float>(origin.x);
    const float oy = static_cast<float>(origin.y);
    const uiPainter::RectF visible = uiMenuTree::getVisible(getParent()->getSize());
    uiSettingsPage::drawHeading(geometry.getPage(), geometry.getTableLeft() + ox, geometry.getTableRight() + ox,
                                geometry.getPlayersTop() + oy, _("Players"));

    // Headings of the columns in small bronze capitals, the swap column as a symbol
    const float middle = geometry.getHeaderMiddle() + oy;
    const unsigned headerColor = tok::toArgb(tok::withAlpha(BRONZE_LIGHT, alpha));
    for(const auto column : helpers::enumRange<Column>())
    {
        if(!geometry.isShown(column))
            continue;
        const float left = geometry.getColumnLeft(column) + ox;
        const float right = geometry.getColumnRight(column) + ox;
        if(column == Column::Swap && uiMenuTree::hasSymbol(uiMenuTree::Symbol::Swap, visible))
        {
            const RectF cell = geometry.getCell(0, Column::Swap);
            uiMenuTree::drawSymbol(uiMenuTree::Symbol::Swap, visible, (cell.left + cell.right) / 2.f + ox, middle,
                                   tok::withAlpha(BRONZE_LIGHT, alpha));
            continue;
        }
        const std::string text = getHeader(column);
        if(text.empty())
            continue;
        const bool isLeft =
          column == Column::Name || column == Column::Nation || column == Column::Team || column == Column::PastPlayer;
        const float inset = CELL_INSET * geometry.getScale();
        const DrawPoint pos = isLeft ? toPoint(left + 2.f * inset, middle) : toPoint((left + right) / 2.f, middle);
        const FontStyle style = (isLeft ? FontStyle::LEFT : FontStyle::CENTER) | FontStyle::VCENTER;
        // A heading wider than its column gets smaller, down to a part of the line
        const std::string upper = toUpper(text);
        const float room = right - left - 2.f * inset;
        float size = geometry.getHeaderSize();
        if(const std::optional<float> width = uiTheme::getLabelWidth(uiFont::Face::Text, size, upper);
           width && *width > room)
            size = std::max(MIN_HEADER_PART * size, size * room / *width);
        if(!uiTheme::drawLabel(uiFont::Face::Text, size, pos, upper, style, headerColor))
            NormalFont->draw(pos, text, style, headerColor);
    }
    const float tableLeft = geometry.getTableLeft() + ox;
    const float tableRight = geometry.getTableRight() + ox;
    const float headerBottom = geometry.getHeaderBottom() + oy;
    uiPainter::fillRect(
      uiPainter::snap(RectF(tableLeft, headerBottom - 2.f * tok::LINE_WIDTH, tableRight, headerBottom), scale),
      tok::withAlpha(BRONZE_LIGHT, HEADER_LINE_ALPHA * alpha));
    for(unsigned row = 0; row < shape_.numRows; ++row)
    {
        const float bottom = geometry.getRowTop(row + 1u) + oy;
        uiPainter::fillRect(uiPainter::snap(RectF(tableLeft, bottom - tok::LINE_WIDTH, tableRight, bottom), scale),
                            tok::withAlpha(BRONZE_LIGHT, ROW_LINE_ALPHA * alpha));
        // Fields that open a choice get an angle, the swap buttons their symbol
        for(const auto column : {Column::Name, Column::Nation, Column::Portrait, Column::Color, Column::Team})
        {
            const auto* button = dynamic_cast<const ctrlButton*>(getRowControl(row, column));
            if(!button || !button->isVisible())
                continue;
            const RectF field = offsetBy(geometry.getCell(row, column), origin);
            if(column == Column::Portrait)
            {
                const float size = std::max(MIN_CHEVRON_SIZE, CHEVRON_SIZE * geometry.getScale());
                drawChevron(RectF(field.right - 2.f * size, field.bottom - size, field.right, field.bottom),
                            geometry.getScale() / 2.f, alpha);
            } else
                drawChevron(field, geometry.getScale(), alpha);
        }
        drawNationSymbol(geometry, row, origin);
        const auto* swap = getParent()->getCtrl<Window>(controls_.firstSwapId + row);
        if(!swap || !swap->isVisible())
            continue;
        const RectF rect = uiPainter::toRectF(swap->getDrawRect());
        uiPainter::strokeRoundRect(uiPainter::snap(rect, scale), tok::RADIUS, SWAP_EDGE_WIDTH * tok::LINE_WIDTH,
                                   tok::withAlpha(BRONZE_LIGHT, SWAP_EDGE_ALPHA * alpha));
        if(uiMenuTree::hasSymbol(uiMenuTree::Symbol::Swap, visible))
        {
            uiMenuTree::drawSymbol(uiMenuTree::Symbol::Swap, visible, (rect.left + rect.right) / 2.f,
                                   (rect.top + rect.bottom) / 2.f, tok::withAlpha(BRONZE_LIGHT, alpha));
        }
    }
}

void Page::drawNationSymbol(const Geometry& geometry, const unsigned row, const DrawPoint& origin) const
{
    const Window* field = getRowControl(row, Column::Nation);
    const uiPainter::RectF visible = uiMenuTree::getVisible(getParent()->getSize());
    if(!field || !field->isVisible() || !controls_.getNationSymbol)
        return;
    const uiMenuTree::Symbol symbol = controls_.getNationSymbol(row);
    if(!uiMenuTree::hasSymbol(symbol, visible))
        return;
    const RectF cell = geometry.getCell(row, Column::Nation);
    uiMenuTree::drawSymbol(symbol, visible, geometry.getNationSymbolMiddle() + static_cast<float>(origin.x),
                           (cell.top + cell.bottom) / 2.f + static_cast<float>(origin.y),
                           tok::withAlpha(BRONZE_LIGHT, uiTheme::getEntranceAlpha()), geometry.getNationSymbolSize());
}

void Page::drawStarts(const Geometry& geometry) const
{
    const auto* preview = dynamic_cast<const ctrlPreviewMinimap*>(controls_.map);
    if(!preview || !controls_.getPlayerColor || !controls_.getNationSymbol)
        return;
    const float alpha = uiTheme::getEntranceAlpha();
    const uiPainter::RectF visible = uiMenuTree::getVisible(getParent()->getSize());
    const float size = geometry.getStartSymbolSize();
    for(unsigned row = 0; row < shape_.numRows; ++row)
    {
        const std::optional<DrawPoint> start = preview->getStartPosition(row);
        if(!start)
            continue;
        const auto x = static_cast<float>(start->x);
        const auto y = static_cast<float>(start->y);
        const std::optional<unsigned> color = controls_.getPlayerColor(row);
        if(!color)
        {
            const float radius = OPEN_START_PART * size;
            uiPainter::strokeRoundRect(RectF(x - radius, y - radius, x + radius, y + radius), radius,
                                       SWAP_EDGE_WIDTH * tok::LINE_WIDTH,
                                       tok::withAlpha(BRONZE_LIGHT, OPEN_START_ALPHA * alpha));
            continue;
        }
        const uiMenuTree::Symbol symbol = controls_.getNationSymbol(row);
        const tok::Rgba playerColor = tok::withAlpha(tok::fromArgb(*color), alpha);
        if(!uiMenuTree::hasSymbol(symbol, visible))
        {
            const float radius = OPEN_START_PART * size;
            const RectF dot(x - radius, y - radius, x + radius, y + radius);
            uiPainter::fillRoundRect(dot, radius, playerColor);
            uiPainter::strokeRoundRect(dot, radius, tok::LINE_WIDTH,
                                       tok::withAlpha(tok::INK, START_EDGE_ALPHA * alpha));
            continue;
        }
        // An edge around the symbol, dark for most colours and light for dark ones: the symbol drawn in it a little
        // to each side, then in the colour of the player
        const float edge = std::max(1.f, START_EDGE_PART * size);
        const tok::Rgba edgeColor =
          tok::withAlpha(tok::fromArgb(uiTheme::getTextColorOn(*color)), START_EDGE_ALPHA * alpha);
        for(unsigned step = 0; step < START_EDGE_STEPS; ++step)
        {
            const float angle = 2.f * math::PI * static_cast<float>(step) / static_cast<float>(START_EDGE_STEPS);
            uiMenuTree::drawSymbol(symbol, visible, x + edge * std::cos(angle), y + edge * std::sin(angle), edgeColor,
                                   size);
        }
        uiMenuTree::drawSymbol(symbol, visible, x, y, playerColor, size);
    }
}

void Page::drawSettings(const Geometry& geometry, const DrawPoint& origin) const
{
    const float alpha = uiTheme::getEntranceAlpha();
    const float scale = uiPainter::getScale();
    const float ox = static_cast<float>(origin.x);
    const float oy = static_cast<float>(origin.y);
    uiSettingsPage::drawHeading(geometry.getPage(), geometry.getSettingsLeft(0) + ox, geometry.getSettingsRight(1) + ox,
                                geometry.getSettingsTop() + oy, _("Game settings"));
    for(unsigned column = 0; column < controls_.settings.size(); ++column)
    {
        const float left = geometry.getSettingsLeft(column) + ox;
        const float right = geometry.getSettingsRight(column) + ox;
        for(unsigned index = 0; index < controls_.settings[column].size(); ++index)
        {
            const Setting& setting = controls_.settings[column][index];
            const float top = geometry.getSettingRowTop(index) + oy;
            const float bottom = top + geometry.getSettingRowHeight();
            const float middle = (top + bottom) / 2.f;
            if(const auto* check = dynamic_cast<const ctrlCheck*>(setting.control))
            {
                const bool isOn = check->isChecked();
                const float textAlpha = check->isReadOnly() ? tok::DISABLED_ALPHA * alpha : alpha;
                const std::string label = uiSettingsPage::withoutColon(check->getText());
                NormalFont->draw(toPoint(left, middle), label, FontStyle::LEFT | FontStyle::VCENTER,
                                 tok::toArgb(tok::withAlpha(tok::TEXT, textAlpha)));
                // The word of the state only where the text of the row leaves room for it
                const std::string word = isOn ? _("On") : _("Off");
                const float wordLeft =
                  geometry.getStateWordRight(column) + ox - static_cast<float>(NormalFont->getWidth(word));
                if(left + static_cast<float>(NormalFont->getWidth(label)) + LABEL_GAP * geometry.getScale() < wordLeft)
                    NormalFont->draw(toPoint(geometry.getStateWordRight(column) + ox, middle), word,
                                     FontStyle::RIGHT | FontStyle::VCENTER,
                                     tok::toArgb(tok::withAlpha(isOn ? tok::TEXT : tok::TEXT_QUIET, textAlpha)));
            }
            uiPainter::fillRect(uiPainter::snap(RectF(left, bottom - tok::LINE_WIDTH, right, bottom), scale),
                                tok::withAlpha(BRONZE, ROW_LINE_ALPHA * alpha));
        }
    }
}

void Page::drawRight(const Geometry& geometry, const DrawPoint& origin) const
{
    const float alpha = uiTheme::getEntranceAlpha();
    const float scale = uiPainter::getScale();
    const float ox = static_cast<float>(origin.x);
    const float oy = static_cast<float>(origin.y);
    const uiPainter::RectF visible = uiMenuTree::getVisible(getParent()->getSize());
    if(shape_.hasMap)
    {
        uiSettingsPage::drawHeading(geometry.getPage(), geometry.getRightLeft() + ox, geometry.getRightRight() + ox,
                                    geometry.getPlayersTop() + oy, _("Map"));
        // A frame around the drawn map like the plate of an engraving
        if(const auto* minimap = dynamic_cast<const ctrlMinimap*>(controls_.map))
        {
            uiPainter::strokeRoundRect(uiPainter::snap(uiPainter::toRectF(minimap->getMapDrawArea()), scale).grown(2.f),
                                       0.f, tok::LINE_WIDTH, tok::withAlpha(BRONZE_LIGHT, MAP_FRAME_ALPHA * alpha));
        }
        drawStarts(geometry);
        uiTheme::drawLabel(uiFont::Face::Title, geometry.getMapNameSize(),
                           toPoint(geometry.getRightLeft() + ox, geometry.getMapNameTop() + oy), controls_.mapTitle,
                           FontStyle::LEFT | FontStyle::TOP, tok::toArgb(tok::withAlpha(tok::TEXT, alpha)));
    }
    // Symbols of the buttons below: back and start
    const std::array<std::pair<const Window*, uiMenuTree::Symbol>, 2> buttons{
      {{controls_.returnButton, uiMenuTree::Symbol::Back}, {controls_.startButton, uiMenuTree::Symbol::Play}}};
    for(const auto& [button, symbol] : buttons)
    {
        if(!button->isVisible())
            continue;
        const RectF rect = uiPainter::toRectF(button->getDrawRect());
        uiMenuTree::drawSymbol(symbol, visible, rect.left + SYMBOL_LEFT * geometry.getScale(),
                               (rect.top + rect.bottom) / 2.f, tok::withAlpha(tok::TEXT, alpha));
    }
}

void Page::drawFooter(const DrawPoint& origin) const
{
    if(!uiFooter::isTreeFooter() || !NormalFont)
        return;
    const RectF visible = uiMenuTree::getVisible(getParent()->getSize());
    const Extent size(static_cast<unsigned>(visible.getWidth()), static_cast<unsigned>(visible.getHeight()));
    const uiFooter::TreeFooterPlacement footer =
      uiFooter::getTreeFooterPlacement(size, static_cast<int>(NormalFont->getHeight()));
    const std::array<uiFooter::Line, 2> lines = uiFooter::getTreeLines();
    const DrawPoint offset = origin + toPoint(visible.left, visible.top);
    for(unsigned line = 0; line < lines.size(); ++line)
    {
        const int bottom = footer.bottom[line];
        NormalFont->draw(offset + DrawPoint(footer.left, bottom), lines[line].left, FontStyle::LEFT | FontStyle::BOTTOM,
                         footer.color);
        NormalFont->draw(offset + DrawPoint(static_cast<int>(size.x) / 2, bottom), lines[line].center,
                         FontStyle::CENTER | FontStyle::BOTTOM, footer.color);
        NormalFont->draw(offset + DrawPoint(footer.right, bottom), lines[line].right,
                         FontStyle::RIGHT | FontStyle::BOTTOM, footer.color);
    }
}

} // namespace graphicsMod::uiLobbyPage
