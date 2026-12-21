// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UiSettingsPage.h"
#include "Loader.h"
#include "RTTR_Assert.h"
#include "UiFont.h"
#include "UiFooter.h"
#include "UiMenuTreeControls.h"
#include "UiTheme.h"
#include "UiTokens.h"
#include "controls/ctrlCheck.h"
#include "controls/ctrlOptionGroup.h"
#include "controls/ctrlText.h"
#include "controls/ctrlTextButton.h"
#include "driver/MouseCoords.h"
#include "ogl/FontStyle.h"
#include "ogl/glFont.h"
#include "s25util/colors.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <mygettext/mygettext.h>
#include <optional>

namespace graphicsMod::uiSettingsPage {

namespace {
    namespace tok = uiTokens;
    using uiPainter::RectF;

    using namespace design;

    /// The design on its canvas of 3840 x 2160 pixels: a content of 2400 pixels in the middle of the visible width
    /// Title in inscription capitals centred above the tabs, a stroke in the accent colour under it
    constexpr float TITLE_TOP = 168.f;
    constexpr float TITLE_SIZE = 150.f;
    constexpr float TITLE_STROKE_TOP = 334.f;
    constexpr Extent TITLE_STROKE_SIZE(180, 4);
    /// Tabs side by side under the title
    constexpr float TAB_TOP = 410.f;
    constexpr float TAB_WIDTH = 600.f;
    constexpr float TAB_GAP = 30.f;
    /// Two columns with a gap, a heading above each section of rows
    constexpr float CONTENT_TOP = 580.f;
    constexpr float COLUMN_WIDTH = 1120.f;
    constexpr float COLUMN_GAP = 160.f;
    constexpr float HEADING_SIZE = 46.f;
    constexpr float HEADING_TEXT_TOP = 18.f;
    constexpr float HEADING_LINE_Y = 40.f;
    constexpr float HEADING_LINE_GAP = 28.f;
    constexpr float SECTION_GAP = 36.f;
    constexpr float ROW_HEIGHT = 76.f;
    /// Controls right-aligned in their column, the switch with the word of its state left of it
    constexpr float CONTROL_WIDTH = 560.f;
    constexpr float CONTROL_HEIGHT = 60.f;
    /// The slider of a volume ends left of the switch and the word of its state
    constexpr float VOLUME_WIDTH = 500.f;
    constexpr float VOLUME_RIGHT_GAP = 290.f;
    /// Server and port: the port is the small input at the right
    constexpr float PAIR_SMALL_WIDTH = 150.f;
    constexpr float PAIR_GAP = 20.f;
    /// Picture beside the controls of two rows (portrait): its aspect ratio and the gap to the controls
    constexpr float PICTURE_ASPECT = 2.f / 3.f;
    constexpr float PICTURE_GAP = 24.f;
    constexpr float PICTURE_INSET = 8.f;
    /// Buttons below the rows at a fixed place, so that they do not move with the tabs
    constexpr float BOTTOM_TOP = 1560.f;
    constexpr float BOTTOM_WIDTH = 560.f;
    constexpr float BOTTOM_GAP = 30.f;
    /// Space at least between the last row of the longest column and the buttons below
    constexpr float BOTTOM_MIN_GAP = 76.f;
    /// Controls below a row: the gap between them and to the next row
    constexpr float BELOW_GAP = 24.f;
    /// The text of a row with a note below it moves up by this part of the row, the note stands as far below
    constexpr float NOTE_SHIFT = 0.2f;
    /// The name of a switch that is too long for its row gets smaller, down to this part of the size of the others
    constexpr float MIN_NAME_PART = 0.75f;
    /// IDs of the switches: the ID of their group plus this
    constexpr unsigned SWITCH_ID_OFFSET = 20000;

    constexpr tok::Rgba BRONZE(0xc4, 0xa0, 0x6a, 0xff);
    constexpr tok::Rgba BRONZE_LIGHT(0xd8, 0xb7, 0x80, 0xff);
    constexpr tok::Rgba SWITCH_OFF_FILL(0x1d, 0x21, 0x24, 0xff);
    constexpr tok::Rgba SWITCH_OFF_EDGE(0x5d, 0x57, 0x4b, 0xff);
    constexpr tok::Rgba SWITCH_OFF_KNOB(0x9a, 0x92, 0x84, 0xff);
    constexpr float HEADING_LINE_ALPHA = 0.4f;
    constexpr float ROW_LINE_ALPHA = 0.12f;
    constexpr float BUTTON_OUTLINE_ALPHA = 0.75f;
    /// Bar under the chosen tab
    constexpr float TAB_BAR_INSET = 16.f;
    constexpr float TAB_BAR_BOTTOM = 3.f;
    constexpr float TAB_BAR_HEIGHT = 4.f;
    /// Frame of a picture as in the design: a line of 3 pixels 6 outside, one of 1.5 pixels 16 outside, squares of 18
    /// pixels with a dot of 6 at its corners
    constexpr float PLATE_INNER_GAP = 6.f;
    constexpr float PLATE_INNER_LINE = 3.f;
    constexpr float PLATE_OUTER_GAP = 16.f;
    constexpr float PLATE_OUTER_LINE = 1.5f;
    constexpr float PLATE_OUTER_ALPHA = 0.6f;
    constexpr float PLATE_CORNER = 18.f;
    constexpr float PLATE_CORNER_DOT = 6.f;
    /// Space between the frame line above the footer of the menus and its upper line, in lines of the text
    constexpr float FOOTER_GAP_LINES = 0.5f;

    /// Height of the row with the controls below it
    float getNoteShift(const Geometry& geometry, const Row& row)
    {
        return row.note ? NOTE_SHIFT * geometry.getRowHeight() : 0.f;
    }

    /// Size of the name of a switch that would run into the word of its state, nothing if it fits as it is
    std::optional<float> getNarrowNameSize(const Geometry& geometry, const unsigned column, const Row& row)
    {
        if(row.kind != RowKind::Switch || !row.label)
            return std::nullopt;
        const float size = uiTheme::getTextSize(NormalFont->getHeight(), false);
        const std::optional<float> width = uiTheme::getLabelWidth(uiFont::Face::Text, size, row.label->getText());
        const unsigned wordWidth = std::max(NormalFont->getWidth(_("On")), NormalFont->getWidth(_("Off")));
        const float room = geometry.getStateWordRight(column) - static_cast<float>(wordWidth)
                           - LABEL_GAP * geometry.getScale() - geometry.getColumnLeft(column);
        if(!width || *width <= room)
            return std::nullopt;
        return size * std::max(MIN_NAME_PART, room / *width);
    }

    float getRowSpan(const Geometry& geometry, const Row& row)
    {
        return geometry.getRowHeight() * (1.f + row.belowRows);
    }

    unsigned countTabButtons(const std::vector<Tab>& tabs)
    {
        return static_cast<unsigned>(
          std::count_if(tabs.begin(), tabs.end(), [](const Tab& tab) { return tab.button != nullptr; }));
    }

    Rect toRect(const RectF& rect)
    {
        const auto left = static_cast<int>(std::round(rect.left));
        const auto top = static_cast<int>(std::round(rect.top));
        return Rect(DrawPoint(left, top), Extent(static_cast<unsigned>(std::round(rect.right) - left),
                                                 static_cast<unsigned>(std::round(rect.bottom) - top)));
    }
} // namespace

bool isShown()
{
    return uiTheme::isActive() && uiMenuTree::isEnabled();
}

float getControlLineHeight()
{
    const glFont* font = NormalFont;
    return font ? static_cast<float>(font->getHeight()) : 0.f;
}

std::string withoutColon(std::string text)
{
    while(!text.empty() && (text.back() == ':' || text.back() == ' '))
        text.pop_back();
    return text;
}

void drawSwitch(const RectF& screenRect, const bool isOn, const bool isEnabled, const bool isHover)
{
    const float scale = uiPainter::getScale();
    const RectF rect = uiPainter::snap(screenRect, scale);
    const float radius = rect.getHeight() / 2.f;
    const float alpha = (isEnabled ? 1.f : tok::DISABLED_ALPHA) * uiTheme::getEntranceAlpha();
    const tok::Rgba fill = isOn ? BRONZE : SWITCH_OFF_FILL;
    uiPainter::fillRoundRect(rect, radius, tok::withAlpha(fill, alpha));
    const tok::Rgba edge = isOn ? BRONZE_LIGHT : (isHover ? BRONZE : SWITCH_OFF_EDGE);
    uiPainter::strokeRoundRect(rect, radius, tok::LINE_WIDTH, tok::withAlpha(edge, alpha));
    // The knob on the right is on, on the left off: a dark disc on the bronze or a ring on the dark
    const float inset = rect.getHeight() / 6.f;
    const float knob = rect.getHeight() - 2.f * inset;
    const float left = isOn ? rect.right - inset - knob : rect.left + inset;
    const RectF knobRect(left, rect.top + inset, left + knob, rect.bottom - inset);
    if(isOn)
        uiPainter::fillRoundRect(knobRect, knob / 2.f, tok::withAlpha(tok::GROUND, alpha));
    else
        uiPainter::strokeRoundRect(knobRect, knob / 2.f, 2.f * tok::LINE_WIDTH, tok::withAlpha(SWITCH_OFF_KNOB, alpha));
}

void Placements::save(Window& window)
{
    saved_.push_back(Saved{&window, window.getPos(), window.getSize(), window.isVisible()});
}

void Placements::setPlace(Window& window, const RectF& rect)
{
    save(window);
    // The controls are placed relative to their parents, the groups of RttR stand at the origin of the desktop
    const Rect r = toRect(rect);
    window.setPos(r.getOrigin() - window.getParent()->getDrawPos() + desktop_.getDrawPos());
    window.resize(r.getSize());
}

void Placements::setLabelPlace(ctrlText& label, const float left, const float middle)
{
    save(label);
    setText(label, withoutColon(label.getText()));
    const float height = label.getFont() ? static_cast<float>(label.getFont()->getHeight()) : 0.f;
    label.setPos(DrawPoint(static_cast<int>(left), static_cast<int>(middle - height / 2.f))
                 - label.getParent()->getDrawPos() + desktop_.getDrawPos());
}

void Placements::setText(Window& window, ctrlBaseText& control, const std::string& text)
{
    if(!getSavedText(control))
        savedTexts_.push_back(SavedText{&window, &control, control.getText()});
    control.setText(text);
}

void Placements::setTexture(ctrlButton& button, const TextureColor texture)
{
    const auto isSaved = [&button](const SavedTexture& saved) { return saved.button == &button; };
    if(std::none_of(savedTextures_.begin(), savedTextures_.end(), isSaved))
        savedTextures_.push_back(SavedTexture{&button, button.getTexture()});
    button.setTexture(texture);
}

const std::string* Placements::getSavedText(const ctrlBaseText& control) const
{
    const auto it = std::find_if(savedTexts_.begin(), savedTexts_.end(),
                                 [&control](const SavedText& saved) { return saved.control == &control; });
    return it == savedTexts_.end() ? nullptr : &it->text;
}

void Placements::restore()
{
    // Backwards: a control saved twice gets the place it was made at
    for(auto it = saved_.rbegin(); it != saved_.rend(); ++it)
    {
        it->window->setPos(it->pos);
        it->window->resize(it->size);
        it->window->setVisible(it->isVisible);
    }
    for(const SavedText& saved : savedTexts_)
        saved.control->setText(saved.text);
    for(const SavedTexture& saved : savedTextures_)
        saved.button->setTexture(saved.texture);
    saved_.clear();
    savedTexts_.clear();
    savedTextures_.clear();
}

void Placements::forget(const Window& parent)
{
    const auto isInside = [&parent](const Window* window) {
        return window == &parent || window->getParent() == &parent;
    };
    saved_.erase(
      std::remove_if(saved_.begin(), saved_.end(), [&](const Saved& saved) { return isInside(saved.window); }),
      saved_.end());
    savedTexts_.erase(std::remove_if(savedTexts_.begin(), savedTexts_.end(),
                                     [&](const SavedText& saved) { return isInside(saved.window); }),
                      savedTexts_.end());
    savedTextures_.erase(std::remove_if(savedTextures_.begin(), savedTextures_.end(),
                                        [&](const SavedTexture& saved) { return isInside(saved.button); }),
                         savedTextures_.end());
}

CheckSwitch::CheckSwitch(Window* parent, const unsigned id, ctrlCheck& check)
    : Window(parent, id, DrawPoint(0, 0)), check_(check)
{}

bool CheckSwitch::msgLeftDown(const MouseCoords& mc)
{
    if(!isMouseOver(mc.pos))
        return false;
    // The check box is at the place of the switch and toggles as if it was clicked itself
    return check_.msgLeftDown(MouseCoords(check_.getDrawPos() + DrawPoint(check_.getSize() / 2u)));
}

bool CheckSwitch::msgMouseMove(const MouseCoords& mc)
{
    isHover_ = !check_.isReadOnly() && isMouseOver(mc.pos);
    return false;
}

void CheckSwitch::drawImpl()
{
    drawSwitch(uiPainter::toRectF(Rect(getDrawPos(), getSize())), check_.isChecked(), !check_.isReadOnly(), isHover_);
}

Switch::Switch(Window* parent, const unsigned id, ctrlOptionGroup& group)
    : ctrlButton(parent, id, DrawPoint(0, 0), Extent(0, 0), TextureColor::Invisible, ""), group_(group)
{
    if(const ctrlButton* on = group.getCtrl<ctrlButton>(ON_ID))
        setTooltip(on->getTooltip());
}

bool Switch::isOn() const
{
    return group_.getSelection() == ON_ID;
}

ctrlButton* Switch::getOther() const
{
    ctrlButton* other = group_.getCtrl<ctrlButton>(isOn() ? OFF_ID : ON_ID);
    return other && other->getEnabled() ? other : nullptr;
}

bool Switch::msgLeftUp(const MouseCoords& mc)
{
    if(state != ButtonState::Pressed)
        return false;
    const bool isClick = isEnabled && isMouseOver(mc);
    state = isClick ? ButtonState::Hover : ButtonState::Up;
    if(isClick && getOther())
        group_.setSelection(isOn() ? OFF_ID : ON_ID, true);
    return isClick;
}

void Switch::drawImpl()
{
    drawSwitch(uiPainter::toRectF(Rect(getDrawPos(), getSize())), isOn(), getOther() != nullptr,
               state == ButtonState::Hover || state == ButtonState::Pressed);
}

Geometry::Geometry(const RectF& visible, const float lineHeight)
    : visible_(visible), scale_(visible.getHeight() / CANVAS_HEIGHT),
      rowScale_(std::max(scale_, CONTROL_LINES * lineHeight / CONTROL_HEIGHT)),
      left_((visible.left + visible.right) / 2.f - CANVAS_MIDDLE * scale_)
{}

float Geometry::toX(const float canvasX) const
{
    return left_ + canvasX * scale_;
}

float Geometry::toY(const float canvasY) const
{
    return visible_.top + canvasY * scale_;
}

RectF Geometry::getTab(const unsigned index, const unsigned count) const
{
    const float width = static_cast<float>(count) * TAB_WIDTH + static_cast<float>(count - 1u) * TAB_GAP;
    const float left = CANVAS_MIDDLE - width / 2.f + static_cast<float>(index) * (TAB_WIDTH + TAB_GAP);
    const float top = toY(TAB_TOP);
    return RectF(toX(left), top, toX(left + TAB_WIDTH), top + BUTTON_HEIGHT * rowScale_);
}

RectF Geometry::getBottomButton(const unsigned index, const unsigned count, const float contentBottom) const
{
    const float width = static_cast<float>(count) * BOTTOM_WIDTH + static_cast<float>(count - 1u) * BOTTOM_GAP;
    const float left = CANVAS_MIDDLE - width / 2.f + static_cast<float>(index) * (BOTTOM_WIDTH + BOTTOM_GAP);
    const float top = std::max(toY(BOTTOM_TOP), contentBottom + BOTTOM_MIN_GAP * rowScale_);
    return RectF(toX(left), top, toX(left + BOTTOM_WIDTH), top + BUTTON_HEIGHT * rowScale_);
}

float Geometry::getTitleMiddleX() const
{
    return toX(CANVAS_MIDDLE);
}

float Geometry::getTitleTop() const
{
    return toY(TITLE_TOP);
}

float Geometry::getTitleSize() const
{
    return TITLE_SIZE * scale_;
}

RectF Geometry::getTitleStroke() const
{
    const float halfWidth = static_cast<float>(TITLE_STROKE_SIZE.x) / 2.f;
    return RectF(toX(CANVAS_MIDDLE - halfWidth), toY(TITLE_STROKE_TOP), toX(CANVAS_MIDDLE + halfWidth),
                 toY(TITLE_STROKE_TOP + static_cast<float>(TITLE_STROKE_SIZE.y)));
}

float Geometry::getColumnLeft(const unsigned column) const
{
    const float contentLeft = CANVAS_MIDDLE - COLUMN_WIDTH - COLUMN_GAP / 2.f;
    return toX(contentLeft + static_cast<float>(column) * (COLUMN_WIDTH + COLUMN_GAP));
}

float Geometry::getColumnRight(const unsigned column) const
{
    return getColumnLeft(column) + COLUMN_WIDTH * scale_;
}

float Geometry::getContentTop() const
{
    return toY(CONTENT_TOP);
}

float Geometry::getHeadingHeight() const
{
    return HEADING_HEIGHT * rowScale_;
}

float Geometry::getSectionGap() const
{
    return SECTION_GAP * rowScale_;
}

float Geometry::getRowHeight() const
{
    return ROW_HEIGHT * rowScale_;
}

float Geometry::getHeadingSize() const
{
    return HEADING_SIZE * rowScale_;
}

float Geometry::getControlWidth() const
{
    return CONTROL_WIDTH * scale_;
}

RectF Geometry::getControl(const unsigned column, const float rowTop, const float width) const
{
    const float right = getColumnRight(column);
    const float top = rowTop + (ROW_HEIGHT - CONTROL_HEIGHT) * rowScale_ / 2.f;
    return RectF(right - width, top, right, top + CONTROL_HEIGHT * rowScale_);
}

RectF Geometry::getSwitch(const unsigned column, const float rowTop) const
{
    const float right = getColumnRight(column);
    const float top = rowTop + (ROW_HEIGHT - SWITCH_HEIGHT) * rowScale_ / 2.f;
    return RectF(right - SWITCH_WIDTH * rowScale_, top, right, top + SWITCH_HEIGHT * rowScale_);
}

float Geometry::getStateWordRight(const unsigned column) const
{
    return getColumnRight(column) - (SWITCH_WIDTH + STATE_WORD_GAP) * rowScale_;
}

RectF Geometry::getPicture(const unsigned column, const float rowTop) const
{
    const float bottom = rowTop + (ROW_HEIGHT - PICTURE_INSET) * rowScale_;
    const float top = rowTop - (ROW_HEIGHT - PICTURE_INSET) * rowScale_;
    const float right = getColumnRight(column) - (CONTROL_WIDTH + PICTURE_GAP) * scale_;
    return RectF(right - (bottom - top) * PICTURE_ASPECT, top, right, bottom);
}

float Geometry::getSymbolCentre(const RectF& button) const
{
    return button.left + SYMBOL_LEFT * scale_;
}

RectF Geometry::getBelow(const unsigned column, const float top, const float bottom, const unsigned index,
                         const unsigned count) const
{
    const float gap = BELOW_GAP * scale_;
    const float left = getColumnLeft(column);
    const float width = (COLUMN_WIDTH * scale_ - static_cast<float>(count - 1u) * gap) / static_cast<float>(count);
    const float controlLeft = left + static_cast<float>(index) * (width + gap);
    return RectF(controlLeft, top, controlLeft + width, bottom - gap);
}

void drawHeading(const Geometry& geometry, const float left, const float right, const float top,
                 const std::string& text)
{
    const float alpha = uiTheme::getEntranceAlpha();
    const float size = geometry.getHeadingSize();
    uiTheme::drawLabel(
      uiFont::Face::Title, size,
      DrawPoint(static_cast<int>(left), static_cast<int>(top + HEADING_TEXT_TOP * geometry.getRowScale())), text,
      FontStyle::LEFT | FontStyle::TOP, tok::toArgb(tok::withAlpha(BRONZE, alpha)));
    const float textWidth = uiTheme::getLabelWidth(uiFont::Face::Title, size, text).value_or(0.f);
    const float lineLeft = left + textWidth + HEADING_LINE_GAP * geometry.getScale();
    const float lineY = top + HEADING_LINE_Y * geometry.getRowScale();
    if(lineLeft < right)
    {
        uiPainter::fillRect(
          uiPainter::snap(RectF(lineLeft, lineY, right, lineY + tok::LINE_WIDTH), uiPainter::getScale()),
          tok::withAlpha(BRONZE, HEADING_LINE_ALPHA * alpha));
    }
}

void drawTitle(const Geometry& geometry, const DrawPoint& origin, const std::string& text)
{
    const float alpha = uiTheme::getEntranceAlpha();
    uiTheme::drawLabel(uiFont::Face::Title, geometry.getTitleSize(),
                       DrawPoint(static_cast<int>(geometry.getTitleMiddleX()), static_cast<int>(geometry.getTitleTop()))
                         + origin,
                       text, FontStyle::CENTER | FontStyle::TOP, tok::toArgb(tok::withAlpha(tok::TEXT, alpha)));
    const RectF stroke = geometry.getTitleStroke();
    const auto ox = static_cast<float>(origin.x);
    const auto oy = static_cast<float>(origin.y);
    uiPainter::fillRect(uiPainter::snap(RectF(stroke.left + ox, stroke.top + oy, stroke.right + ox, stroke.bottom + oy),
                                        uiPainter::getScale()),
                        tok::withAlpha(tok::ACCENT, alpha));
}

void drawPlateFrame(const Geometry& geometry, const RectF& picture)
{
    const float alpha = uiTheme::getEntranceAlpha();
    const float scale = uiPainter::getScale();
    const float s = geometry.getScale();
    const tok::Rgba color = tok::withAlpha(BRONZE_LIGHT, alpha);
    uiPainter::strokeRoundRect(uiPainter::snap(picture.grown(PLATE_INNER_GAP * s), scale), 0.f,
                               std::max(tok::LINE_WIDTH, PLATE_INNER_LINE * s), color);
    const RectF outer = uiPainter::snap(picture.grown(PLATE_OUTER_GAP * s), scale);
    uiPainter::strokeRoundRect(outer, 0.f, std::max(tok::LINE_WIDTH, PLATE_OUTER_LINE * s),
                               tok::withAlpha(BRONZE_LIGHT, PLATE_OUTER_ALPHA * alpha));
    const float half = std::max(2.f * tok::LINE_WIDTH, PLATE_CORNER / 2.f * s);
    const float dot = std::max(tok::LINE_WIDTH, PLATE_CORNER_DOT / 2.f * s);
    for(const PointF corner : {PointF(outer.left, outer.top), PointF(outer.right, outer.top),
                               PointF(outer.left, outer.bottom), PointF(outer.right, outer.bottom)})
    {
        const RectF square(corner.x - half, corner.y - half, corner.x + half, corner.y + half);
        uiPainter::fillRect(square, tok::withAlpha(tok::GROUND, alpha));
        uiPainter::strokeRoundRect(square, 0.f, tok::LINE_WIDTH, color);
        uiPainter::fillRect(RectF(corner.x - dot, corner.y - dot, corner.x + dot, corner.y + dot), color);
    }
}

void drawSymbolButton(const Geometry& geometry, const RectF& visible, const Window& button,
                      const uiMenuTree::Symbol symbol, const std::string& text)
{
    if(!button.isVisible() || !NormalFont)
        return;
    const float alpha = uiTheme::getEntranceAlpha();
    const auto* control = dynamic_cast<const ctrlButton*>(&button);
    const float textAlpha = control && !control->getEnabled() ? tok::DISABLED_ALPHA * alpha : alpha;
    const RectF rect = uiPainter::toRectF(button.getDrawRect());
    const float middle = (rect.top + rect.bottom) / 2.f;
    const bool hasSymbol = uiMenuTree::hasSymbol(symbol, visible);
    const float symbolLeft = SYMBOL_LEFT * geometry.getScale();
    if(hasSymbol)
        uiMenuTree::drawSymbol(symbol, visible, rect.left + symbolLeft, middle, tok::withAlpha(tok::TEXT, textAlpha));
    if(text.empty())
        return;
    // Without the symbol the text stands in the middle as on the buttons of RttR
    const float textLeft = rect.left + 2.f * symbolLeft;
    const float room = rect.right - textLeft - symbolLeft / 2.f;
    const unsigned color = tok::toArgb(tok::withAlpha(tok::TEXT, textAlpha));
    if(hasSymbol)
        NormalFont->draw(DrawPoint(static_cast<int>(textLeft), static_cast<int>(middle)), text,
                         FontStyle::LEFT | FontStyle::VCENTER, color, static_cast<unsigned short>(std::max(0.f, room)));
    else
        NormalFont->draw(DrawPoint(static_cast<int>((rect.left + rect.right) / 2.f), static_cast<int>(middle)), text,
                         FontStyle::CENTER | FontStyle::VCENTER, color);
}

void drawTreeFooter(const Window& desktop)
{
    if(!uiFooter::isTreeFooter() || !NormalFont)
        return;
    const RectF visible = uiMenuTree::getVisible(desktop.getSize());
    const Extent size(static_cast<unsigned>(visible.getWidth()), static_cast<unsigned>(visible.getHeight()));
    const uiFooter::TreeFooterPlacement footer =
      uiFooter::getTreeFooterPlacement(size, static_cast<int>(NormalFont->getHeight()));
    const std::array<uiFooter::Line, 2> lines = uiFooter::getTreeLines();
    const DrawPoint offset =
      desktop.getDrawPos()
      + DrawPoint(static_cast<int>(std::round(visible.left)), static_cast<int>(std::round(visible.top)));
    for(unsigned line = 0; line < lines.size(); ++line)
    {
        const int bottom = footer.bottom[line];
        NormalFont->draw(offset + DrawPoint(footer.left, bottom), lines[line].left, FontStyle::LEFT | FontStyle::BOTTOM,
                         footer.color);
        if(const auto middle = uiFooter::getCenterMiddle(footer.left, footer.right, lines[line], *NormalFont))
        {
            NormalFont->draw(offset + DrawPoint(*middle, bottom), lines[line].center,
                             FontStyle::CENTER | FontStyle::BOTTOM, footer.color);
        }
        NormalFont->draw(offset + DrawPoint(footer.right, bottom), lines[line].right,
                         FontStyle::RIGHT | FontStyle::BOTTOM, footer.color);
    }
}

Page::Page(Window* parent, const unsigned id, ctrlText& title, std::vector<Tab> tabs, std::vector<BottomButton> bottom,
           std::vector<Window*> onlyCompact)
    : Window(parent, id, DrawPoint(0, 0)), title_(title), tabs_(std::move(tabs)), bottom_(std::move(bottom)),
      onlyCompact_(std::move(onlyCompact)), placements_(*parent)
{
    for(const Tab& tab : tabs_)
    {
        for(const auto& column : tab.columns)
        {
            for(const Section& section : column)
            {
                for(const Row& row : section.rows)
                {
                    if(row.kind != RowKind::Switch && row.kind != RowKind::Volume)
                        continue;
                    auto* group = dynamic_cast<ctrlOptionGroup*>(row.controls.back());
                    RTTR_Assert(group);
                    Window& owner = *group->getParent();
                    auto* sw =
                      owner.addCtrl(std::make_unique<Switch>(&owner, group->getID() + SWITCH_ID_OFFSET, *group));
                    sw->setVisible(false);
                    switches_.push_back(sw);
                }
            }
        }
    }
    for(Window* window : onlyCompact_)
        window->setVisible(false);
}

Switch* Page::getSwitch(const ctrlOptionGroup& group) const
{
    return group.getParent()->getCtrl<Switch>(group.getID() + SWITCH_ID_OFFSET);
}

void Page::addDecoration(const unsigned id, const glArchivItem_Bitmap& background)
{
    Window& desktop = *getParent();
    desktop.addCtrl(std::make_unique<Decoration>(
      &desktop, id, [this]() { return isPlaced_ ? std::optional<float>(getBottom()) : std::nullopt; }, background));
}

float Page::getBottom() const
{
    float bottom = 0.f;
    for(const BottomButton& button : bottom_)
    {
        if(button.button->isVisible())
            bottom = std::max(bottom, static_cast<float>(button.button->getDrawRect().bottom));
    }
    return bottom;
}

Decoration::Decoration(Window* parent, const unsigned id, ContentBottom getContentBottom,
                       const glArchivItem_Bitmap& background)
    : Window(parent, id, DrawPoint(0, 0)), getContentBottom_(std::move(getContentBottom)), background_(background)
{}

void Decoration::drawImpl()
{
    const std::optional<float> contentBottom = getContentBottom_();
    if(!contentBottom)
        return;
    const Window& desktop = *getParent();
    const std::optional<float> frameBottom = uiTheme::getDesktopFrameBottom(desktop.getDrawRect(), background_);
    if(!frameBottom)
        return;
    const DrawPoint origin = desktop.getDrawPos();
    const RectF visible = uiMenuTree::getVisible(desktop.getSize());
    const RectF screen(visible.left + static_cast<float>(origin.x), visible.top + static_cast<float>(origin.y),
                       visible.right + static_cast<float>(origin.x), visible.bottom + static_cast<float>(origin.y));
    const float rootsBottom = getRootsBottom(*frameBottom);
    if(rootsBottom < *frameBottom)
    {
        // The line runs between the sides of the frame of the theme, as far inside as its bottom line
        const float inset = screen.bottom - *frameBottom;
        uiPainter::fillRect(
          uiPainter::snap(RectF(screen.left + inset, rootsBottom, screen.right - inset, rootsBottom + tok::LINE_WIDTH),
                          uiPainter::getScale()),
          tok::withAlpha(tok::LINE, uiTheme::getEntranceAlpha()));
    }
    uiMenuTree::drawRootDecoration(screen, rootsBottom, *contentBottom, uiTheme::getEntranceAlpha(),
                                   getContentLeft_ ? std::optional<float>(getContentLeft_()) : std::nullopt);
}

float Decoration::getRootsBottom(const float frameBottom) const
{
    if(!isAboveTreeFooter_ || !uiFooter::isTreeFooter() || !NormalFont)
        return frameBottom;
    const Window& desktop = *getParent();
    const RectF visible = uiMenuTree::getVisible(desktop.getSize());
    const float line = getLineAboveTreeFooter(
      Extent(static_cast<unsigned>(visible.getWidth()), static_cast<unsigned>(visible.getHeight())),
      static_cast<int>(NormalFont->getHeight()));
    return std::min(frameBottom, static_cast<float>(desktop.getDrawPos().y) + visible.top + line);
}

float getLineAboveTreeFooter(const Extent& visibleSize, const int lineHeight)
{
    const uiFooter::TreeFooterPlacement footer = uiFooter::getTreeFooterPlacement(visibleSize, lineHeight);
    return static_cast<float>(footer.bottom[0] - lineHeight) - FOOTER_GAP_LINES * static_cast<float>(lineHeight);
}

void Page::place()
{
    const bool isCompact = isShown();
    if(!isCompact)
    {
        restore();
        return;
    }
    const Extent size = getParent()->getSize();
    if(isPlaced_ && size == placedSize_)
        return;
    restore();
    apply(Geometry(uiMenuTree::getVisible(size), getControlLineHeight()));
    placedSize_ = size;
    isPlaced_ = true;
}

void Page::restore()
{
    if(!isPlaced_)
        return;
    placements_.restore();
    for(Switch* sw : switches_)
        sw->setVisible(false);
    for(Window* window : onlyCompact_)
        window->setVisible(false);
    isPlaced_ = false;
}

void Page::apply(const Geometry& geometry)
{
    placements_.save(title_);
    title_.setVisible(false);
    const unsigned numTabButtons = countTabButtons(tabs_);
    unsigned tabIndex = 0;
    for(const Tab& tab : tabs_)
    {
        if(tab.button)
            placements_.setPlace(*tab.button, geometry.getTab(tabIndex++, numTabButtons));
    }
    for(Window* window : onlyCompact_)
        window->setVisible(true);
    float contentBottom = geometry.getContentTop();
    for(const Tab& tab : tabs_)
    {
        for(unsigned column = 0; column < tab.columns.size(); ++column)
        {
            float top = geometry.getContentTop();
            for(const Section& section : tab.columns[column])
            {
                if(top > geometry.getContentTop())
                    top += geometry.getSectionGap();
                top += geometry.getHeadingHeight();
                for(const Row& row : section.rows)
                {
                    placeRow(geometry, column, top, row);
                    top += getRowSpan(geometry, row);
                }
            }
            contentBottom = std::max(contentBottom, top);
        }
    }
    // The buttons below stay at their place on every tab, below the longest column
    const auto numBottom = static_cast<unsigned>(bottom_.size());
    for(unsigned i = 0; i < numBottom; ++i)
        placements_.setPlace(*bottom_[i].button, geometry.getBottomButton(i, numBottom, contentBottom));
    if(hint_ && numBottom > 0u)
    {
        const RectF first = geometry.getBottomButton(0, numBottom, contentBottom);
        placements_.setLabelPlace(*hint_, geometry.getColumnLeft(0), (first.top + first.bottom) / 2.f);
    }
}

void Page::placeRow(const Geometry& geometry, const unsigned column, const float top, const Row& row)
{
    const float left = geometry.getColumnLeft(column);
    const float middle = top + geometry.getRowHeight() / 2.f;
    float controlWidth = geometry.getControlWidth() * row.controlWidth;
    // A note below the text of the row moves it up
    const float noteShift = getNoteShift(geometry, row);
    if(row.note)
        placements_.setLabelPlace(*row.note, left, middle + noteShift);
    if(row.label)
    {
        placements_.setLabelPlace(*row.label, left, middle - noteShift);
        // (drawn by the page then)
        if(getNarrowNameSize(geometry, column, row))
            row.label->setVisible(false);
        // A long text pushes the control to the right, down to a part of its width
        if(const glFont* font = row.label->getFont())
        {
            const float textRight = left + static_cast<float>(font->getWidth(row.label->getText()));
            const float room = geometry.getColumnRight(column) - textRight - LABEL_GAP * geometry.getScale();
            controlWidth = std::clamp(room, MIN_CONTROL_PART * controlWidth, controlWidth);
        }
    }
    const RectF control = geometry.getControl(column, top, controlWidth);
    switch(row.kind)
    {
        case RowKind::Control:
            for(Window* alternative : row.controls)
                placements_.setPlace(*alternative, control);
            break;
        case RowKind::Text: break;
        case RowKind::Action:
        {
            auto* button = static_cast<ctrlTextButton*>(row.controls.front());
            placements_.setText(*button, row.actionText);
            placements_.setPlace(*button, control);
            break;
        }
        case RowKind::Switch:
        case RowKind::Volume:
        {
            auto& group = *static_cast<ctrlOptionGroup*>(row.controls.back());
            placements_.save(group);
            group.setVisible(false);
            Switch& sw = *getSwitch(group);
            placements_.setPlace(sw, geometry.getSwitch(column, top));
            sw.setVisible(true);
            if(row.kind == RowKind::Volume)
            {
                const float right = geometry.getColumnRight(column) - VOLUME_RIGHT_GAP * geometry.getScale();
                placements_.setPlace(*row.controls.front(), RectF(right - VOLUME_WIDTH * geometry.getScale(),
                                                                  control.top, right, control.bottom));
            }
            break;
        }
        case RowKind::Segments:
        {
            const float width = control.getWidth() / static_cast<float>(row.controls.size());
            for(unsigned i = 0; i < row.controls.size(); ++i)
            {
                const float segmentLeft = control.left + static_cast<float>(i) * width;
                placements_.setPlace(*row.controls[i],
                                     RectF(segmentLeft, control.top, segmentLeft + width, control.bottom));
            }
            break;
        }
        case RowKind::Pair:
        {
            const float small = PAIR_SMALL_WIDTH * geometry.getScale();
            const float gap = PAIR_GAP * geometry.getScale();
            placements_.setPlace(*row.controls.front(),
                                 RectF(control.left, control.top, control.right - small - gap, control.bottom));
            placements_.setPlace(*row.controls.back(),
                                 RectF(control.right - small, control.top, control.right, control.bottom));
            break;
        }
    }
    if(row.picture)
        placements_.setPlace(*row.picture, geometry.getPicture(column, top));
    placeBelow(geometry, column, top + geometry.getRowHeight(), row);
}

void Page::placeBelow(const Geometry& geometry, const unsigned column, const float top, const Row& row)
{
    const auto count = static_cast<unsigned>(row.below.size());
    const float bottom = top + geometry.getRowHeight() * row.belowRows;
    for(unsigned i = 0; i < count; ++i)
        placements_.setPlace(*row.below[i], geometry.getBelow(column, top, bottom, i, count));
}

void Page::drawImpl()
{
    if(!isPlaced_)
        return;
    const Geometry geometry(uiMenuTree::getVisible(getParent()->getSize()), getControlLineHeight());
    const float alpha = uiTheme::getEntranceAlpha();
    const float scale = uiPainter::getScale();
    const DrawPoint origin = getParent()->getDrawPos();
    const auto offset = [&origin](const RectF& rect) {
        return RectF(rect.left + static_cast<float>(origin.x), rect.top + static_cast<float>(origin.y),
                     rect.right + static_cast<float>(origin.x), rect.bottom + static_cast<float>(origin.y));
    };

    drawTitle(geometry, origin, title_.getText());

    for(const Tab& tab : tabs_)
    {
        if(!tab.content->isVisible())
            continue;
        for(unsigned column = 0; column < tab.columns.size(); ++column)
        {
            const float left = geometry.getColumnLeft(column);
            const float right = geometry.getColumnRight(column);
            float top = geometry.getContentTop();
            for(const Section& section : tab.columns[column])
            {
                if(top > geometry.getContentTop())
                    top += geometry.getSectionGap();
                drawHeading(geometry, left + static_cast<float>(origin.x), right + static_cast<float>(origin.x),
                            top + static_cast<float>(origin.y), section.heading);
                top += geometry.getHeadingHeight();
                for(const Row& row : section.rows)
                {
                    const float middle = top + geometry.getRowHeight() / 2.f;
                    top += getRowSpan(geometry, row);
                    if(row.kind == RowKind::Action)
                    {
                        const auto* button = static_cast<const ctrlTextButton*>(row.controls.front());
                        if(const std::string* text = placements_.getSavedText(*button))
                        {
                            NormalFont->draw(DrawPoint(static_cast<int>(left), static_cast<int>(middle)) + origin,
                                             *text, FontStyle::LEFT | FontStyle::VCENTER, COLOR_YELLOW);
                        }
                    }
                    const std::optional<float> nameSize = getNarrowNameSize(geometry, column, row);
                    if(nameSize && row.label->getParent()->isVisible())
                    {
                        const float nameMiddle = middle - getNoteShift(geometry, row);
                        uiTheme::drawLabel(uiFont::Face::Text, *nameSize,
                                           DrawPoint(static_cast<int>(left), static_cast<int>(nameMiddle)) + origin,
                                           row.label->getText(), FontStyle::LEFT | FontStyle::VCENTER,
                                           tok::toArgb(tok::withAlpha(tok::TEXT, alpha)));
                    }
                    for(const Window* control : row.controls)
                    {
                        const auto* group = dynamic_cast<const ctrlOptionGroup*>(control);
                        const Switch* sw = group ? getSwitch(*group) : nullptr;
                        if(!sw || !sw->isVisible() || !control->getParent()->isVisible())
                            continue;
                        NormalFont->draw(
                          DrawPoint(static_cast<int>(geometry.getStateWordRight(column)), static_cast<int>(middle))
                            + origin,
                          sw->isOn() ? _("On") : _("Off"), FontStyle::RIGHT | FontStyle::VCENTER,
                          sw->isOn() ? tok::toArgb(tok::TEXT) : tok::toArgb(tok::TEXT_QUIET));
                    }
                    uiPainter::fillRect(uiPainter::snap(offset(RectF(left, top - tok::LINE_WIDTH, right, top)), scale),
                                        tok::withAlpha(BRONZE, ROW_LINE_ALPHA * alpha));
                }
            }
        }
    }
    drawSymbols(geometry);
}

void Page::drawSymbols(const Geometry& geometry) const
{
    const float alpha = uiTheme::getEntranceAlpha();
    const float scale = uiPainter::getScale();
    const uiPainter::RectF visible = uiMenuTree::getVisible(getParent()->getSize());
    const auto drawButton = [&](const Window& window, const std::optional<uiMenuTree::Symbol> symbol) {
        if(!window.isVisible() || !window.getParent()->isVisible())
            return;
        const auto* button = dynamic_cast<const ctrlButton*>(&window);
        const RectF rect = uiPainter::toRectF(Rect(window.getDrawPos(), window.getSize()));
        const bool isAccent =
          button && (button->getTexture() == TextureColor::Red1 || button->getTexture() == TextureColor::Red2);
        const float outlineAlpha = (button && button->getCheck() ? 1.f : BUTTON_OUTLINE_ALPHA) * alpha;
        uiPainter::strokeRoundRect(uiPainter::snap(rect, scale), tok::RADIUS, tok::LINE_WIDTH,
                                   tok::withAlpha(isAccent ? BRONZE_LIGHT : BRONZE, outlineAlpha));
        if(button && button->getCheck())
        {
            const float inset = TAB_BAR_INSET * geometry.getScale();
            const float bottom = rect.bottom - TAB_BAR_BOTTOM * geometry.getScale();
            uiPainter::fillRect(
              uiPainter::snap(RectF(rect.left + inset,
                                    bottom - std::max(tok::LINE_WIDTH, TAB_BAR_HEIGHT * geometry.getScale()),
                                    rect.right - inset, bottom),
                              scale),
              tok::withAlpha(BRONZE_LIGHT, alpha));
        }
        if(symbol)
        {
            const tok::Rgba color = isAccent ? tok::TEXT : BRONZE;
            uiMenuTree::drawSymbol(*symbol, visible, geometry.getSymbolCentre(rect), (rect.top + rect.bottom) / 2.f,
                                   tok::withAlpha(color, alpha));
        }
    };
    for(const Tab& tab : tabs_)
    {
        if(tab.button)
            drawButton(*tab.button, tab.symbol);
    }
    for(const BottomButton& button : bottom_)
        drawButton(*button.button, button.symbol);
    for(const Tab& tab : tabs_)
    {
        if(!tab.content->isVisible())
            continue;
        for(const auto& column : tab.columns)
        {
            for(const Section& section : column)
            {
                for(const Row& row : section.rows)
                {
                    if(row.kind == RowKind::Action)
                        drawButton(*row.controls.front(), row.symbol);
                }
            }
        }
    }
}

} // namespace graphicsMod::uiSettingsPage
