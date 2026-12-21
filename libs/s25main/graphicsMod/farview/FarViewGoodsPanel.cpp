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
#include "graphicsMod/farview/FarViewTransportOrder.h"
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
    /// At least between the window and each edge of the screen: the border of the game screen (12 pixels) and 16
    /// free of it, so the window floats
    constexpr int SCREEN_MARGIN = 28;
    constexpr float HEADING_TEXT_SIZE = 14.f;
    constexpr float AMOUNT_TEXT_SIZE = 13.f;
    constexpr float FRAME_RADIUS = 4.f;
    /// Space between the last goods and the line of the transport order
    constexpr int ORDER_LINE_GAP = 4;
    /// Half the size of the arrow at the end of the line of the transport order
    constexpr float ORDER_ARROW_SIZE = 4.f;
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

    /// The line of the transport order with an arrow at its end that points to the list: out while it is closed, back
    /// while it is open
    void drawOrderLine(const Rect& rect)
    {
        const bool isOpen = transportOrder::isOpen();
        drawHeadingLine(rect, _("Transport order"), isOpen);
        const uiPainter::RectF r = toRect(rect);
        const float centreY = (r.top + r.bottom) / 2.f;
        const float tipX = r.right - (isOpen ? 2.f * ORDER_ARROW_SIZE : 0.f);
        const float backX = r.right - (isOpen ? 0.f : 2.f * ORDER_ARROW_SIZE);
        const tok::Rgba color = isOpen ? tok::ORNAMENT : tok::TEXT_TITLE;
        uiPainter::line(backX, centreY - ORDER_ARROW_SIZE, tipX, centreY, tok::LINE_WIDTH * 2.f, color);
        uiPainter::line(tipX, centreY, backX, centreY + ORDER_ARROW_SIZE, tok::LINE_WIDTH * 2.f, color);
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

Layout getLayout(const Extent& screenSize)
{
    Layout layout;
    const int width = 2 * PAD + COLUMNS * static_cast<int>(CELL_SIZE.x);
    const int left = SCREEN_MARGIN;
    int y = PAD;
    for(unsigned i = 0; i < goods::NUM_CATEGORIES; ++i)
    {
        const auto category = static_cast<goods::Category>(i);
        layout.headings.push_back(
          Heading{Rect(Position(left + PAD, y), Extent(width - 2 * PAD, HEADING_HEIGHT)), category});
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
              Cell{Rect(Position(left + PAD + column * static_cast<int>(CELL_SIZE.x), y), CELL_SIZE), good});
            ++column;
        }
        y += static_cast<int>(CELL_SIZE.y);
    }
    const int innerWidth = width - 2 * PAD;
    layout.orderLine = Rect(Position(left + PAD, y + ORDER_LINE_GAP), Extent(innerWidth, HEADING_HEIGHT));
    y += ORDER_LINE_GAP + HEADING_HEIGHT;
    // (both controls in one row, each in its half: the name at the left, the fields at the right)
    const int halfWidth = innerWidth / 2;
    for(const bool isUp : {true, false})
    {
        const int halfLeft = left + PAD + (isUp ? 0 : halfWidth);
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
    y += HEADING_HEIGHT;
    // (as many rows of the buildings of the chain as the screen has room for below the rest, none on a low screen)
    const int roomRows =
      (static_cast<int>(screenSize.y) - 2 * SCREEN_MARGIN - (y + ORDER_LINE_GAP + HEADING_HEIGHT + PAD))
      / CHAIN_ROW_HEIGHT;
    const int rows = std::clamp(roomRows, 0, CHAIN_MOST_ROWS);
    if(rows > 0)
    {
        layout.chainHeading = Rect(Position(left + PAD, y + ORDER_LINE_GAP), Extent(innerWidth, HEADING_HEIGHT));
        y += ORDER_LINE_GAP + HEADING_HEIGHT;
    }
    const int cellWidth = innerWidth / CHAIN_COLUMNS;
    for(int row = 0; row < rows; ++row)
    {
        for(int column = 0; column < CHAIN_COLUMNS; ++column)
            layout.chainCells.push_back(
              ChainCell{Rect(Position(left + PAD + column * cellWidth, y), Extent(cellWidth, CHAIN_ROW_HEIGHT))});
        y += CHAIN_ROW_HEIGHT;
    }
    const int height = y + PAD;
    const int top = std::max(SCREEN_MARGIN, (static_cast<int>(screenSize.y) - height) / 2);
    layout.frame = Rect(Position(left, top), Extent(width, height));
    const Position down(0, top);
    for(Heading& heading : layout.headings)
        heading.rect.move(down);
    for(Cell& cell : layout.cells)
        cell.rect.move(down);
    for(DepthBox& box : layout.depthBoxes)
        box.rect.move(down);
    for(ChainCell& cell : layout.chainCells)
        cell.rect.move(down);
    for(Rect* rect : {&layout.orderLine, &layout.upLine, &layout.downLine, &layout.chainHeading})
        rect->move(down);
    return layout;
}

Hit getHit(const Layout& layout, const Position& pos)
{
    if(!isPointInRect(pos, layout.frame))
        return Hit{};
    for(const Heading& heading : layout.headings)
    {
        if(isPointInRect(pos, heading.rect))
            return Hit{true, std::nullopt, heading.category};
    }
    for(const Cell& cell : layout.cells)
    {
        if(isPointInRect(pos, cell.rect))
            return Hit{true, cell.good, std::nullopt};
    }
    if(isPointInRect(pos, layout.orderLine))
        return Hit{true, std::nullopt, std::nullopt, true};
    for(const DepthBox& box : layout.depthBoxes)
    {
        if(isPointInRect(pos, box.rect))
            return Hit{true, std::nullopt, std::nullopt, false, box};
    }
    return Hit{true, std::nullopt, std::nullopt};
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
    drawOrderLine(layout.orderLine);
    drawDepthLine(layout.upLine, _("Before"));
    drawDepthLine(layout.downLine, _("After"));
    for(const DepthBox& box : layout.depthBoxes)
        drawDepthBox(box);
    drawChain(layout, player);
    transportOrder::draw(player, layout.frame);
}

bool onClick(const Position& pos, const GamePlayer& player)
{
    if(!isShown())
        return false;
    const Layout layout = getLayout(VIDEODRIVER.getRenderSize());
    if(transportOrder::onLeftDown(pos, player, layout.frame))
        return true;
    const Hit hit = getHit(layout, pos);
    if(hit.good)
        goods::toggleGood(*hit.good);
    else if(hit.category)
        goods::toggleCategory(*hit.category);
    else if(hit.isOrderLine)
        transportOrder::toggle();
    else if(hit.depth)
    {
        const reg::Key key = hit.depth->isUp ? reg::Key::far_view_goods_up : reg::Key::far_view_goods_down;
        switches::setByKey(reg::entry(key).key, static_cast<int>(hit.depth->links));
    }
    return hit.isInside;
}

bool onMouseMove(const Position& pos, const GamePlayer& player)
{
    return isShown() && transportOrder::onMouseMove(pos, player, getLayout(VIDEODRIVER.getRenderSize()).frame);
}

bool onLeftUp(const Position& pos, const GamePlayer& player)
{
    return isShown() && transportOrder::onLeftUp(pos, player, getLayout(VIDEODRIVER.getRenderSize()).frame);
}

} // namespace graphicsMod::farView::goodsPanel
