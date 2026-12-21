// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

/// The tab of the goods in the window of the economy view (FarViewEconomyWindow): all goods of goods::GOODS by their
/// categories with the amounts in the stock of the player, as the window of the stock shows them, and under them the
/// buildings of the chain of the goods chosen with their number and productivity. A click on a good or on the name of a
/// category chooses it (goods::toggleGood, goods::toggleCategory). Display only: it reads the stock and the buildings
/// of the own player and nothing else.

#pragma once

#include "Point.h"
#include "Rect.h"
#include "graphicsMod/farview/FarViewGoods.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include <cstddef>
#include <optional>
#include <vector>

class GamePlayer;

namespace graphicsMod::farView::goodsPanel {

/// The heading of a category
struct Heading
{
    Rect rect;
    goods::Category category;
};
/// The field of a good with its picture and its amount
struct Cell
{
    Rect rect;
    GoodType good;
};
/// A field of the buildings of the chain: a type of building with its number and productivity in the own land, or in
/// the last field the number of the types that do not fit
struct ChainCell
{
    Rect rect;
    std::optional<goods::ChainPlace> place;
    size_t numMore = 0;
};
struct Layout
{
    std::vector<Heading> headings;
    std::vector<Cell> cells;
    /// Under the goods the buildings of the chain: their heading and their fields, two in each row, as many rows as
    /// the screen has room for; without a chain only the line that tells how to choose one (chainHint) over the button
    /// of the productivity of all workshops, which is of use only then; none of them where the screen is too low
    std::optional<Rect> chainHeading;
    std::optional<Rect> chainHint;
    std::vector<ChainCell> chainCells;
    std::optional<Rect> allButton;
    /// Height of the tab from the top of the first heading to the bottom of the last row
    int height = 0;
};
/// The tab with its top left corner at origin, as wide as width and at most as high as maxHeight (the buildings of the
/// chain take the rows left over), for the buildings of the chain chainTypes
Layout getLayout(const Position& origin, int width, int maxHeight, const std::vector<goods::ChainPlace>& chainTypes);

/// What is at a position of the tab
struct Hit
{
    std::optional<GoodType> good;
    std::optional<goods::Category> category;
    std::optional<BuildingType> type;
    bool isAllButton = false;
};
Hit getHit(const Layout& layout, const Position& pos);

/// The types of buildings of the chain of the goods chosen in the tab at the depth of the window, computed again only
/// when they change; with the stores after the producers
const std::vector<goods::ChainPlace>& getChainTypes();
/// Those of getChainTypes the player has built (the stores among them that hold one of the goods)
std::vector<goods::ChainPlace> getBuiltChainTypes(const GamePlayer& player);
/// The amount of a good in the stock of the player (of all shields for a shield)
unsigned getAmount(const GamePlayer& player, GoodType good);
/// How many stores of the player hold one of goods at least
unsigned getStoreCount(const GamePlayer& player, const std::vector<GoodType>& goods);
/// The number of buildings of a type of the player in the chain: the military buildings only that take coins
unsigned getChainCount(const GamePlayer& player, BuildingType type);

void draw(const Layout& layout, const GamePlayer& player);

} // namespace graphicsMod::farView::goodsPanel
