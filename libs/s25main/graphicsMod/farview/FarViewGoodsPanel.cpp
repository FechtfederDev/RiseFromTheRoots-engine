// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewGoodsPanel.h"
#include "BuildingRegister.h"
#include "CollisionDetection.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobMilitary.h"
#include "graphicsMod/farview/FarViewChain.h"
#include "graphicsMod/farview/FarViewEconomy.h"
#include "graphicsMod/farview/FarViewEconomyPanel.h"
#include "graphicsMod/farview/FarViewPanels.h"
#include "graphicsMod/ui/UiFont.h"
#include "graphicsMod/ui/UiPainter.h"
#include "graphicsMod/ui/UiTokens.h"
#include "helpers/containerUtils.h"
#include "mygettext/mygettext.h"
#include "ogl/FontStyle.h"
#include "ogl/ITexture.h"
#include "gameData/BuildingProperties.h"
#include "gameData/ShieldConsts.h"
#include <algorithm>
#include <string>

namespace graphicsMod::farView::goodsPanel {

namespace {
    namespace tok = uiTokens;
    /// Fields of goods side by side: six keep the window narrow beside the map of a screen of 1280 pixels and the
    /// longest category (the tools) in two rows
    constexpr int COLUMNS = 6;
    constexpr size_t HALF_ROW = COLUMNS / 2;
    /// Height of a field: the picture of the good (as large as a button of the window of the stock) over its amount
    constexpr int CELL_HEIGHT = 46;
    constexpr int PICTURE_SIZE = 26;
    /// Height of the line of the amount under the picture
    constexpr int AMOUNT_HEIGHT = 16;
    constexpr int HEADING_HEIGHT = 22;
    /// Free space between the headings of two categories that share a row
    constexpr int PAIR_GAP = 6;
    /// Space above the buildings of the chain
    constexpr int SECTION_GAP = 4;
    /// The line that tells how to choose a chain
    constexpr int HINT_HEIGHT = 16;
    /// Space between that line and the button of the productivity of all workshops: both together are as high as the
    /// heading of the buildings of the chain and the line
    constexpr int HINT_GAP = 2;
    /// Height of a field of the buildings of the chain, as low as the bar of the productivity allows
    constexpr int CHAIN_CELL_HEIGHT = economyPanel::LOW_CELL_HEIGHT;

    void drawHeading(const Heading& heading)
    {
        panels::drawHeadingLine(heading.rect, goods::getCategoryName(heading.category),
                                goods::isCategoryChosen(heading.category));
    }

    void drawCell(const Cell& cell, const GamePlayer& player)
    {
        const uiPainter::RectF r = uiPainter::toRectF(cell.rect).grown(-1.f);
        if(goods::isChosen(cell.good))
        {
            uiPainter::fillRoundRect(r, tok::RADIUS, tok::ACCENT_SOFT);
            uiPainter::strokeRoundRect(r, tok::RADIUS, tok::LINE_WIDTH, tok::ORNAMENT);
        }
        const Rect pictureBox(Position(panels::getCentre(cell.rect).x - PICTURE_SIZE / 2, cell.rect.top + 2),
                              Extent(PICTURE_SIZE, PICTURE_SIZE));
        if(ITexture* texture = LOADER.getWareTex(convertShieldToNation(cell.good, player.nation)))
            panels::drawPicture(*texture, pictureBox);
        const unsigned amount = getAmount(player, cell.good);
        const DrawPoint amountPos(panels::getCentre(cell.rect).x, cell.rect.top + 2 + PICTURE_SIZE + AMOUNT_HEIGHT / 2);
        panels::drawText(uiFont::Face::Text, panels::AMOUNT_TEXT_SIZE, amountPos, std::to_string(amount),
                         FontStyle::CENTER | FontStyle::VCENTER, amount == 0 ? tok::BAD : tok::TEXT);
    }

    /// The number of the buildings of the player at a place of the chain
    unsigned getCount(const GamePlayer& player, const goods::ChainPlace& place)
    {
        if(place.role == ChainRole::Store)
            return getStoreCount(player, chain::getChoice(chain::Tab::Goods).goods);
        return getChainCount(player, place.type);
    }

    /// A building of the chain in the format of the tab of the workshops: its number, the productivity of the
    /// workshops among them (the stores and the military buildings have none), the colour of its role
    void drawChainCell(const ChainCell& cell, const GamePlayer& player)
    {
        if(!cell.place)
        {
            panels::drawText(uiFont::Face::Text, panels::HINT_TEXT_SIZE,
                             DrawPoint(cell.rect.left + 4, panels::getCentreY(cell.rect)),
                             "+" + std::to_string(cell.numMore), FontStyle::LEFT | FontStyle::VCENTER, tok::TEXT);
            return;
        }
        const BuildingType type = cell.place->type;
        economyPanel::CellLook look;
        look.count = getCount(player, *cell.place);
        if(isWorkshop(type))
            look.productivity = economyPanel::getFigures(player, type).productivity;
        look.role = cell.place->role;
        economyPanel::drawCell(cell.rect, type, look, player);
    }
} // namespace

Layout getLayout(const Position& origin, const int width, const int maxHeight,
                 const std::vector<goods::ChainPlace>& chainTypes)
{
    Layout layout;
    const int cellWidth = width / COLUMNS;
    int y = origin.y;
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
            const int left = origin.x + static_cast<int>(part) * (width / 2);
            const int headingWidth = isPaired ? width / 2 - PAIR_GAP : width;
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
                layout.cells.push_back(
                  Cell{Rect(Position(left + column * cellWidth, y + HEADING_HEIGHT + row * CELL_HEIGHT),
                            Extent(cellWidth, CELL_HEIGHT)),
                       good});
                ++column;
            }
        }
        const auto columns = static_cast<size_t>(COLUMNS);
        const auto numRows = static_cast<int>((goodsOf.size() + columns - 1) / columns);
        y += HEADING_HEIGHT + std::max(numRows, 1) * CELL_HEIGHT;
        i += numShared - 1;
    }
    const int room = origin.y + maxHeight - y;
    if(chainTypes.empty())
    {
        // (without a chain the empty place folds away; the line of the hint goes before the button)
        if(room >= HINT_HEIGHT + HINT_GAP + economyPanel::ALL_BUTTON_HEIGHT)
        {
            layout.chainHint = Rect(Position(origin.x, y), Extent(width, HINT_HEIGHT));
            y += HINT_HEIGHT;
        }
        if(room >= HINT_GAP + economyPanel::ALL_BUTTON_HEIGHT)
        {
            layout.allButton = Rect(Position(origin.x, y + HINT_GAP), Extent(width, economyPanel::ALL_BUTTON_HEIGHT));
            y += HINT_GAP + economyPanel::ALL_BUTTON_HEIGHT;
        }
    } else if(room >= SECTION_GAP + HEADING_HEIGHT + CHAIN_CELL_HEIGHT)
    {
        // The buildings of the chain in as many rows as they need and the tab has room for
        y += SECTION_GAP;
        layout.chainHeading = Rect(Position(origin.x, y), Extent(width, HEADING_HEIGHT));
        y += HEADING_HEIGHT;
        const int columns = economyPanel::COLUMNS;
        const int cellHeight = CHAIN_CELL_HEIGHT;
        const int neededRows = (static_cast<int>(chainTypes.size()) + columns - 1) / columns;
        const int rows = std::clamp((origin.y + maxHeight - y) / cellHeight, 1, neededRows);
        const size_t numCells = static_cast<size_t>(rows) * static_cast<size_t>(columns);
        const int chainCellWidth = width / columns;
        for(size_t i = 0; i < std::min(numCells, chainTypes.size()); ++i)
        {
            const auto column = static_cast<int>(i) % columns;
            const auto row = static_cast<int>(i) / columns;
            ChainCell cell{Rect(Position(origin.x + column * chainCellWidth, y + row * cellHeight),
                                Extent(chainCellWidth, cellHeight)),
                           chainTypes[i]};
            if(i + 1 == numCells && chainTypes.size() > numCells)
            {
                cell.place.reset();
                cell.numMore = chainTypes.size() - i;
            }
            layout.chainCells.push_back(cell);
        }
        y += rows * cellHeight;
    }
    layout.height = y - origin.y;
    return layout;
}

Hit getHit(const Layout& layout, const Position& pos)
{
    for(const Heading& heading : layout.headings)
    {
        if(isPointInRect(pos, heading.rect))
            return Hit{std::nullopt, heading.category, std::nullopt};
    }
    for(const Cell& cell : layout.cells)
    {
        if(isPointInRect(pos, cell.rect))
            return Hit{cell.good, std::nullopt, std::nullopt};
    }
    for(const ChainCell& cell : layout.chainCells)
    {
        if(cell.place && isPointInRect(pos, cell.rect))
            return Hit{std::nullopt, std::nullopt, cell.place->type};
    }
    if(layout.allButton && isPointInRect(pos, *layout.allButton))
        return Hit{std::nullopt, std::nullopt, std::nullopt, true};
    return Hit{};
}

const std::vector<goods::ChainPlace>& getChainTypes()
{
    static chain::Choice choiceOf;
    static goods::Depth depthOf;
    static std::vector<goods::ChainPlace> types;
    static bool isComputed = false;
    const chain::Choice choice = chain::getChoice(chain::Tab::Goods);
    const goods::Depth depth = chain::getDepth();
    if(!isComputed || choice != choiceOf || !(depth == depthOf))
    {
        choiceOf = choice;
        depthOf = depth;
        types = chain::getTypes(choice, depth);
        // (the stores that hold the goods after the producers, as the map shows them)
        if(choice.hasStores && !choice.goods.empty())
        {
            const auto afterProducers =
              std::find_if(types.begin(), types.end(), [](const goods::ChainPlace& place) { return place.stage > 0; });
            types.insert(afterProducers, goods::getStorePlace(BuildingType::Storehouse));
        }
        isComputed = true;
    }
    return types;
}

std::vector<goods::ChainPlace> getBuiltChainTypes(const GamePlayer& player)
{
    std::vector<goods::ChainPlace> built;
    for(const goods::ChainPlace& place : getChainTypes())
    {
        if(getCount(player, place) > 0)
            built.push_back(place);
    }
    return built;
}

unsigned getAmount(const GamePlayer& player, const GoodType good)
{
    return player.getInventory()[convertShields(good)];
}

unsigned getStoreCount(const GamePlayer& player, const std::vector<GoodType>& goods)
{
    const auto& stores = player.getBuildingRegister().getStorehouses();
    return static_cast<unsigned>(helpers::countIf(stores, [&goods](const nobBaseWarehouse* store) {
        return helpers::containsIf(goods, [store](const GoodType good) { return store->getInventory()[good] > 0; });
    }));
}

unsigned getChainCount(const GamePlayer& player, const BuildingType type)
{
    const BuildingRegister& buildings = player.getBuildingRegister();
    if(!BuildingProperties::isMilitary(type))
        return buildings.getBuildingNums().buildings[type];
    const auto& military = buildings.getMilitaryBuildings();
    return static_cast<unsigned>(helpers::countIf(military, [type](const nobMilitary* building) {
        return building->getBuildingType() == type
               && goods::takesCoins(building->isGoldDisabledVirtual(), building->getNumCoins());
    }));
}

void draw(const Layout& layout, const GamePlayer& player)
{
    for(const Heading& heading : layout.headings)
        drawHeading(heading);
    for(const Cell& cell : layout.cells)
        drawCell(cell, player);
    if(layout.chainHeading)
        panels::drawHeadingLine(*layout.chainHeading, _("Buildings of the chain"), false);
    if(layout.chainHint)
        panels::drawText(uiFont::Face::Text, panels::HINT_TEXT_SIZE,
                         DrawPoint(layout.chainHint->left, panels::getCentreY(*layout.chainHint)),
                         _("A click on a good shows its chain"), FontStyle::LEFT | FontStyle::VCENTER, tok::TEXT_QUIET);
    for(const ChainCell& cell : layout.chainCells)
        drawChainCell(cell, player);
    if(layout.allButton)
        economyPanel::drawAllButton(*layout.allButton, !chain::getChoice(chain::Tab::Goods).isEmpty());
}

} // namespace graphicsMod::farView::goodsPanel
