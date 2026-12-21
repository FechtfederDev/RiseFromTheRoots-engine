// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewGoodsPanel.h"
#include "CollisionDetection.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "drivers/VideoDriverWrapper.h"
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

    uiPainter::RectF toRect(const Rect& rect) { return uiPainter::toRectF(rect); }

    DrawPoint getCentre(const Rect& rect)
    {
        return DrawPoint(rect.left + static_cast<int>(rect.getSize().x) / 2,
                         rect.top + static_cast<int>(rect.getSize().y) / 2);
    }

    void drawHeading(const Heading& heading)
    {
        drawHeadingLine(heading.rect, goods::getCategoryName(heading.category),
                        goods::getChosenCategory() == heading.category);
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
    layout.orderLine = Rect(Position(left + PAD, y + ORDER_LINE_GAP), Extent(width - 2 * PAD, HEADING_HEIGHT));
    y += ORDER_LINE_GAP + HEADING_HEIGHT;
    const int height = y + PAD;
    const int top = std::max(SCREEN_MARGIN, (static_cast<int>(screenSize.y) - height) / 2);
    layout.frame = Rect(Position(left, top), Extent(width, height));
    for(Heading& heading : layout.headings)
        heading.rect.move(Position(0, top));
    for(Cell& cell : layout.cells)
        cell.rect.move(Position(0, top));
    layout.orderLine.move(Position(0, top));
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
        goods::chooseGood(*hit.good);
    else if(hit.category)
        goods::chooseCategory(*hit.category);
    else if(hit.isOrderLine)
        transportOrder::toggle();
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
