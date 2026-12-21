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
#include "graphicsMod/farview/FarViewDistribution.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewPanels.h"
#include "graphicsMod/farview/FarViewSidePanel.h"
#include "graphicsMod/farview/FarViewStatistics.h"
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
    constexpr size_t HALF_ROW = COLUMNS / 2;
    /// A field: the picture of the good (as large as a button of the window of the stock) over its amount
    constexpr Extent CELL_SIZE(38, 46);
    constexpr int PICTURE_SIZE = 26;
    /// Height of the line of the amount under the picture
    constexpr int AMOUNT_HEIGHT = 16;
    constexpr int HEADING_HEIGHT = 22;
    /// Free space inside the frame
    constexpr int PAD = 10;
    constexpr float HEADING_TEXT_SIZE = 14.f;
    /// Free space between the headings of two categories that share a row
    constexpr int PAIR_GAP = 6;
    constexpr float FRAME_RADIUS = 4.f;
    /// Space between the settings of the map, the distribution and the goods, and above the buildings of the chain
    constexpr int SECTION_GAP = 4;
    /// Height of a row of the buildings of the chain, two fields side by side
    constexpr int CHAIN_ROW_HEIGHT = 17;
    constexpr int CHAIN_COLUMNS = 2;
    /// At most this many rows of the buildings of the chain, fewer where the screen is lower
    constexpr int CHAIN_MOST_ROWS = 6;
    constexpr float CHAIN_TEXT_SIZE = 12.f;
    /// The buttons of the windows beside it: as high as the buttons of those windows, side by side with a little space
    /// between them, the one of the distribution with the shorter name narrower
    constexpr int BUTTON_HEIGHT = 24;
    constexpr int BUTTON_GAP = 4;
    constexpr int DISTRIBUTION_BUTTON_WIDTH = 84;
    /// Free space between the name of a button and its ends
    constexpr int BUTTON_TEXT_INSET = 6;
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

    /// A button that opens and closes a window beside this one: its name, made smaller where it is too long for the
    /// button, and marked while the window is open
    void drawWindowButton(const Rect& button, const std::string& name, const bool isOpen)
    {
        const bool isHovered = isPointInRect(VIDEODRIVER.getMousePos(), button);
        const uiPainter::RectF r = toRect(button);
        uiPainter::fillRoundRect(r, tok::RADIUS,
                                 isOpen ? tok::ACCENT_SOFT : (isHovered ? tok::SURFACE_HOVER : tok::SURFACE_RAISED));
        uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, isOpen || isHovered ? tok::ORNAMENT : tok::LINE);
        const auto room = static_cast<float>(static_cast<int>(button.getSize().x) - 2 * BUTTON_TEXT_INSET);
        float size = BUTTON_TEXT_SIZE;
        if(const auto width = uiTheme::getLabelWidth(uiFont::Face::Text, size, name); width && *width > room)
            size *= room / *width;
        drawText(uiFont::Face::Text, size, getCentre(button), name, FontStyle::CENTER | FontStyle::VCENTER,
                 isOpen ? tok::TEXT_SELECTED : tok::TEXT);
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
    const int innerWidth = width - 2 * PAD;
    // (laid out from the origin, then moved to its place)
    int y = PAD;
    const statistics::HeadingRow settingsRow =
      statistics::getHeadingRow(Rect(Position(PAD, y), Extent(innerWidth, HEADING_HEIGHT)));
    layout.settingsHeading = settingsRow.heading;
    layout.statisticsButton = settingsRow.button;
    y += HEADING_HEIGHT + SECTION_GAP;
    Rect depthArea(Position(PAD, y), Extent(innerWidth, chainDepth::HEIGHT));
    y += chainDepth::HEIGHT + SECTION_GAP;
    layout.distributionHeading = Rect(Position(PAD, y), Extent(innerWidth, HEADING_HEIGHT));
    y += HEADING_HEIGHT + SECTION_GAP;
    layout.distributionButton = Rect(Position(PAD, y), Extent(DISTRIBUTION_BUTTON_WIDTH, BUTTON_HEIGHT));
    layout.transportButton = Rect(Position(PAD + DISTRIBUTION_BUTTON_WIDTH + BUTTON_GAP, y),
                                  Extent(innerWidth - DISTRIBUTION_BUTTON_WIDTH - BUTTON_GAP, BUTTON_HEIGHT));
    y += BUTTON_HEIGHT + SECTION_GAP;
    for(unsigned i = 0; i < goods::NUM_CATEGORIES; ++i)
    {
        const auto category = static_cast<goods::Category>(i);
        const std::vector<GoodType> goodsOf = goods::getGoodsOf(category);
        // (a category of at most half a row shares its row with the next one of at most half a row, so the window
        // keeps room on low screens)
        const bool isPaired = i + 1 < goods::NUM_CATEGORIES && goodsOf.size() <= HALF_ROW
                              && goods::getGoodsOf(static_cast<goods::Category>(i + 1)).size() <= HALF_ROW;
        const unsigned numShared = isPaired ? 2 : 1;
        for(unsigned part = 0; part < numShared; ++part)
        {
            const auto partCategory = static_cast<goods::Category>(i + part);
            const int left = PAD + static_cast<int>(part) * (innerWidth / 2);
            const int headingWidth = isPaired ? innerWidth / 2 - PAIR_GAP : innerWidth;
            layout.headings.push_back(
              Heading{Rect(Position(left, y), Extent(headingWidth, HEADING_HEIGHT)), partCategory});
            int column = 0;
            int row = 0;
            for(const GoodType good : goods::getGoodsOf(partCategory))
            {
                if(column == COLUMNS)
                {
                    column = 0;
                    ++row;
                }
                layout.cells.push_back(Cell{Rect(Position(left + column * static_cast<int>(CELL_SIZE.x),
                                                          y + HEADING_HEIGHT + row * static_cast<int>(CELL_SIZE.y)),
                                                 CELL_SIZE),
                                            good});
                ++column;
            }
        }
        const auto columns = static_cast<size_t>(COLUMNS);
        const auto numRows = static_cast<int>((goodsOf.size() + columns - 1) / columns);
        y += HEADING_HEIGHT + std::max(numRows, 1) * static_cast<int>(CELL_SIZE.y);
        i += numShared - 1;
    }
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
    for(ChainCell& cell : layout.chainCells)
        cell.rect.move(offset);
    for(Rect* rect : {&layout.settingsHeading, &layout.statisticsButton, &layout.distributionHeading,
                      &layout.distributionButton, &layout.transportButton, &layout.chainHeading})
        rect->move(offset);
    depthArea.move(offset);
    layout.depth = chainDepth::getLayout(depthArea);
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
    if(const std::optional<chainDepth::Stop> stop = chainDepth::getStopAt(layout.depth, pos))
        return Hit{true, std::nullopt, std::nullopt, stop};
    Hit hit{true, std::nullopt, std::nullopt, std::nullopt};
    hit.isDistributionButton = isPointInRect(pos, layout.distributionButton);
    hit.isTransportButton = isPointInRect(pos, layout.transportButton);
    hit.isStatisticsButton = isPointInRect(pos, layout.statisticsButton);
    return hit;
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
    drawHeadingLine(layout.settingsHeading, _("Map settings"), false);
    statistics::drawButton(layout.statisticsButton);
    const chainDepth::Pick pick{goods::getGoods(), goods::getLastPicked(), goods::getLastPickedCategory()};
    chainDepth::draw(layout.depth, player.nation, chainDepth::getBaseBuilding(pick, [&player](const BuildingType type) {
                         return chainDepth::hasPicture(player.nation, type);
                     }));
    drawHeadingLine(layout.distributionHeading, _("Goods distribution"), false);
    drawWindowButton(layout.distributionButton, _("Distribution"), distribution::isOpen());
    drawWindowButton(layout.transportButton, _("Transport order"), sidePanel::isOpen());
    for(const Heading& heading : layout.headings)
        drawHeading(heading);
    for(const Cell& cell : layout.cells)
        drawCell(cell, player);
    drawChain(layout, player);
    chainDepth::drawTooltip(layout.depth);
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
        chainDepth::choose(*hit.depth);
    else if(hit.isDistributionButton)
        distribution::setOpen(!distribution::isOpen());
    else if(hit.isTransportButton)
        sidePanel::setOpen(!sidePanel::isOpen());
    else if(hit.isStatisticsButton)
        statistics::setOpen(!statistics::isOpen());
    return hit.isInside;
}

} // namespace graphicsMod::farView::goodsPanel
