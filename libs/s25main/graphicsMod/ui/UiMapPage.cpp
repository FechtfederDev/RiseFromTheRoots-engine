// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "UiMapPage.h"
#include "Loader.h"
#include "RTTR_Assert.h"
#include "UiFont.h"
#include "UiMenuTreeControls.h"
#include "UiTable.h"
#include "UiTheme.h"
#include "UiTokens.h"
#include "controls/ctrlBaseText.h"
#include "controls/ctrlButton.h"
#include "controls/ctrlOptionGroup.h"
#include "controls/ctrlPreviewMinimap.h"
#include "controls/ctrlTable.h"
#include "controls/ctrlText.h"
#include "helpers/EnumRange.h"
#include "helpers/format.hpp"
#include "ogl/FontStyle.h"
#include "ogl/glFont.h"
#include "gameData/MaxPlayers.h"
#include <boost/filesystem/path.hpp>
#include <algorithm>
#include <cmath>
#include <mygettext/mygettext.h>
#include <optional>

namespace graphicsMod::uiMapPage {

namespace {
    namespace tok = uiTokens;
    namespace bfs = boost::filesystem;
    using uiPainter::RectF;
    using namespace uiSettingsPage::design;

    /// The design on its canvas of 3840 x 2160 pixels: the categories at the left of the content, the table beside
    /// them, the preview at the right; the heading of a part is HEADING_HEIGHT high
    constexpr float CATEGORIES_WIDTH = 520.f;
    constexpr float CATEGORIES_TOP = 92.f;
    constexpr float ENTRY_HEIGHT = 66.f;
    constexpr float ENTRY_GAP = 14.f;
    constexpr float TABLE_LEFT = 610.f;
    constexpr float TABLE_WIDTH = 1760.f;
    constexpr float TABLE_BOTTOM = 1580.f;
    constexpr float COUNT_GAP = 40.f;
    /// The symbols to switch the view: squares a little higher than the line of the heading
    constexpr float VIEW_SYMBOL_SIZE = 64.f;
    constexpr float PREVIEW_LEFT = 2470.f;
    constexpr float PREVIEW_TOP = 110.f;
    constexpr float MAP_NAME_GAP = 44.f;
    constexpr float FACT_HEIGHT = 56.f;
    constexpr float FACT_GAP = 12.f;
    /// Buttons below: left and right edge from the left of the table and of the preview
    constexpr helpers::EnumArray<std::pair<float, float>, Button> BUTTONS = {{{TABLE_LEFT, TABLE_LEFT + 520.f},
                                                                              {TABLE_LEFT + 540.f, TABLE_LEFT + 640.f},
                                                                              {TABLE_LEFT + 700.f, TABLE_LEFT + 1180.f},
                                                                              {PREVIEW_LEFT, PREVIEW_LEFT + 350.f},
                                                                              {PREVIEW_LEFT + 380.f, CONTENT_WIDTH}}};
    constexpr helpers::EnumArray<uiMenuTree::Symbol, Button> BUTTON_SYMBOLS = {
      uiMenuTree::Symbol::Dice, uiMenuTree::Symbol::Gear, uiMenuTree::Symbol::Scroll, uiMenuTree::Symbol::Back,
      uiMenuTree::Symbol::Forward};
    /// The chosen category: a bronze bar at its left
    constexpr float CHOSEN_BAR_WIDTH = 6.f;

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
} // namespace

bool isShown()
{
    return uiSettingsPage::isShown();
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

float Geometry::getHeadingHeight() const
{
    return page_.getHeadingHeight();
}

float Geometry::getCategoriesRight() const
{
    return getContentLeft() + CATEGORIES_WIDTH * getScale();
}

float Geometry::getEntryHeight() const
{
    return std::max(ENTRY_HEIGHT * getScale(), CONTROL_LINES * lineHeight_);
}

RectF Geometry::getCategory(const unsigned index) const
{
    const float pitch = getEntryHeight() + ENTRY_GAP * getScale();
    const float top = getSectionTop() + CATEGORIES_TOP * getScale() + static_cast<float>(index) * pitch;
    return RectF(getContentLeft(), top, getCategoriesRight(), top + getEntryHeight());
}

RectF Geometry::getTable() const
{
    const float left = getContentLeft() + TABLE_LEFT * getScale();
    // The line with the number of maps stays above the buttons
    const float bottom = std::min(page_.toY(TABLE_BOTTOM), getButton(Button::RandomMap).top - 2.f * lineHeight_);
    return RectF(left, getSectionTop() + getHeadingHeight(), left + TABLE_WIDTH * getScale(), bottom);
}

RectF Geometry::getViewSymbols() const
{
    const float size = std::max(VIEW_SYMBOL_SIZE * getScale(), CONTROL_LINES * lineHeight_);
    const float right = getContentLeft() + (TABLE_LEFT + TABLE_WIDTH) * getScale();
    const float middle = getSectionTop() + getHeadingHeight() / 2.f;
    return RectF(right - 2.f * size, middle - size / 2.f, right, middle + size / 2.f);
}

float Geometry::getCountMiddle() const
{
    return getTable().bottom + std::max(COUNT_GAP * getScale(), lineHeight_);
}

float Geometry::getPreviewLeft() const
{
    return getContentLeft() + PREVIEW_LEFT * getScale();
}

RectF Geometry::getPreview() const
{
    const float top = getSectionTop() + PREVIEW_TOP * getScale();
    const float width = getContentRight() - getPreviewLeft();
    return RectF(getPreviewLeft(), top, getContentRight(), top + width * MAP_PREVIEW_ASPECT);
}

float Geometry::getMapNameSize() const
{
    return std::max(MAP_NAME_HEIGHT * getScale(), MAP_NAME_LINES * lineHeight_);
}

float Geometry::getMapNameTop() const
{
    return getPreview().bottom + MAP_NAME_GAP * getScale();
}

float Geometry::getFactHeight() const
{
    return std::max(FACT_HEIGHT * getScale(), FACT_LINES * lineHeight_);
}

float Geometry::getFactTop(const unsigned index) const
{
    return getMapNameTop() + getMapNameSize() + FACT_GAP * getScale() + static_cast<float>(index) * getFactHeight();
}

float Geometry::getButtonHeight() const
{
    return std::max(BUTTON_HEIGHT * getScale(), CONTROL_LINES * lineHeight_);
}

RectF Geometry::getButton(const Button button) const
{
    const float top = page_.toY(BUTTON_TOP);
    const auto& [left, right] = BUTTONS[button];
    const float x = getContentLeft();
    return RectF(x + left * getScale(), top, x + right * getScale(), top + getButtonHeight());
}

float Geometry::getStartMarkSize() const
{
    return uiMenuTree::getStartMarkSize(getScale(), lineHeight_);
}

float Geometry::getBottom() const
{
    return getButton(Button::RandomMap).bottom;
}

Page::Page(Window* parent, const unsigned id, Controls controls)
    : Window(parent, id, DrawPoint(0, 0)), controls_(std::move(controls)), placements_(*parent)
{
    RTTR_Assert(controls_.title && controls_.categories && controls_.table && controls_.preview);
    RTTR_Assert(controls_.mapName && controls_.mapFile && controls_.getFacts);
    gallery_ = parent->addCtrl(
      std::make_unique<uiMapGallery::Gallery>(parent, id + 1u, *controls_.table, controls_.galleryColumns));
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

const std::string& Page::getOriginalText(const Window& control) const
{
    const auto* text = dynamic_cast<const ctrlBaseText*>(&control);
    RTTR_Assert(text);
    const std::string* saved = placements_.getSavedText(*text);
    return saved ? *saved : text->getText();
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
    if(isPlaced_ && size == placedSize_)
    {
        gallery_->place(geometry.getTable(), geometry.getViewSymbols());
        return;
    }
    restore();
    placements_.save(*controls_.title);
    controls_.title->setVisible(false);
    // The page draws the texts of the categories after their symbols and those of the buttons below
    const std::vector<ctrlButton*> categories = controls_.categories->getCtrls<ctrlButton>();
    for(unsigned i = 0; i < categories.size(); ++i)
    {
        placements_.setPlace(*categories[i], geometry.getCategory(i));
        if(auto* text = dynamic_cast<ctrlBaseText*>(categories[i]))
            placements_.setText(*categories[i], *text, "");
    }
    placements_.setPlace(*controls_.table, geometry.getTable());
    placements_.setPlace(*controls_.preview, geometry.getPreview());
    if(auto* preview = dynamic_cast<ctrlPreviewMinimap*>(controls_.preview))
        preview->setStartPositionsShown(false);
    for(ctrlText* text : {controls_.mapName, controls_.mapFile})
    {
        placements_.save(*text);
        text->setVisible(false);
    }
    for(const auto button : helpers::enumRange<Button>())
    {
        Window& control = *controls_.buttons[button];
        placements_.setPlace(control, geometry.getButton(button));
        if(auto* text = dynamic_cast<ctrlBaseText*>(&control))
            placements_.setText(control, *text, "");
    }
    gallery_->place(geometry.getTable(), geometry.getViewSymbols());
    placedSize_ = size;
    isPlaced_ = true;
}

void Page::restore()
{
    if(!isPlaced_)
        return;
    gallery_->hide();
    placements_.restore();
    if(auto* preview = dynamic_cast<ctrlPreviewMinimap*>(controls_.preview))
        preview->setStartPositionsShown(true);
    isPlaced_ = false;
}

void Page::drawImpl()
{
    if(!isPlaced_ || !NormalFont)
        return;
    const Geometry geometry = getGeometry();
    const DrawPoint origin = getParent()->getDrawPos();
    const RectF visible = uiMenuTree::getVisible(getParent()->getSize());
    // The page names itself, as RttR names it "Selection of maps"
    uiSettingsPage::drawTitle(geometry.getPage(), origin, _("Map selection"));
    drawCategories(geometry);
    drawPreview(geometry);
    for(const auto button : helpers::enumRange<Button>())
    {
        const Window& control = *controls_.buttons[button];
        uiSettingsPage::drawSymbolButton(geometry.getPage(), visible, control, BUTTON_SYMBOLS[button],
                                         getOriginalText(control));
    }
    uiSettingsPage::drawTreeFooter(*getParent());
}

void Page::drawCategories(const Geometry& geometry) const
{
    const DrawPoint origin = getParent()->getDrawPos();
    const RectF visible = uiMenuTree::getVisible(getParent()->getSize());
    const float alpha = uiTheme::getEntranceAlpha();
    const float ox = static_cast<float>(origin.x);
    const float oy = static_cast<float>(origin.y);
    uiSettingsPage::drawHeading(geometry.getPage(), geometry.getContentLeft() + ox, geometry.getCategoriesRight() + ox,
                                geometry.getSectionTop() + oy, _("Category"));
    const RectF symbols = geometry.getViewSymbols();
    uiSettingsPage::drawHeading(geometry.getPage(), geometry.getTable().left + ox,
                                symbols.left - uiSettingsPage::design::LABEL_GAP * geometry.getScale() + ox,
                                geometry.getSectionTop() + oy, _("Maps"));
    const std::vector<ctrlButton*> categories = controls_.categories->getCtrls<ctrlButton>();
    const unsigned chosen = controls_.categories->getSelection();
    for(unsigned i = 0; i < categories.size(); ++i)
    {
        const uiMenuTree::Symbol symbol =
          i < controls_.categorySymbols.size() ? controls_.categorySymbols[i] : uiMenuTree::Symbol::Map;
        uiSettingsPage::drawSymbolButton(geometry.getPage(), visible, *categories[i], symbol,
                                         getOriginalText(*categories[i]));
        if(i != chosen)
            continue;
        const RectF rect = uiPainter::toRectF(categories[i]->getDrawRect());
        uiPainter::fillRect(
          uiPainter::snap(RectF(rect.left, rect.top, rect.left + CHOSEN_BAR_WIDTH * geometry.getScale(), rect.bottom),
                          uiPainter::getScale()),
          tok::withAlpha(BRONZE_LIGHT, alpha));
    }
    // The number of maps in the chosen category below the table
    if(chosen < categories.size())
    {
        const std::string count = helpers::format(_("%1% maps in \"%2%\""), controls_.table->getNumRows(),
                                                  getOriginalText(*categories[chosen]));
        NormalFont->draw(toPoint(geometry.getTable().left + ox, geometry.getCountMiddle() + oy), count,
                         FontStyle::LEFT | FontStyle::VCENTER, tok::toArgb(tok::withAlpha(tok::TEXT_QUIET, alpha)));
    }
}

void Page::drawPreview(const Geometry& geometry) const
{
    const DrawPoint origin = getParent()->getDrawPos();
    const float alpha = uiTheme::getEntranceAlpha();
    const float ox = static_cast<float>(origin.x);
    const float oy = static_cast<float>(origin.y);
    const float left = geometry.getPreviewLeft() + ox;
    const float right = geometry.getContentRight() + ox;
    uiSettingsPage::drawHeading(geometry.getPage(), left, right, geometry.getSectionTop() + oy, _("Preview"));
    // The frame around the drawn map, else around its place
    const auto* minimap = dynamic_cast<const ctrlMinimap*>(controls_.preview);
    const bool hasMap = !controls_.mapName->getText().empty() && minimap;
    uiSettingsPage::drawPlateFrame(geometry.getPage(), hasMap ? uiPainter::toRectF(minimap->getMapDrawArea()) :
                                                                movedBy(geometry.getPreview(), origin));
    if(!hasMap)
        return;
    drawStarts(geometry);
    uiTheme::drawLabel(uiFont::Face::Title, geometry.getMapNameSize(), toPoint(left, geometry.getMapNameTop() + oy),
                       controls_.mapName->getText(), FontStyle::LEFT | FontStyle::TOP,
                       tok::toArgb(tok::withAlpha(tok::TEXT, alpha)));
    drawFacts(controls_.getFacts(), left, right, geometry.getFactTop(0) + oy, geometry.getFactHeight(),
              uiSettingsPage::design::LABEL_GAP * geometry.getScale());
}

void Page::drawStarts(const Geometry& geometry) const
{
    const auto* preview = dynamic_cast<const ctrlPreviewMinimap*>(controls_.preview);
    if(!preview)
        return;
    const RectF visible = uiMenuTree::getVisible(getParent()->getSize());
    for(unsigned player = 0; player < MAX_PLAYERS; ++player)
    {
        // The nations are chosen on the next page: the sign of the Romans, the first choice there, for all
        if(const std::optional<DrawPoint> start = preview->getStartPosition(player))
            uiMenuTree::drawStartMark(uiMenuTree::Symbol::Romans, visible, static_cast<float>(start->x),
                                      static_cast<float>(start->y), preview->getPlayerColor(player),
                                      uiTheme::getEntranceAlpha(), geometry.getStartMarkSize());
    }
}

void drawFacts(const std::vector<std::pair<std::string, std::string>>& facts, const float left, const float right,
               const float top, const float lineHeight, const float labelGap)
{
    if(!NormalFont)
        return;
    const float alpha = uiTheme::getEntranceAlpha();
    // The values in a column right of the longest name
    float labelWidth = 0.f;
    for(const auto& fact : facts)
        labelWidth = std::max(labelWidth, static_cast<float>(NormalFont->getWidth(fact.first)));
    const float valueLeft = left + labelWidth + labelGap;
    const float room = std::max(0.f, right - valueLeft);
    unsigned line = 0;
    for(const auto& [name, value] : facts)
    {
        const float middle = top + (static_cast<float>(line) + 0.5f) * lineHeight;
        NormalFont->draw(toPoint(left, middle), name, FontStyle::LEFT | FontStyle::VCENTER,
                         tok::toArgb(tok::withAlpha(tok::TEXT_QUIET, alpha)));
        // A path too long for its line goes on in the next one after its folder
        const size_t slash = value.rfind('/');
        const bool isWrapped = static_cast<float>(NormalFont->getWidth(value)) > room && slash != std::string::npos;
        const unsigned color = tok::toArgb(tok::withAlpha(tok::TEXT, alpha));
        uiTable::drawFineText(*NormalFont, toPoint(valueLeft, middle), isWrapped ? value.substr(0, slash + 1) : value,
                              FontStyle::LEFT | FontStyle::VCENTER, color, room);
        ++line;
        if(isWrapped)
        {
            uiTable::drawFineText(*NormalFont, toPoint(valueLeft, middle + lineHeight), value.substr(slash + 1),
                                  FontStyle::LEFT | FontStyle::VCENTER, color, room);
            ++line;
        }
    }
}

std::string getShownPath(const std::string& path, const std::string& gameFolder, const std::string& userFolder)
{
    const bfs::path file(path);
    for(const auto& [folder, prefix] : {std::pair<bfs::path, bfs::path>(gameFolder, bfs::path()),
                                        std::pair<bfs::path, bfs::path>(userFolder, bfs::path(userFolder).filename())})
    {
        if(folder.empty())
            continue;
        const bfs::path relative = file.lexically_relative(folder);
        if(!relative.empty() && *relative.begin() != "..")
            return (prefix / relative).generic_string();
    }
    return file.generic_string();
}

} // namespace graphicsMod::uiMapPage
