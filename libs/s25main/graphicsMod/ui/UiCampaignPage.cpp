// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UiCampaignPage.h"
#include "Loader.h"
#include "RTTR_Assert.h"
#include "UiFont.h"
#include "UiMenuTreeControls.h"
#include "UiTable.h"

#include "UiTheme.h"
#include "UiTokens.h"
#include "controls/ctrlBaseText.h"
#include "controls/ctrlMultiline.h"
#include "controls/ctrlTable.h"
#include "controls/ctrlText.h"
#include "driver/MouseCoords.h"
#include "helpers/EnumRange.h"
#include "helpers/format.hpp"
#include "ogl/FontStyle.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "ogl/glFont.h"
#include <algorithm>
#include <cmath>
#include <mygettext/mygettext.h>

namespace graphicsMod::uiCampaignPage {

namespace {
    namespace tok = uiTokens;
    using uiPainter::RectF;
    using namespace uiSettingsPage::design;

    /// The design on its canvas of 3840 x 2160 pixels (Mockup B), measured from the left of the content and the top of
    /// the sections: the list of the campaigns at the left, the chosen campaign at the right
    constexpr float LIST_WIDTH = 940.f;
    constexpr float ENTRY_TOP = 100.f;
    constexpr float ENTRY_HEIGHT = 200.f;
    constexpr float ENTRY_PITCH = 224.f;
    constexpr float THUMBNAIL_PAD = 20.f;
    constexpr float THUMBNAIL_WIDTH = 256.f;
    constexpr float THUMBNAIL_HEIGHT = 160.f;
    constexpr float RIGHT_LEFT = 1060.f;
    constexpr float TITLE_SIZE = 72.f;
    constexpr float NAME_SIZE = 46.f;
    constexpr float META_TOP = 70.f;
    constexpr float PICTURE_TOP = 180.f;
    constexpr float PICTURE_WIDTH = 800.f;
    constexpr float PICTURE_HEIGHT = 500.f;
    constexpr float DIARY_LEFT = 916.f;
    constexpr float MISSIONS_GAP = 54.f;
    constexpr float MISSION_ROW = 84.f;
    constexpr float MISSION_BOX = 74.f;
    constexpr float COLUMN_GAP = 60.f;
    constexpr float ROMAN_MIDDLE = 70.f;
    constexpr float NAME_LEFT = 160.f;
    constexpr float ACTION_GAP = 30.f;
    constexpr float LIST_BOTTOM = 1640.f;
    constexpr float BAR_WIDTH = 6.f;

    constexpr tok::Rgba BRONZE_LIGHT(0xd8, 0xb7, 0x80, 0xff);

    DrawPoint toPoint(const float x, const float y)
    {
        return DrawPoint(static_cast<int>(std::round(x)), static_cast<int>(std::round(y)));
    }

    RectF movedBy(const RectF& rect, const DrawPoint& origin)
    {
        const auto x = static_cast<float>(origin.x);
        const auto y = static_cast<float>(origin.y);
        return RectF(rect.left + x, rect.top + y, rect.right + x, rect.bottom + y);
    }

    bool contains(const RectF& rect, const Position& pos)
    {
        return pos.x >= rect.left && pos.x < rect.right && pos.y >= rect.top && pos.y < rect.bottom;
    }

    /// A rectangle drawn as dashes
    void dashedRect(const RectF& r, const float dash, const float gap, const float width, const tok::Rgba color)
    {
        const auto side = [&](float x0, float y0, float x1, float y1) {
            const float length = std::hypot(x1 - x0, y1 - y0);
            for(float at = 0.f; at < length; at += dash + gap)
            {
                const float end = std::min(at + dash, length);
                uiPainter::line(x0 + (x1 - x0) * at / length, y0 + (y1 - y0) * at / length,
                                x0 + (x1 - x0) * end / length, y0 + (y1 - y0) * end / length, width, color);
            }
        };
        side(r.left, r.top, r.right, r.top);
        side(r.right, r.top, r.right, r.bottom);
        side(r.right, r.bottom, r.left, r.bottom);
        side(r.left, r.bottom, r.left, r.top);
    }
} // namespace

bool isShown()
{
    return uiSettingsPage::isShown();
}

std::string toRoman(unsigned number)
{
    if(number == 0 || number > 3999)
        return std::to_string(number);
    static constexpr std::pair<unsigned, const char*> DIGITS[] = {
      {1000, "M"}, {900, "CM"}, {500, "D"}, {400, "CD"}, {100, "C"}, {90, "XC"}, {50, "L"},
      {40, "XL"},  {10, "X"},   {9, "IX"},  {5, "V"},    {4, "IV"},  {1, "I"}};
    std::string result;
    for(const auto& [value, text] : DIGITS)
    {
        for(; number >= value; number -= value)
            result += text;
    }
    return result;
}

Geometry::Geometry(const RectF& visible, const float lineHeight) : lineHeight_(lineHeight), page_(visible, lineHeight)
{}

float Geometry::getContentLeft() const
{
    return page_.toX(CANVAS_MIDDLE - CONTENT_WIDTH / 2.f);
}

float Geometry::getContentRight() const
{
    return page_.toX(CANVAS_MIDDLE + CONTENT_WIDTH / 2.f);
}

float Geometry::getSectionTop() const
{
    return page_.toY(SECTION_TOP);
}

float Geometry::getListRight() const
{
    return getContentLeft() + LIST_WIDTH * getScale();
}

float Geometry::getEntryHeight() const
{
    return std::max(ENTRY_HEIGHT * getScale(), 3.6f * lineHeight_);
}

float Geometry::getEntryPitch() const
{
    return getEntryHeight() + (ENTRY_PITCH - ENTRY_HEIGHT) * getScale();
}

unsigned Geometry::getVisibleEntries() const
{
    const float room = page_.toY(LIST_BOTTOM) - (getSectionTop() + ENTRY_TOP * getScale());
    return std::max(1u,
                    static_cast<unsigned>(std::floor((room + getEntryPitch() - getEntryHeight()) / getEntryPitch())));
}

RectF Geometry::getEntry(const unsigned position) const
{
    const float top = getSectionTop() + ENTRY_TOP * getScale() + static_cast<float>(position) * getEntryPitch();
    return RectF(getContentLeft(), top, getListRight(), top + getEntryHeight());
}

RectF Geometry::getThumbnail(const unsigned position) const
{
    const RectF entry = getEntry(position);
    const float pad = THUMBNAIL_PAD * getScale();
    const float height = entry.getHeight() - 2.f * pad;
    return RectF(entry.left + pad, entry.top + pad, entry.left + pad + height * THUMBNAIL_WIDTH / THUMBNAIL_HEIGHT,
                 entry.top + pad + height);
}

float Geometry::getRightLeft() const
{
    return getContentLeft() + RIGHT_LEFT * getScale();
}

RectF Geometry::getTitle() const
{
    const float size = std::max(TITLE_SIZE * getScale(), 1.3f * lineHeight_);
    return RectF(getRightLeft(), getSectionTop(), getContentRight(), getSectionTop() + size);
}

RectF Geometry::getMeta() const
{
    const float top = getTitle().bottom + 6.f * getScale();
    return RectF(getRightLeft(), top, getContentRight(), top + 1.5f * lineHeight_);
}

RectF Geometry::getPicture() const
{
    const float left = getRightLeft() + 16.f * getScale();
    const float top = std::max(getSectionTop() + PICTURE_TOP * getScale(), getMeta().bottom + 12.f * getScale());
    return RectF(left, top, left + PICTURE_WIDTH * getScale(), top + PICTURE_HEIGHT * getScale());
}

RectF Geometry::getDiary() const
{
    const float left = getRightLeft() + DIARY_LEFT * getScale();
    return RectF(left, getPicture().top + 24.f * getScale(), getContentRight(), getMissionsTop() - 20.f * getScale());
}

float Geometry::getMissionsTop() const
{
    return getPicture().bottom + MISSIONS_GAP * getScale();
}

RectF Geometry::getMission(const unsigned index, const unsigned count) const
{
    const unsigned perColumn = std::max(1u, (count + 1u) / 2u);
    const unsigned column = index / perColumn;
    const unsigned row = index % perColumn;
    const float left = getRightLeft();
    const float width = (getContentRight() - left - COLUMN_GAP * getScale()) / 2.f;
    const float first = getMissionsTop() + page_.getHeadingHeight() + 12.f * getScale();
    // The rows shrink to what is left above the buttons, but not below a line and a half
    const float room = getButton(Button::Back).top - 30.f * getScale() - first;
    const float pitch = std::max(1.5f * lineHeight_ + 6.f * getScale(),
                                 std::min(MISSION_ROW * getScale(), room / static_cast<float>(perColumn)));
    const float box = pitch * MISSION_BOX / MISSION_ROW;
    const float x = left + static_cast<float>(column) * (width + COLUMN_GAP * getScale());
    const float y = first + static_cast<float>(row) * pitch;
    return RectF(x, y, x + width, y + box);
}

float Geometry::getButtonHeight() const
{
    return std::max(BUTTON_HEIGHT * getScale(), CONTROL_LINES * lineHeight_);
}

RectF Geometry::getButton(const Button button) const
{
    const float top = page_.toY(BUTTON_TOP);
    const float left = getRightLeft();
    const float width = (getContentRight() - left - ACTION_GAP * getScale()) / 2.f;
    const float x = button == Button::Back ? left : left + width + ACTION_GAP * getScale();
    return RectF(x, top, x + width, top + getButtonHeight());
}

float Geometry::getBottom() const
{
    return getButton(Button::Back).bottom;
}

Page::Page(Window* parent, const unsigned id, Controls controls)
    : Window(parent, id, DrawPoint(0, 0)), controls_(std::move(controls)), placements_(*parent)
{
    RTTR_Assert(controls_.title && controls_.table && controls_.description && controls_.campaignName);
    RTTR_Assert(controls_.getImage && controls_.getMissions && controls_.getMapSelection && controls_.startMission);
}

Geometry Page::getGeometry() const
{
    return Geometry(uiMenuTree::getVisible(getParent()->getSize()), uiSettingsPage::getControlLineHeight());
}

void Page::addDecoration(const unsigned id, const glArchivItem_Bitmap& background)
{
    Window& desktop = *getParent();
    auto* decoration = desktop.addCtrl(std::make_unique<uiSettingsPage::Decoration>(
      &desktop, id,
      [this]() {
          return isPlaced_ ?
                   std::optional<float>(getGeometry().getBottom() + static_cast<float>(getParent()->getDrawPos().y)) :
                   std::nullopt;
      },
      background));
    decoration->setCorner(
      [this]() { return getGeometry().getContentLeft() + static_cast<float>(getParent()->getDrawPos().x); });
    decoration->setAboveTreeFooter();
}

unsigned Page::getNumCampaigns() const
{
    return controls_.table->getNumRows();
}

std::optional<unsigned> Page::getSelection() const
{
    // The table of RttR starts with an index of -1 that no row has
    const auto& selection = controls_.table->getSelection();
    return selection && *selection < getNumCampaigns() ? selection : std::nullopt;
}

std::optional<unsigned> Page::getChosenMission() const
{
    if(!getSelection() || chosenMission_ >= missions_.size())
        return std::nullopt;
    return chosenMission_;
}

RectF Page::getPictureRect() const
{
    return getGeometry().getPicture();
}

void Page::showSelection()
{
    // A new campaign: its missions, the first one chosen, its entry in view
    const auto& selection = getSelection();
    if(selection == missionsOf_)
        return;
    missionsOf_ = selection;
    chosenMission_ = 0;
    missions_ = selection ? controls_.getMissions() : std::vector<Mission>();
    if(selection)
    {
        const unsigned visible = getGeometry().getVisibleEntries();
        if(*selection < firstEntry_)
            firstEntry_ = *selection;
        else if(*selection >= firstEntry_ + visible)
            firstEntry_ = *selection + 1u - visible;
    }
}

void Page::place()
{
    if(!isShown())
    {
        restore();
        return;
    }
    const Extent size = getParent()->getSize();
    const Geometry geometry = getGeometry();
    if(!isPlaced_ || size != placedSize_)
    {
        restore();
        placements_.save(*controls_.title);
        controls_.title->setVisible(false);
        placements_.save(*controls_.campaignName);
        controls_.campaignName->setVisible(false);
        // The table keeps the selection, the page shows and clicks the entries
        placements_.save(*controls_.table);
        controls_.table->setVisible(false);
        placements_.setPlace(*controls_.description, geometry.getDiary());
        for(const auto button : helpers::enumRange<Button>())
        {
            Window& control = *controls_.buttons[button];
            placements_.setPlace(control, geometry.getButton(button));
            if(auto* text = dynamic_cast<ctrlBaseText*>(&control))
                placements_.setText(control, *text, "");
        }
        resize(size);
        placedSize_ = size;
        isPlaced_ = true;
        missionsOf_.reset();
    }
    showSelection();
    // The map of the world of a campaign is made anew with each selection
    if(Window* map = controls_.getMapSelection())
    {
        const RectF picture = geometry.getPicture();
        const Rect rect(DrawPoint(static_cast<int>(picture.left), static_cast<int>(picture.top)),
                        Extent(static_cast<unsigned>(picture.getWidth()), static_cast<unsigned>(picture.getHeight())));
        if(map->getDrawPos() != rect.getOrigin())
            map->setPos(rect.getOrigin() - map->getParent()->getDrawPos() + getParent()->getDrawPos());
        if(map->getSize() != rect.getSize())
            map->resize(rect.getSize());
    }
}

void Page::restore()
{
    if(!isPlaced_)
        return;
    placements_.restore();
    resize(Extent(0, 0));
    isPlaced_ = false;
    missionsOf_.reset();
}

std::optional<unsigned> Page::getEntryAt(const Position& pos) const
{
    const Geometry geometry = getGeometry();
    const unsigned count =
      std::min(geometry.getVisibleEntries(), getNumCampaigns() - std::min(firstEntry_, getNumCampaigns()));
    for(unsigned i = 0; i < count; ++i)
    {
        if(contains(geometry.getEntry(i), pos))
            return firstEntry_ + i;
    }
    return std::nullopt;
}

std::optional<unsigned> Page::getMissionAt(const Position& pos) const
{
    const Geometry geometry = getGeometry();
    for(unsigned i = 0; i < missions_.size(); ++i)
    {
        if(contains(geometry.getMission(i, static_cast<unsigned>(missions_.size())), pos))
            return i;
    }
    return std::nullopt;
}

bool Page::msgLeftDown(const MouseCoords& mc)
{
    if(!isPlaced_)
        return false;
    if(const auto entry = getEntryAt(mc.pos))
    {
        controls_.table->setSelection(*entry);
        return true;
    }
    if(const auto mission = getMissionAt(mc.pos))
    {
        chosenMission_ = *mission;
        if(mc.dbl_click)
            controls_.startMission(*mission);
        return true;
    }
    return false;
}

bool Page::msgMouseMove(const MouseCoords& mc)
{
    mouse_ = mc.pos;
    return false;
}

bool Page::msgWheelUp(const MouseCoords& mc)
{
    if(!isPlaced_ || !contains(RectF(getGeometry().getContentLeft(), 0.f, getGeometry().getListRight(), 1e6f), mc.pos))
        return false;
    if(firstEntry_ > 0)
        --firstEntry_;
    return true;
}

bool Page::msgWheelDown(const MouseCoords& mc)
{
    const Geometry geometry = getGeometry();
    if(!isPlaced_ || !contains(RectF(geometry.getContentLeft(), 0.f, geometry.getListRight(), 1e6f), mc.pos))
        return false;
    // The placeholder at the end is an entry as well
    if(firstEntry_ + geometry.getVisibleEntries() < getNumCampaigns() + 1u)
        ++firstEntry_;
    return true;
}

void Page::drawImpl()
{
    if(!isPlaced_ || !NormalFont)
        return;
    const Geometry geometry = getGeometry();
    const DrawPoint origin = getParent()->getDrawPos();
    const RectF visible = uiMenuTree::getVisible(getParent()->getSize());
    uiSettingsPage::drawTitle(geometry.getPage(), origin, _("Campaigns"));
    drawList(geometry);
    drawCampaign(geometry);
    drawMissions(geometry);
    for(const auto button : helpers::enumRange<Button>())
    {
        uiSettingsPage::drawSymbolButton(geometry.getPage(), visible, *controls_.buttons[button],
                                         button == Button::Back ? uiMenuTree::Symbol::Back : uiMenuTree::Symbol::Play,
                                         button == Button::Back ? _("Back") : _("Start mission"));
    }
    uiSettingsPage::drawTreeFooter(*getParent());
}

void Page::drawList(const Geometry& geometry) const
{
    const DrawPoint origin = getParent()->getDrawPos();
    const float alpha = uiTheme::getEntranceAlpha();
    const float scale = geometry.getScale();
    const float ox = static_cast<float>(origin.x);
    const float oy = static_cast<float>(origin.y);
    uiSettingsPage::drawHeading(geometry.getPage(), geometry.getContentLeft() + ox, geometry.getListRight() + ox,
                                geometry.getSectionTop() + oy, _("Campaigns"));
    const auto& table = *controls_.table;
    const unsigned total = getNumCampaigns() + 1u;
    const unsigned chosen = getSelection().value_or(total);
    for(unsigned i = 0; i < geometry.getVisibleEntries() && firstEntry_ + i < total; ++i)
    {
        const unsigned index = firstEntry_ + i;
        const RectF entry = movedBy(geometry.getEntry(i), origin);
        const float left = entry.left;
        if(index == getNumCampaigns())
        {
            // The place for the campaigns of the user
            dashedRect(entry, 14.f * scale, 10.f * scale, std::max(1.f, 2.5f * scale),
                       tok::withAlpha(tok::ORNAMENT_FAINT, alpha));
            const RectF thumbnail = movedBy(geometry.getThumbnail(i), origin);
            uiMenuTree::drawSymbol(uiMenuTree::Symbol::Plus, uiMenuTree::getVisible(getParent()->getSize()),
                                   (thumbnail.left + thumbnail.right) / 2.f, (thumbnail.top + thumbnail.bottom) / 2.f,
                                   tok::withAlpha(BRONZE_LIGHT, alpha), thumbnail.getHeight() * 0.5f);
            const float textLeft = thumbnail.right + 36.f * scale;
            const float room = entry.right - textLeft - 20.f * scale;
            uiTheme::drawLabel(uiFont::Face::Title,
                               std::max(42.f * scale, 1.3f * uiSettingsPage::getControlLineHeight()),
                               toPoint(textLeft, entry.top + 24.f * scale), _("More campaigns"),
                               FontStyle::LEFT | FontStyle::TOP, tok::toArgb(tok::withAlpha(BRONZE_LIGHT, alpha)));
            const float lineHeight = uiSettingsPage::getControlLineHeight();
            uiTable::drawFineText(*NormalFont, toPoint(textLeft, entry.top + entry.getHeight() * 0.58f),
                                  _("Folder with campaign.lua in"), FontStyle::LEFT | FontStyle::VCENTER,
                                  tok::toArgb(tok::withAlpha(tok::TEXT_QUIET, alpha)), room);
            uiTable::drawFineText(*NormalFont, toPoint(textLeft, entry.top + entry.getHeight() * 0.58f + lineHeight),
                                  _("user data/campaigns"), FontStyle::LEFT | FontStyle::VCENTER,
                                  tok::toArgb(tok::withAlpha(tok::TEXT_QUIET, alpha)), room);
            continue;
        }
        const bool isChosen = index == chosen;
        const bool isHover = !isChosen && contains(geometry.getEntry(i), mouse_);
        uiPainter::fillRoundRect(
          entry, 6.f * scale,
          tok::withAlpha(isChosen ? tok::SURFACE_HOVER : isHover ? tok::SURFACE_RAISED : tok::SURFACE, alpha));
        uiPainter::strokeRoundRect(entry, 6.f * scale, std::max(1.f, (isChosen ? 4.f : 2.5f) * scale),
                                   tok::withAlpha(isChosen ? BRONZE_LIGHT : tok::ORNAMENT_FAINT, alpha));
        if(isChosen)
            uiPainter::fillRect(
              RectF(left, entry.top + 16.f * scale, left + BAR_WIDTH * scale, entry.bottom - 16.f * scale),
              tok::withAlpha(BRONZE_LIGHT, alpha));
        const RectF thumbnail = movedBy(geometry.getThumbnail(i), origin);
        if(const glArchivItem_Bitmap* image = controls_.getImage(index))
            const_cast<glArchivItem_Bitmap*>(image)->drawFull(
              Rect(toPoint(thumbnail.left, thumbnail.top),
                   Extent(static_cast<unsigned>(thumbnail.getWidth()), static_cast<unsigned>(thumbnail.getHeight()))));
        uiPainter::strokeRoundRect(thumbnail, 2.f * scale, std::max(1.f, 2.f * scale),
                                   tok::withAlpha(tok::ORNAMENT, alpha));
        const float textLeft = thumbnail.right + 36.f * scale;
        const float room = entry.right - textLeft - 20.f * scale;
        const float lineHeight = uiSettingsPage::getControlLineHeight();
        const float nameSize = std::max(NAME_SIZE * scale, 1.3f * lineHeight);
        uiTheme::drawLabel(uiFont::Face::Title, nameSize, toPoint(textLeft, entry.top + 16.f * scale),
                           table.getItemText(index, 0), FontStyle::LEFT | FontStyle::TOP,
                           tok::toArgb(tok::withAlpha(tok::TEXT, alpha)));
        const float lineTop = entry.top + 16.f * scale + nameSize + 4.f * scale;
        uiTable::drawFineText(*NormalFont, toPoint(textLeft, lineTop + lineHeight * 0.5f), table.getItemText(index, 1),
                              FontStyle::LEFT | FontStyle::VCENTER, tok::toArgb(tok::withAlpha(tok::TEXT_QUIET, alpha)),
                              room);
        const std::string facts =
          helpers::format(_("%1% maps"), table.getItemText(index, 3)) + " \xC2\xB7 " + table.getItemText(index, 4);
        uiTable::drawFineText(*NormalFont, toPoint(textLeft, lineTop + lineHeight * 1.5f), facts,
                              FontStyle::LEFT | FontStyle::VCENTER, tok::toArgb(tok::withAlpha(BRONZE_LIGHT, alpha)),
                              room);
    }
}

void Page::drawCampaign(const Geometry& geometry) const
{
    const auto& selection = getSelection();
    if(!selection)
        return;
    const DrawPoint origin = getParent()->getDrawPos();
    const float alpha = uiTheme::getEntranceAlpha();
    const auto& table = *controls_.table;
    const RectF title = movedBy(geometry.getTitle(), origin);
    uiTheme::drawLabel(uiFont::Face::Title, title.getHeight(), toPoint(title.left, title.top),
                       table.getItemText(*selection, 0), FontStyle::LEFT | FontStyle::TOP,
                       tok::toArgb(tok::withAlpha(tok::TEXT, alpha)));
    const RectF meta = movedBy(geometry.getMeta(), origin);
    const std::string facts = table.getItemText(*selection, 2) + " \xC2\xB7 "
                              + helpers::format(_("%1% maps"), table.getItemText(*selection, 3)) + " \xC2\xB7 "
                              + _("Difficulty") + " " + table.getItemText(*selection, 4);
    NormalFont->draw(toPoint(meta.left, (meta.top + meta.bottom) / 2.f), facts, FontStyle::LEFT | FontStyle::VCENTER,
                     tok::toArgb(tok::withAlpha(tok::TEXT_QUIET, alpha)));
    const RectF picture = movedBy(geometry.getPicture(), origin);
    uiSettingsPage::drawPlateFrame(geometry.getPage(), picture);
    if(controls_.getMapSelection())
        return;
    if(const glArchivItem_Bitmap* image = controls_.getImage(*selection))
        const_cast<glArchivItem_Bitmap*>(image)->drawFull(
          Rect(toPoint(picture.left, picture.top),
               Extent(static_cast<unsigned>(picture.getWidth()), static_cast<unsigned>(picture.getHeight()))));
}

void Page::drawMissions(const Geometry& geometry) const
{
    if(missions_.empty())
        return;
    const DrawPoint origin = getParent()->getDrawPos();
    const float alpha = uiTheme::getEntranceAlpha();
    const float scale = geometry.getScale();
    const float ox = static_cast<float>(origin.x);
    const float oy = static_cast<float>(origin.y);
    uiSettingsPage::drawHeading(geometry.getPage(), geometry.getRightLeft() + ox, geometry.getContentRight() + ox,
                                geometry.getMissionsTop() + oy, _("Missions"));
    const auto count = static_cast<unsigned>(missions_.size());
    for(unsigned i = 0; i < count; ++i)
    {
        const RectF rect = movedBy(geometry.getMission(i, count), origin);
        const bool isChosen = i == chosenMission_;
        const bool isHover = !isChosen && contains(geometry.getMission(i, count), mouse_);
        uiPainter::fillRoundRect(rect, 5.f * scale,
                                 isChosen ? tok::withAlpha(BRONZE_LIGHT, 0.16f * alpha) :
                                            tok::withAlpha(isHover ? tok::SURFACE_HOVER : tok::SURFACE, alpha));
        uiPainter::strokeRoundRect(rect, 5.f * scale, std::max(1.f, (isChosen ? 3.f : 2.5f) * scale),
                                   tok::withAlpha(isChosen ? BRONZE_LIGHT : tok::ORNAMENT_FAINT, alpha));
        const float middle = (rect.top + rect.bottom) / 2.f;
        uiTheme::drawLabel(uiFont::Face::Title, std::min(rect.getHeight() * 0.68f, 50.f * scale),
                           toPoint(rect.left + ROMAN_MIDDLE * scale, middle), toRoman(i + 1),
                           FontStyle::CENTER | FontStyle::VCENTER, tok::toArgb(tok::withAlpha(BRONZE_LIGHT, alpha)));
        const float divider = rect.left + 130.f * scale;
        uiPainter::fillRect(RectF(divider, rect.top + rect.getHeight() * 0.2f, divider + std::max(1.f, 2.f * scale),
                                  rect.bottom - rect.getHeight() * 0.2f),
                            tok::withAlpha(tok::ORNAMENT_FAINT, alpha));
        const float right = rect.right - 30.f * scale;
        const float fileWidth = static_cast<float>(NormalFont->getWidth(missions_[i].file)) * 0.8f;
        uiTable::drawFineText(*NormalFont, toPoint(rect.left + NAME_LEFT * scale, middle), missions_[i].name,
                              FontStyle::LEFT | FontStyle::VCENTER, tok::toArgb(tok::withAlpha(tok::TEXT, alpha)),
                              std::max(0.f, right - fileWidth - 20.f * scale - (rect.left + NAME_LEFT * scale)));
        uiTable::drawFineText(*NormalFont, toPoint(right, middle), missions_[i].file,
                              FontStyle::RIGHT | FontStyle::VCENTER,
                              tok::toArgb(tok::withAlpha(tok::TEXT_QUIET, alpha)), fileWidth + 4.f);
    }
}

} // namespace graphicsMod::uiCampaignPage
