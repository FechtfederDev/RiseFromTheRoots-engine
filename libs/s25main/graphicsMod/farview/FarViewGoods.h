// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "graphicsMod/farview/FarViewRenderer.h"
#include "helpers/EnumArray.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/GoodTypes.h"
#include "gameTypes/MapCoordinates.h"
#include <array>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

class GamePlayer;
class GameWorldBase;
class noBaseBuilding;
namespace graphicsMod::frame {
struct FrameContext;
}

/// The goods and roads view as a plan (register far_view_goods_plan): the slate blue map of the blueprint view, the
/// own buildings of the chain of a chosen good highlighted and told apart by their role, the roads between them in gold
/// with threads between their flags. Display only: reads the buildings, stores and roads of the viewer.
namespace graphicsMod::farView::goods {

/// The goods the view chooses from (register far_view_goods) in the order of the chooser: along the chains of the
/// economy, building materials, food, drink, metal and the soldiers
constexpr std::array<GoodType, 16> CHOICES = {GoodType::Wood,  GoodType::Boards, GoodType::Stones, GoodType::Grain,
                                              GoodType::Flour, GoodType::Bread,  GoodType::Fish,   GoodType::Meat,
                                              GoodType::Water, GoodType::Beer,   GoodType::Coal,   GoodType::IronOre,
                                              GoodType::Iron,  GoodType::Gold,   GoodType::Coins,  GoodType::Sword};

/// The good chosen in the register, the first one for a value out of range
GoodType getGood();
/// Name of what is chosen in the language of the game: the good, or the category chosen in the window
std::string getGoodName();
/// Chooses the good of the register step places after (before for a negative step) the one there, round; what the
/// window chose gives way to it
void choose(int step);

/// The categories of the goods in the window of the view
enum class Category : uint8_t
{
    BuildingMaterials,
    Food,
    Metal,
    Tools,
    Weapons,
    Other
};
constexpr unsigned NUM_CATEGORIES = 6;
/// The goods of the window in the order of their categories, the shields as those of the Romans (as the stock shows
/// them, the shield of the nation of the player stands for them)
constexpr std::array<GoodType, 36> GOODS = {
  GoodType::Wood,       GoodType::Boards,       GoodType::Stones,  GoodType::Grain,      GoodType::Flour,
  GoodType::Bread,      GoodType::Fish,         GoodType::Meat,    GoodType::Ham,        GoodType::Water,
  GoodType::Beer,       GoodType::Grapes,       GoodType::Wine,    GoodType::Coal,       GoodType::IronOre,
  GoodType::Iron,       GoodType::Gold,         GoodType::Coins,   GoodType::Tongs,      GoodType::Hammer,
  GoodType::Axe,        GoodType::Saw,          GoodType::PickAxe, GoodType::Shovel,     GoodType::Crucible,
  GoodType::RodAndLine, GoodType::Scythe,       GoodType::Cleaver, GoodType::Rollingpin, GoodType::Bow,
  GoodType::Sword,      GoodType::ShieldRomans, GoodType::Armor,   GoodType::Boat,       GoodType::Skins,
  GoodType::Leather};
/// The category of a good of GOODS (shields of all nations are weapons)
Category getCategory(GoodType good);
/// The goods of GOODS in the category, in their order
std::vector<GoodType> getGoodsOf(Category category);
/// Name of a category in the language of the game
std::string getCategoryName(Category category);
/// Adds a good of GOODS to the goods the view shows, or takes it out again if it is shown (a click in the window): the
/// view shows the chains of all of them at once
void toggleGood(GoodType good);
/// Adds all goods of a category to the goods the view shows, or takes them all out again if all are shown
void toggleCategory(Category category);
/// All goods of the category are shown (by the window or the category of the register far_view_goods_category)
bool isCategoryChosen(Category category);
/// Forgets the goods picked in the window, so the registers choose again (as at the start of a game)
void resetPicked();
/// The good shown that the window picked last, if it picked one that is still shown (a category picks its goods in
/// their order)
std::optional<GoodType> getLastPicked();
/// The category the window picked as a whole last, if no good was clicked after it and all its goods are still shown
std::optional<Category> getLastPickedCategory();
/// The goods the view shows in the order of GOODS: those picked in the window (maybe none), else those of the category
/// of the register, else the good of the register. A shield stands for the shields of all nations.
std::vector<GoodType> getGoods();
/// The good is one the view shows (a shield of any nation for a chosen shield)
bool isChosen(GoodType good);

/// How many links of the chain are shown before the producers and after them
struct Depth
{
    unsigned up = 1;   ///< links of suppliers before the producers
    unsigned down = 1; ///< links of consumers after them: the first ones need the good, the next what those make

    bool operator==(const Depth&) const = default;
};
/// Most links on either side of the producers: more light up half of the economy over coal and iron
constexpr unsigned MAX_DEPTH = 2;

/// The role of a type of building in the chain of good. A producer makes the good, a supplier makes what a producer
/// (or a supplier nearer to it) needs, at most depth.up links before the producers, a consumer needs the good (or,
/// up to depth.down links after the producers, what a consumer nearer to them makes). The provisions of the miners are
/// no material of what a mine yields: the chain does not follow them. Stores have no type of their own here (None).
ChainRole getRole(GoodType good, BuildingType type, Depth depth);

/// The place of a type of building in the chain of good: its role and its stage along the flow of the good, the
/// suppliers by their links before the producers (-1, -2, ...), the producers 0, the consumers by their links after
/// them (1, 2) and the stores 1
struct ChainPlace
{
    ChainRole role = ChainRole::None;
    BuildingType type = BuildingType::Headquarters;
    int stage = 0;
};
/// The place of a type of building that is no store (role None if it is not in the chain)
ChainPlace getPlace(GoodType good, BuildingType type, Depth depth);
/// The place of a store holding the good
ChainPlace getStorePlace(BuildingType type);

/// Share of the light and the gold of a building at a stage of the chain and of its links: in full up to the first link
/// of suppliers, half for each link further off, so the heart of the chain stands out from its farther suppliers
float getLinkShare(int stage);

/// Puts the places of the chain of another good into a table of places: a type of building that is in both keeps the
/// place that is nearer the heart of a chain, a producer before a supplier before a consumer
using PlaceTable = helpers::EnumArray<ChainPlace, BuildingType>;
void mergePlaces(PlaceTable& into, const PlaceTable& from);
/// The places of all types of buildings in the chain of good with the links of depth, of the types the player has
/// (has): a supplier only where the player has a building it delivers to straight on, a consumer after the first link
/// only where the player has one that makes what it needs, so the chain shows what the economy of the player makes of
/// the good
PlaceTable getChainPlaces(GoodType good, Depth depth, const std::function<bool(BuildingType)>& has);

/// Whether the good of the chain goes from a building at the place from straight on to one at the place to: a supplier
/// to a building of the next stage that needs what it makes, a producer to a consumer or a store. A consumer takes the
/// good from a producer or a store, the opposite way.
bool isNextLink(GoodType good, const ChainPlace& from, const ChainPlace& to);
/// The links of the chain between its buildings at places, as their indices: each supplier and producer to the nearest
/// building it delivers to straight on, each consumer from the nearest producer or store. Nearest is the length of the
/// way between two of them over the roads that distance gives (none where no roads join them). Only these links are
/// gold, not the ways between all of them, so the chain stays legible.
std::vector<std::pair<size_t, size_t>>
getLinks(GoodType good, const std::vector<ChainPlace>& places,
         const std::function<std::optional<unsigned>(size_t from, size_t to)>& distance);

/// The values of the settings in their units
struct Params
{
    Depth depth;   ///< "far_view_goods_up" and "far_view_goods_down": links before and after the producers
    float threads; ///< "far_view_goods_threads_percent" as a share
    float tint;    ///< "far_view_goods_tint_percent" as a share
};
Params getParams();

/// The buildings of the player at the places of the chain of good, and the stores that hold the good, with their places
/// (as many as max at most, the nearest links to the producers first). Of the military buildings only those that take
/// coins (or hold some) consume them.
struct ChainMember
{
    const noBaseBuilding* building;
    ChainPlace place;
};
std::vector<ChainMember> getChainMembers(const GamePlayer& player, GoodType good, const PlaceTable& places, size_t max);
/// A military building with the coins it holds consumes them only while it takes them (the virtual state the window of
/// the building shows) or holds some
bool takesCoins(bool isGoldDisabled, unsigned numCoins);
/// The types of buildings in the chains of all goods with the links of depth (no stores), whatever the player has, in
/// the order of the flow: the farthest suppliers first, the last consumers at the end
std::vector<ChainPlace> getChainTypes(const std::vector<GoodType>& goods, Depth depth);

/// Colour of the light a role gives the ground round its building (0xAARRGGBB), each in a hue of its own that reads on
/// the slate blue and against the gold of the roads: the producers gold, the suppliers copper red, the consumers the
/// green of patina, the stores ivory
unsigned getRoleColor(ChainRole role);

/// A ware of good owned by the player ownerId (none: no ware) is lit for the viewer: it is of a chosen good and lies or
/// is carried on the own land of the viewer. It keeps its colour on the slate blue and glows.
bool isLit(unsigned viewerId, unsigned ownerId, std::optional<GoodType> good);
/// The glow under a lit ware whose foot is drawn at x, y, of a carrier (carrying) or of a ware lying at a flag
Spot getWareSpot(float x, float y, bool isCarried);

/// The light of the roles on the ground round the buildings of the chain
class GoodsRenderer : public Renderer
{
public:
    explicit GoodsRenderer(float tint) : tint_(tint) {}
    std::vector<Spot> getSpots(const BuildingFacts& building) const override;

private:
    float tint_;
};

/// A new frame of objects starts: the flags of the frame before are gone
void beginFrame();
/// A flag of the viewer is drawn at pos (pixels of the world as the objects are drawn): kept if it is on the gold
/// roads of the chain
void addFlag(MapPoint pt, const PointF& pos);
/// The threads along the gold roads of the chain over the map of the far view, in the matrices of the objects: each
/// runs along the way of a segment from its flag to the next one
void drawThreads(const frame::FrameContext& context, const GameWorldBase& world);

} // namespace graphicsMod::farView::goods
