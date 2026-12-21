// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/farview/FarViewGoods.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include <cstdint>
#include <functional>
#include <vector>

/// The chain of the economy view, one model for both tabs of its window: the tab of the goods puts the producers of the
/// chosen goods and the stores holding them in the middle, the tab of the workshops the chosen types alone. Left of
/// the middle the suppliers, right of it the consumers, as many links as the one depth of the chain. Each tab keeps
/// its choice for the session while the other one is shown. Display only.
namespace graphicsMod::farView::chain {

/// The tabs of the window of the economy view
enum class Tab : uint8_t
{
    Goods,
    Workshops
};
/// The tab shown (the goods at the start of a game)
Tab getTab();
/// Shows a tab: the map shows the choice of that tab, the choice of the other one stays for when it is shown again
void setTab(Tab tab);

/// What the chain starts from
struct Choice
{
    /// The goods the chain follows: the goods chosen, or those the chosen types make
    std::vector<GoodType> goods;
    /// The types in the middle: none for all types making the goods, else the chosen types, whatever they make
    std::vector<BuildingType> middle;
    /// The stores holding the goods are in the chain (only for the goods chosen)
    bool hasStores = true;

    /// Nothing is chosen: the map shows the whole road network
    bool isEmpty() const { return goods.empty() && middle.empty(); }
    bool operator==(const Choice& rhs) const
    {
        return goods == rhs.goods && middle == rhs.middle && hasStores == rhs.hasStores;
    }
    bool operator!=(const Choice& rhs) const { return !(*this == rhs); }
};
/// The choice of a tab: the goods of the window of the goods (goods::getGoods) or the types chosen in the list of the
/// workshops (getChosenWorkshops)
Choice getChoice(Tab tab);
/// The choice of the tab shown
Choice getChoice();

/// The depth of the chain, the same for both tabs: links before the middle and after it (registers far_view_goods_up
/// and far_view_goods_down)
goods::Depth getDepth();

/// The places of the types of buildings in the chain of the choice, of the types the player has (has): those of the
/// chain of each good (goods::getChainPlaces) with only the types of the middle as producers, and the types of the
/// middle as producers though they make none of the goods
goods::PlaceTable getPlaces(const Choice& choice, goods::Depth depth, const std::function<bool(BuildingType)>& has);
/// The types of buildings in the chain of the choice whatever the player has (no stores), in the order of the flow: the
/// farthest suppliers first, the last consumers at the end
std::vector<goods::ChainPlace> getTypes(const Choice& choice, goods::Depth depth);
/// The types in the middle of the chain: those chosen, else those making the goods
std::vector<BuildingType> getMiddleTypes(const Choice& choice);

/// The goods whose wares light on the map: the goods chosen in the tab of the goods, what the chosen types need and
/// make in the tab of the workshops
std::vector<GoodType> getLitGoods();
/// A ware of the good lights (a shield of any nation for a chosen shield)
bool isLitGood(GoodType good);
/// A ware of good owned by the player ownerId (none: no ware) is lit for the viewer: one of getLitGoods that lies or is
/// carried on the own land of the viewer
bool isLit(unsigned viewerId, unsigned ownerId, std::optional<GoodType> good);

/// Another view is shown: the economy view opens again with the productivity of all workshops on the map, and with the
/// tab of the goods unless the tab left has a choice to show again. Idempotent, called each frame.
void leave();
/// Forgets the choices of both tabs, the view opens as after leave (a new game)
void reset();

} // namespace graphicsMod::farView::chain
