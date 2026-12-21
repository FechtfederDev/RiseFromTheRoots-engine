// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewGoodsPanel.h"
#include "BuildingRegister.h"
#include "CollisionDetection.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "buildings/nobMilitary.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/GraphicsModSwitches.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewPanels.h"
#include "graphicsMod/farview/FarViewSidePanel.h"
#include "graphicsMod/ui/UiFont.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTheme.h"
#include "graphicsMod/ui/UiTokens.h"
#include "mygettext/mygettext.h"
#include "ogl/FontStyle.h"
#include "ogl/ITexture.h"
#include "ogl/glFont.h"
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include "gameData/ShieldConsts.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace graphicsMod::farView::goodsPanel {

namespace {
    namespace tok = uiTokens;
    /// Fields of goods side by side: six keep the window narrow beside the map of a screen of 1280 pixels and the
    /// longest category (the tools) in two rows
    constexpr int COLUMNS = 6;
    /// A field: the picture of the good (as large as a button of the window of the stock) over its amount
    constexpr Extent CELL_SIZE(38, 46);
    constexpr int PICTURE_SIZE = 26;
    /// Height of the line of the amount under the picture
    constexpr int AMOUNT_HEIGHT = 16;
    constexpr int HEADING_HEIGHT = 22;
    /// Free space inside the frame
    constexpr int PAD = 10;
    constexpr float HEADING_TEXT_SIZE = 14.f;
    constexpr float FRAME_RADIUS = 4.f;
    /// Space between the last goods and the controls of the depth, and above the buildings of the chain
    constexpr int SECTION_GAP = 4;
    /// A field of a control of the depth: wide enough for its number
    constexpr int DEPTH_BOX_WIDTH = 16;
    /// Free space between the fields of the first control and the name of the second
    constexpr int DEPTH_HALF_GAP = 6;
    /// Height of a row of the buildings of the chain, two fields side by side
    constexpr int CHAIN_ROW_HEIGHT = 17;
    constexpr int CHAIN_COLUMNS = 2;
    /// At most this many rows of the buildings of the chain, fewer where the screen is lower
    constexpr int CHAIN_MOST_ROWS = 6;
    constexpr float CHAIN_TEXT_SIZE = 12.f;
    /// The button of the window beside it: as high as the buttons of that window
    constexpr int BUTTON_HEIGHT = 24;
    /// Half the height of the chevron of that button and its distance from the right end of the button
    constexpr float CHEVRON_HALF = 5.f;
    constexpr float CHEVRON_INSET = 14.f;
    constexpr float CHEVRON_WIDTH = 1.5f;
    /// Width of the number before the name of a building of the chain
    constexpr int CHAIN_COUNT_WIDTH = 22;

    uiPainter::RectF toRect(const Rect& rect) { return uiPainter::toRectF(rect); }

    DrawPoint getCentre(const Rect& rect)
    {
        return DrawPoint(rect.left + static_cast<int>(rect.getSize().x) / 2,
                         rect.top + static_cast<int>(rect.getSize().y) / 2);
    }

    void drawHeading(const Heading& heading)
    {
        drawHeadingLine(heading.rect, goods::getCategoryName(heading.category),
                        goods::isCategoryChosen(heading.category));
    }

    void drawCell(const Cell& cell, const GamePlayer& player)
    {
        const uiPainter::RectF r = toRect(cell.rect).grown(-1.f);
        if(goods::isChosen(cell.good))
        {
            uiPainter::fillRoundRect(r, tok::RADIUS, tok::ACCENT_SOFT);
            uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, tok::ORNAMENT);
        }
        const Rect pictureBox(Position(getCentre(cell.rect).x - PICTURE_SIZE / 2, cell.rect.top + 2),
                              Extent(PICTURE_SIZE, PICTURE_SIZE));
        if(ITexture* texture = LOADER.getWareTex(convertShieldToNation(cell.good, player.nation)))
            drawPicture(*texture, pictureBox);
        const unsigned amount = getAmount(player, cell.good);
        const DrawPoint amountPos(getCentre(cell.rect).x, cell.rect.top + 2 + PICTURE_SIZE + AMOUNT_HEIGHT / 2);
        drawText(uiFont::Face::Text, AMOUNT_TEXT_SIZE, amountPos, std::to_string(amount),
                 FontStyle::CENTER | FontStyle::VCENTER, amount == 0 ? tok::BAD : tok::TEXT);
    }

    /// The types of buildings in the chains of the goods shown, computed again only when they or the depth change
    const std::vector<goods::ChainPlace>& getChainTypes()
    {
        static std::vector<GoodType> goodsOf;
        static goods::Depth depthOf;
        static std::vector<goods::ChainPlace> types;
        static bool isComputed = false;
        const std::vector<GoodType> shown = goods::getGoods();
        const goods::Depth depth = goods::getParams().depth;
        if(!isComputed || shown != goodsOf || !(depth == depthOf))
        {
            goodsOf = shown;
            depthOf = depth;
            types = goods::getChainTypes(shown, depth);
            isComputed = true;
        }
        return types;
    }

    void drawDepthLine(const Rect& line, const std::string& name)
    {
        const DrawPoint pos(line.left, getCentre(line).y);
        drawText(uiFont::Face::Text, AMOUNT_TEXT_SIZE, pos, name, FontStyle::LEFT | FontStyle::VCENTER, tok::TEXT);
    }

    void drawDepthBox(const DepthBox& box)
    {
        const goods::Depth depth = goods::getParams().depth;
        const bool isChosen = (box.isUp ? depth.up : depth.down) == box.links;
        const uiPainter::RectF r = toRect(box.rect).grown(-1.f);
        if(isChosen)
        {
            uiPainter::fillRoundRect(r, tok::RADIUS, tok::ACCENT_SOFT);
            uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, tok::ORNAMENT);
        } else
            uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, tok::LINE);
        drawText(uiFont::Face::Text, AMOUNT_TEXT_SIZE, getCentre(box.rect), std::to_string(box.links),
                 FontStyle::CENTER | FontStyle::VCENTER, isChosen ? tok::TEXT_SELECTED : tok::TEXT);
    }

    /// The button of the window beside it: a chevron points to where that window opens, back while it is open
    void drawSidePanelButton(const Rect& button)
    {
        const bool isOpen = sidePanel::isOpen();
        const bool isHovered = isPointInRect(VIDEODRIVER.getMousePos(), button);
        const uiPainter::RectF r = toRect(button);
        uiPainter::fillRoundRect(r, tok::RADIUS,
                                 isOpen ? tok::ACCENT_SOFT : (isHovered ? tok::SURFACE_HOVER : tok::SURFACE_RAISED));
        uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, isOpen || isHovered ? tok::ORNAMENT : tok::LINE);
        drawText(uiFont::Face::Text, BUTTON_TEXT_SIZE, getCentre(button), _("Transport and distribution"),
                 FontStyle::CENTER | FontStyle::VCENTER, isOpen ? tok::TEXT_SELECTED : tok::TEXT);
        const float tip = r.right - CHEVRON_INSET + (isOpen ? -CHEVRON_HALF : CHEVRON_HALF) / 2.f;
        const float back = r.right - CHEVRON_INSET - (isOpen ? -CHEVRON_HALF : CHEVRON_HALF) / 2.f;
        const float cy = (r.top + r.bottom) / 2.f;
        uiPainter::line(back, cy - CHEVRON_HALF, tip, cy, CHEVRON_WIDTH, tok::ORNAMENT);
        uiPainter::line(tip, cy, back, cy + CHEVRON_HALF, CHEVRON_WIDTH, tok::ORNAMENT);
    }

    /// The buildings of the chain, each with its number in the own land in the colour of its role; the last field
    /// tells how many more there are where they do not all fit
    void drawChain(const Layout& layout, const GamePlayer& player)
    {
        const std::vector<goods::ChainPlace>& types = getChainTypes();
        if(layout.chainCells.empty() || goods::getGoods().empty())
            return;
        drawHeadingLine(layout.chainHeading, _("Buildings of the chain"), false);
        const size_t numCells = layout.chainCells.size();
        for(size_t i = 0; i < std::min(numCells, types.size()); ++i)
        {
            const Rect& rect = layout.chainCells[i].rect;
            const int centreY = getCentre(rect).y;
            if(i + 1 == numCells && types.size() > numCells)
            {
                drawText(uiFont::Face::Text, CHAIN_TEXT_SIZE, DrawPoint(rect.left, centreY),
                         "+" + std::to_string(types.size() - i), FontStyle::LEFT | FontStyle::VCENTER, tok::TEXT);
                break;
            }
            const unsigned count = getChainCount(player, types[i].type);
            drawText(uiFont::Face::Text, CHAIN_TEXT_SIZE, DrawPoint(rect.left + CHAIN_COUNT_WIDTH - 4, centreY),
                     std::to_string(count), FontStyle::RIGHT | FontStyle::VCENTER, count == 0 ? tok::BAD : tok::TEXT);
            const unsigned color = goods::getRoleColor(types[i].role);
            const tok::Rgba roleColor((color >> 16u) & 0xFFu, (color >> 8u) & 0xFFu, color & 0xFFu, 0xFF);
            drawText(uiFont::Face::Text, CHAIN_TEXT_SIZE, DrawPoint(rect.left + CHAIN_COUNT_WIDTH, centreY),
                     _(BUILDING_NAMES[types[i].type]), FontStyle::LEFT | FontStyle::VCENTER, roleColor);
        }
    }
} // namespace

void drawText(const uiFont::Face face, const float size, const DrawPoint& pos, const std::string& text,
              const FontStyle style, const uiTokens::Rgba color)
{
    if(!uiTheme::drawLabel(face, size, pos, text, style, tok::toArgb(color)))
        SmallFont->draw(pos, text, style, tok::toArgb(color));
}

void drawPicture(ITexture& texture, const Rect& box)
{
    const Extent size = texture.getSize();
    if(size.x == 0 || size.y == 0)
        return;
    const unsigned factor = std::max(1u, std::min(box.getSize().x / size.x, box.getSize().y / size.y));
    const Extent drawn = size * factor;
    const Position pos = getCentre(box) - Position(drawn / 2u) + texture.getOrigin();
    texture.draw(Rect(pos, drawn), Rect(Position(0, 0), size));
}

void drawFrame(const Rect& frame)
{
    const uiPainter::RectF r = toRect(frame);
    uiPainter::dropShadow(r, FRAME_RADIUS, tok::SHADOW_OFFSET, tok::SHADOW_BLUR, tok::SHADOW);
    if(!uiTheme::drawWindowBackground(frame))
        uiPainter::fillRoundRect(r, FRAME_RADIUS, tok::withAlpha(tok::SURFACE, 0.94f));
    uiPainter::strokeRoundRect(r, FRAME_RADIUS, tok::LINE_WIDTH, tok::ORNAMENT_FAINT);
}

void drawHeadingLine(const Rect& rect, const std::string& name, const bool isChosen)
{
    const std::string caption = uiFont::encode(uiFont::toUpper(uiFont::decode(name)));
    const DrawPoint pos(rect.left, getCentre(rect).y);
    drawText(uiFont::Face::Title, HEADING_TEXT_SIZE, pos, caption, FontStyle::LEFT | FontStyle::VCENTER,
             isChosen ? tok::TEXT_SELECTED : tok::TEXT_TITLE);
    const uiPainter::RectF r = toRect(rect);
    uiPainter::line(r.left, r.bottom - 1.f, r.right, r.bottom - 1.f, tok::LINE_WIDTH,
                    isChosen ? tok::ORNAMENT : tok::LINE);
}

int getCentreY(const Rect& rect)
{
    return rect.top + static_cast<int>(rect.getSize().y) / 2;
}

Layout getLayout(const Extent& screenSize)
{
    Layout layout;
    const int width = 2 * PAD + COLUMNS * static_cast<int>(CELL_SIZE.x);
    // (laid out from the origin, then moved to its place)
    int y = PAD;
    for(unsigned i = 0; i < goods::NUM_CATEGORIES; ++i)
    {
        const auto category = static_cast<goods::Category>(i);
        layout.headings.push_back(Heading{Rect(Position(PAD, y), Extent(width - 2 * PAD, HEADING_HEIGHT)), category});
        y += HEADING_HEIGHT;
        int column = 0;
        for(const GoodType good : goods::getGoodsOf(category))
        {
            if(column == COLUMNS)
            {
                column = 0;
                y += static_cast<int>(CELL_SIZE.y);
            }
            layout.cells.push_back(
              Cell{Rect(Position(PAD + column * static_cast<int>(CELL_SIZE.x), y), CELL_SIZE), good});
            ++column;
        }
        y += static_cast<int>(CELL_SIZE.y);
    }
    const int innerWidth = width - 2 * PAD;
    y += SECTION_GAP;
    // (both controls in one row, each in its half: the name at the left, the fields at the right)
    const int halfWidth = innerWidth / 2;
    for(const bool isUp : {true, false})
    {
        const int halfLeft = PAD + (isUp ? 0 : halfWidth);
        Rect& line = isUp ? layout.upLine : layout.downLine;
        line = Rect(Position(halfLeft, y), Extent(halfWidth, HEADING_HEIGHT));
        for(unsigned links = 0; links <= goods::MAX_DEPTH; ++links)
        {
            const int boxLeft = halfLeft + halfWidth - static_cast<int>(goods::MAX_DEPTH + 1 - links) * DEPTH_BOX_WIDTH
                                - (isUp ? DEPTH_HALF_GAP : 0);
            layout.depthBoxes.push_back(
              DepthBox{Rect(Position(boxLeft, y + 1), Extent(DEPTH_BOX_WIDTH, HEADING_HEIGHT - 2)), isUp, links});
        }
    }
    y += HEADING_HEIGHT + SECTION_GAP;
    layout.sidePanelButton = Rect(Position(PAD, y), Extent(innerWidth, BUTTON_HEIGHT));
    y += BUTTON_HEIGHT;
    // (as many rows of the buildings of the chain as the screen has room for below the rest, none on a low screen)
    const int roomRows =
      (static_cast<int>(screenSize.y) - 2 * panels::SCREEN_MARGIN - (y + SECTION_GAP + HEADING_HEIGHT + PAD))
      / CHAIN_ROW_HEIGHT;
    const int rows = std::clamp(roomRows, 0, CHAIN_MOST_ROWS);
    if(rows > 0)
    {
        layout.chainHeading = Rect(Position(PAD, y + SECTION_GAP), Extent(innerWidth, HEADING_HEIGHT));
        y += SECTION_GAP + HEADING_HEIGHT;
    }
    const int cellWidth = innerWidth / CHAIN_COLUMNS;
    for(int row = 0; row < rows; ++row)
    {
        for(int column = 0; column < CHAIN_COLUMNS; ++column)
            layout.chainCells.push_back(
              ChainCell{Rect(Position(PAD + column * cellWidth, y), Extent(cellWidth, CHAIN_ROW_HEIGHT))});
        y += CHAIN_ROW_HEIGHT;
    }
    const int height = y + PAD;
    layout.frame = panels::getFrame(screenSize, Extent(width, height));
    const Position offset = layout.frame.getOrigin();
    for(Heading& heading : layout.headings)
        heading.rect.move(offset);
    for(Cell& cell : layout.cells)
        cell.rect.move(offset);
    for(DepthBox& box : layout.depthBoxes)
        box.rect.move(offset);
    for(ChainCell& cell : layout.chainCells)
        cell.rect.move(offset);
    for(Rect* rect : {&layout.upLine, &layout.downLine, &layout.sidePanelButton, &layout.chainHeading})
        rect->move(offset);
    return layout;
}

Hit getHit(const Layout& layout, const Position& pos)
{
    if(!isPointInRect(pos, layout.frame))
        return Hit{};
    for(const Heading& heading : layout.headings)
    {
        if(isPointInRect(pos, heading.rect))
            return Hit{true, std::nullopt, heading.category, std::nullopt};
    }
    for(const Cell& cell : layout.cells)
    {
        if(isPointInRect(pos, cell.rect))
            return Hit{true, cell.good, std::nullopt, std::nullopt};
    }
    for(const DepthBox& box : layout.depthBoxes)
    {
        if(isPointInRect(pos, box.rect))
            return Hit{true, std::nullopt, std::nullopt, box};
    }
    if(isPointInRect(pos, layout.sidePanelButton))
        return Hit{true, std::nullopt, std::nullopt, std::nullopt, true};
    return Hit{true, std::nullopt, std::nullopt, std::nullopt};
}

bool isShown()
{
    return isEnabled() && sitesShown() && showsGoodsPlan();
}

unsigned getAmount(const GamePlayer& player, const GoodType good)
{
    return player.getInventory()[convertShields(good)];
}

unsigned getChainCount(const GamePlayer& player, const BuildingType type)
{
    const BuildingRegister& buildings = player.getBuildingRegister();
    if(!BuildingProperties::isMilitary(type))
        return buildings.getBuildingNums().buildings[type];
    const auto& military = buildings.getMilitaryBuildings();
    return static_cast<unsigned>(std::ranges::count_if(military, [type](const nobMilitary* building) {
        return building->getBuildingType() == type
               && goods::takesCoins(building->isGoldDisabledVirtual(), building->getNumCoins());
    }));
}

void draw(const GamePlayer& player)
{
    if(!isShown())
        return;
    const Layout layout = getLayout(VIDEODRIVER.getRenderSize());
    drawFrame(layout.frame);
    for(const Heading& heading : layout.headings)
        drawHeading(heading);
    for(const Cell& cell : layout.cells)
        drawCell(cell, player);
    drawDepthLine(layout.upLine, _("Before"));
    drawDepthLine(layout.downLine, _("After"));
    for(const DepthBox& box : layout.depthBoxes)
        drawDepthBox(box);
    drawSidePanelButton(layout.sidePanelButton);
    drawChain(layout, player);
}

bool onClick(const Position& pos)
{
    if(!isShown())
        return false;
    const Layout layout = getLayout(VIDEODRIVER.getRenderSize());
    const Hit hit = getHit(layout, pos);
    if(hit.good)
        goods::toggleGood(*hit.good);
    else if(hit.category)
        goods::toggleCategory(*hit.category);
    else if(hit.depth)
    {
        const reg::Key key = hit.depth->isUp ? reg::Key::far_view_goods_up : reg::Key::far_view_goods_down;
        switches::setByKey(reg::entry(key).key, static_cast<int>(hit.depth->links));
    } else if(hit.isSidePanelButton)
        sidePanel::setOpen(!sidePanel::isOpen());
    return hit.isInside;
}

} // namespace graphicsMod::farView::goodsPanel
