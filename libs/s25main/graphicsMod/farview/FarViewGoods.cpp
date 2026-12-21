// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewGoods.h"
#include "BuildingRegister.h"
#include "GamePlayer.h"
#include "RTTR_Assert.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobMilitary.h"
#include "buildings/nobUsual.h"
#include "graphicsMod/GraphicsModSwitches.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/chronicle/ChronicleEffects.h"
#include "graphicsMod/farview/FarViewBlueprint.h"
#include "graphicsMod/farview/FarViewMilitary.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewOverlay.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/maplook/MapLook.h"
#include "graphicsMod/ui/UiTokens.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "mygettext/mygettext.h"
#include "world/GameWorldBase.h"
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include "gameData/GoodConsts.h"
#include "gameData/MapConsts.h"
#include "gameData/ShieldConsts.h"
#include "gameData/ToolConsts.h"
#include <glad/glad.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <limits>
#include <optional>
#include <unordered_map>

namespace graphicsMod::farView::goods {

namespace {
    namespace tok = uiTokens;

    /// The light of a role on the ground reaches this far round the centre of its building (nodes)
    constexpr float ROLE_RADIUS_NODES = 2.f;
    /// A store shows its light the stronger the more it holds, fully from this many pieces on, with this share at
    /// least
    constexpr unsigned STORE_FULL_PIECES = 40;
    constexpr float STORE_LEAST_SHARE = 0.35f;
    /// The colours of the roles: gold, copper red, the green of patina and ivory (0xAARRGGBB)
    constexpr unsigned PRODUCER_COLOR = 0xFFF0C050;
    constexpr unsigned SUPPLIER_COLOR = 0xFFE0603A;
    constexpr unsigned CONSUMER_COLOR = 0xFF58D0B0;
    constexpr unsigned STORE_COLOR = 0xFFF4F0E4;

    /// The glow under a lit ware: a little wider than the ware (nodes), as strong as the light of a producer at this
    /// share, in the warm white of a light that reads on the slate blue and on the gold of the roads
    constexpr float WARE_RADIUS_NODES = 0.7f;
    constexpr float WARE_SHARE = 0.9f;
    constexpr unsigned WARE_COLOR = 0xFFFFF0C8;
    /// Height of a ware above its foot (pixels of the world): lying at a flag, carried on the head or the back
    constexpr float LYING_WARE_UP = 3.f;
    constexpr float CARRIED_WARE_UP = 14.f;

    /// Share of the light and the gold of each link of suppliers beyond the first
    constexpr float FARTHER_LINK_SHARE = 0.5f;

    /// Width of the threads against those of the chronicle, so they read on the map from far away too
    constexpr float THREAD_SIZE = 2.2f;
    /// Gold of the threads
    constexpr tok::Rgba THREAD_GOLD(0xff, 0xd8, 0x8a, 0xff);

    /// A flag drawn in the frame: its node and where it is drawn
    struct DrawnFlag
    {
        MapPoint pt;
        PointF pos;
    };
    struct Frame
    {
        std::unordered_map<unsigned, DrawnFlag> flags;
    };
    Frame& frameState()
    {
        static Frame f;
        return f;
    }

    /// What a type of building makes: the armory makes shields in turn with the swords, though its description names
    /// the swords alone
    std::vector<GoodType> getProducts(const BuildingType type)
    {
        const auto* made = boost::variant2::get_if<GoodType>(&BLD_WORK_DESC[type].producedWare);
        if(!made)
            return {};
        if(*made == GoodType::Sword)
            return {GoodType::Sword, GoodType::ShieldRomans};
        // (the metalworks stands for all tools with the tongs, it makes whichever tool is ordered)
        if(type == BuildingType::Metalworks)
            return std::vector<GoodType>(TOOL_TO_GOOD.begin(), TOOL_TO_GOOD.end());
        return {*made};
    }

    bool produces(const BuildingType type, const GoodType good)
    {
        return helpers::contains(getProducts(type), convertShields(good));
    }

    bool needs(const BuildingType type, const GoodType good)
    {
        const auto& needed = BLD_WORK_DESC[type].waresNeeded;
        return std::find(needed.begin(), needed.end(), good) != needed.end();
    }

    bool isProvision(const GoodType good)
    {
        return good == GoodType::Bread || good == GoodType::Fish || good == GoodType::Meat;
    }

    /// Links from the producers of good to a building of the type making what they need (0 for a producer), or none
    /// within maxLinks
    std::optional<unsigned> getSupplyLinks(const GoodType good, const BuildingType type, const unsigned maxLinks)
    {
        std::vector<GoodType> wanted = {good};
        std::vector<bool> isSeen(helpers::NumEnumValues_v<GoodType>, false);
        isSeen[static_cast<unsigned>(good)] = true;
        for(unsigned link = 0; link <= maxLinks && !wanted.empty(); link++)
        {
            if(std::ranges::any_of(wanted, [type](const GoodType g) { return produces(type, g); }))
                return link;
            // What the makers of this link need is made by the next one
            std::vector<GoodType> next;
            for(const BuildingType maker : helpers::EnumRange<BuildingType>{})
            {
                if(!std::ranges::any_of(wanted, [maker](const GoodType g) { return produces(maker, g); }))
                    continue;
                for(const GoodType input : BLD_WORK_DESC[maker].waresNeeded)
                {
                    if(isSeen[static_cast<unsigned>(input)]
                       || (BuildingProperties::isMine(maker) && isProvision(input)))
                        continue;
                    isSeen[static_cast<unsigned>(input)] = true;
                    next.push_back(input);
                }
            }
            wanted = std::move(next);
        }
        return std::nullopt;
    }

    /// A distance on the map the short way across its edge (size is that of the map in the same unit)
    int wrapShortest(const int distance, const int size)
    {
        if(2 * distance > size)
            return distance - size;
        if(-2 * distance > size)
            return distance + size;
        return distance;
    }

    /// After how many links (1 for a consumer of the good itself) a type of building consumes what the chain of good
    /// makes, up to maxLinks
    std::optional<unsigned> getConsumeLinks(const GoodType good, const BuildingType type, const unsigned maxLinks)
    {
        std::vector<GoodType> made = {good};
        std::vector<bool> isSeen(helpers::NumEnumValues_v<GoodType>, false);
        isSeen[static_cast<unsigned>(good)] = true;
        for(unsigned link = 1; link <= maxLinks && !made.empty(); link++)
        {
            if(std::ranges::any_of(made, [type](const GoodType g) { return needs(type, g); }))
                return link;
            std::vector<GoodType> next;
            for(const BuildingType user : helpers::EnumRange<BuildingType>{})
            {
                if(!std::ranges::any_of(made, [user](const GoodType g) {
                       return needs(user, g) && !(BuildingProperties::isMine(user) && isProvision(g));
                   }))
                    continue;
                for(const GoodType product : getProducts(user))
                {
                    if(isSeen[static_cast<unsigned>(product)])
                        continue;
                    isSeen[static_cast<unsigned>(product)] = true;
                    next.push_back(product);
                }
            }
            made = std::move(next);
        }
        return std::nullopt;
    }

    unsigned getStored(const nobBaseWarehouse& store, const GoodType good) { return store.getInventory()[good]; }
} // namespace

namespace {
    /// The good chosen in the window (none: the good of the register); a category chosen in the window is the register
    /// far_view_goods_category, so scenes can choose one
    /// The goods picked in the window, while there is a pick (else the registers choose)
    std::optional<std::vector<GoodType>>& picked()
    {
        static std::optional<std::vector<GoodType>> goods;
        return goods;
    }

    /// The goods the registers choose: all of the category, else the good
    std::vector<GoodType> getRegisterGoods()
    {
        const int value = reg::value(reg::Key::far_view_goods_category);
        if(value >= 1 && value <= static_cast<int>(NUM_CATEGORIES))
            return getGoodsOf(static_cast<Category>(value - 1));
        return {getGood()};
    }

    /// The goods picked in the window in the order of the clicks, the last one last
    std::vector<GoodType>& pickOrder()
    {
        static std::vector<GoodType> goods;
        return goods;
    }

    /// The category picked as a whole last, while no good was clicked after it
    std::optional<Category>& lastCategory()
    {
        static std::optional<Category> category;
        return category;
    }

    void addToPickOrder(const GoodType good)
    {
        std::erase(pickOrder(), good);
        pickOrder().push_back(good);
    }

    /// Starts a pick of the window from what is shown, so a click adds to it
    std::vector<GoodType>& startPick()
    {
        if(!picked())
            picked() = getGoods();
        return *picked();
    }

    /// The goods in the order of GOODS
    void sortGoods(std::vector<GoodType>& goods)
    {
        std::ranges::sort(goods, {},
                          [](const GoodType good) { return std::ranges::find(GOODS, good) - GOODS.begin(); });
    }

    void setCategoryValue(const int value)
    {
        switches::setByKey(reg::entry(reg::Key::far_view_goods_category).key, value);
    }
} // namespace

GoodType getGood()
{
    const int value = reg::value(reg::Key::far_view_goods);
    return value >= 0 && value < static_cast<int>(CHOICES.size()) ? CHOICES[static_cast<size_t>(value)] : CHOICES[0];
}

std::string getGoodName()
{
    const std::vector<GoodType> goods = getGoods();
    for(unsigned i = 0; i < NUM_CATEGORIES; ++i)
    {
        if(goods == getGoodsOf(static_cast<Category>(i)))
            return getCategoryName(static_cast<Category>(i));
    }
    return goods.empty() ? std::string() : _(WARE_NAMES[goods.front()]);
}

void choose(const int step)
{
    resetPicked();
    setCategoryValue(0);
    const auto num = static_cast<int>(CHOICES.size());
    const auto at = std::ranges::find(CHOICES, getGood()) - CHOICES.begin();
    switches::setByKey(reg::entry(reg::Key::far_view_goods).key, static_cast<int>((((at + step) % num) + num) % num));
}

ChainPlace getPlace(const GoodType good, const BuildingType type, const Depth depth)
{
    RTTR_Assert(depth.up <= MAX_DEPTH && depth.down <= MAX_DEPTH);
    if(produces(type, good))
        return ChainPlace{ChainRole::Producer, type, 0};
    if(const std::optional<unsigned> links = getConsumeLinks(good, type, depth.down))
        return ChainPlace{ChainRole::Consumer, type, static_cast<int>(*links)};
    if(depth.up > 0)
    {
        if(const std::optional<unsigned> links = getSupplyLinks(good, type, depth.up))
            return ChainPlace{ChainRole::Supplier, type, -static_cast<int>(*links)};
    }
    return ChainPlace{ChainRole::None, type, 0};
}

ChainPlace getStorePlace(const BuildingType type)
{
    return ChainPlace{ChainRole::Store, type, 1};
}

Category getCategory(const GoodType good)
{
    switch(convertShields(good))
    {
        case GoodType::Wood:
        case GoodType::Boards:
        case GoodType::Stones: return Category::BuildingMaterials;
        case GoodType::Grain:
        case GoodType::Flour:
        case GoodType::Bread:
        case GoodType::Fish:
        case GoodType::Meat:
        case GoodType::Ham:
        case GoodType::Water:
        case GoodType::WaterEmpty:
        case GoodType::Beer:
        case GoodType::Grapes:
        case GoodType::Wine: return Category::Food;
        case GoodType::Coal:
        case GoodType::IronOre:
        case GoodType::Iron:
        case GoodType::Gold:
        case GoodType::Coins: return Category::Metal;
        case GoodType::Tongs:
        case GoodType::Hammer:
        case GoodType::Axe:
        case GoodType::Saw:
        case GoodType::PickAxe:
        case GoodType::Shovel:
        case GoodType::Crucible:
        case GoodType::RodAndLine:
        case GoodType::Scythe:
        case GoodType::Cleaver:
        case GoodType::Rollingpin:
        case GoodType::Bow: return Category::Tools;
        case GoodType::Sword:
        case GoodType::ShieldRomans:
        case GoodType::ShieldVikings:
        case GoodType::ShieldAfricans:
        case GoodType::ShieldJapanese:
        case GoodType::Armor: return Category::Weapons;
        case GoodType::Boat:
        case GoodType::Skins:
        case GoodType::Leather:
        case GoodType::Nothing: break;
    }
    return Category::Other;
}

std::vector<GoodType> getGoodsOf(const Category category)
{
    std::vector<GoodType> result;
    std::ranges::copy_if(GOODS, std::back_inserter(result),
                         [category](const GoodType good) { return getCategory(good) == category; });
    return result;
}

std::string getCategoryName(const Category category)
{
    switch(category)
    {
        case Category::BuildingMaterials: return _("Building materials");
        case Category::Food: return _("Food");
        case Category::Metal: return _("Metal");
        case Category::Tools: return _("Tools");
        case Category::Weapons: return _("Weapons");
        case Category::Other: break;
    }
    return _("Other");
}

void toggleGood(const GoodType good)
{
    const GoodType general = convertShields(good);
    RTTR_Assert(std::ranges::find(GOODS, general) != GOODS.end());
    std::vector<GoodType>& goods = startPick();
    lastCategory().reset();
    if(const auto it = std::ranges::find(goods, general); it != goods.end())
    {
        goods.erase(it);
        std::erase(pickOrder(), general);
    } else
    {
        goods.push_back(general);
        sortGoods(goods);
        addToPickOrder(general);
    }
}

void toggleCategory(const Category category)
{
    const bool isChosenBefore = isCategoryChosen(category);
    std::vector<GoodType>& goods = startPick();
    if(isChosenBefore)
    {
        if(lastCategory() == category)
            lastCategory().reset();
    } else
        lastCategory() = category;
    for(const GoodType good : getGoodsOf(category))
    {
        const auto it = std::ranges::find(goods, good);
        if(isChosenBefore)
        {
            goods.erase(it);
            std::erase(pickOrder(), good);
        } else
        {
            if(it == goods.end())
                goods.push_back(good);
            addToPickOrder(good);
        }
    }
    sortGoods(goods);
}

bool isCategoryChosen(const Category category)
{
    const std::vector<GoodType> ofCategory = getGoodsOf(category);
    return !ofCategory.empty() && std::ranges::all_of(ofCategory, [](const GoodType good) { return isChosen(good); });
}

void resetPicked()
{
    picked().reset();
    pickOrder().clear();
    lastCategory().reset();
}

std::optional<Category> getLastPickedCategory()
{
    if(!picked() || !lastCategory() || !isCategoryChosen(*lastCategory()))
        return std::nullopt;
    return lastCategory();
}

std::optional<GoodType> getLastPicked()
{
    if(!picked())
        return std::nullopt;
    const std::vector<GoodType>& order = pickOrder();
    for(auto it = order.rbegin(); it != order.rend(); ++it)
    {
        if(helpers::contains(*picked(), *it))
            return *it;
    }
    return std::nullopt;
}

std::vector<GoodType> getGoods()
{
    return picked() ? *picked() : getRegisterGoods();
}

bool isChosen(const GoodType good)
{
    return helpers::contains(getGoods(), convertShields(good));
}

void mergePlaces(PlaceTable& into, const PlaceTable& from)
{
    // Producers first, then the suppliers nearest the producers, then the consumers
    const auto rank = [](const ChainPlace& place) {
        switch(place.role)
        {
            case ChainRole::Producer: return 0;
            case ChainRole::Supplier: return -place.stage;
            case ChainRole::Consumer:
                return std::numeric_limits<int>::max() - 1 - static_cast<int>(MAX_DEPTH) + place.stage;
            case ChainRole::Store: return std::numeric_limits<int>::max() - 1;
            case ChainRole::None: break;
        }
        return std::numeric_limits<int>::max();
    };
    for(const BuildingType type : helpers::EnumRange<BuildingType>{})
    {
        if(rank(from[type]) < rank(into[type]))
            into[type] = from[type];
    }
}

ChainRole getRole(const GoodType good, const BuildingType type, const Depth depth)
{
    return getPlace(good, type, depth).role;
}

PlaceTable getChainPlaces(const GoodType good, const Depth depth, const std::function<bool(BuildingType)>& has)
{
    PlaceTable places;
    for(const BuildingType type : helpers::EnumRange<BuildingType>{})
    {
        places[type] = getPlace(good, type, depth);
        if(!has(type))
            places[type].role = ChainRole::None;
    }
    // The suppliers link by link away from the producers: kept where a building of the link before is kept
    for(int stage = -1; stage >= -static_cast<int>(depth.up); stage--)
    {
        for(const BuildingType type : helpers::EnumRange<BuildingType>{})
        {
            ChainPlace& place = places[type];
            if(place.role != ChainRole::Supplier || place.stage != stage)
                continue;
            bool isDelivering = false;
            for(const BuildingType to : helpers::EnumRange<BuildingType>{})
                isDelivering =
                  isDelivering || (places[to].role != ChainRole::None && isNextLink(good, place, places[to]));
            if(!isDelivering)
                place.role = ChainRole::None;
        }
    }
    // (a consumer after the first link only where a building of the player makes what it needs)
    for(int stage = 2; stage <= static_cast<int>(depth.down); stage++)
    {
        for(const BuildingType type : helpers::EnumRange<BuildingType>{})
        {
            ChainPlace& place = places[type];
            if(place.role != ChainRole::Consumer || place.stage != stage)
                continue;
            bool isFed = false;
            for(const BuildingType from : helpers::EnumRange<BuildingType>{})
                isFed = isFed || (places[from].role != ChainRole::None && isNextLink(good, places[from], place));
            if(!isFed)
                place.role = ChainRole::None;
        }
    }
    return places;
}

float getLinkShare(const int stage)
{
    const int beyondFirst = std::abs(stage) - 1;
    return beyondFirst > 0 ? std::pow(FARTHER_LINK_SHARE, static_cast<float>(beyondFirst)) : 1.f;
}

bool isNextLink(const GoodType good, const ChainPlace& from, const ChainPlace& to)
{
    switch(from.role)
    {
        case ChainRole::Supplier:
        {
            if(to.stage != from.stage + 1 || (to.role != ChainRole::Supplier && to.role != ChainRole::Producer))
                return false;
            const auto* made = boost::variant2::get_if<GoodType>(&BLD_WORK_DESC[from.type].producedWare);
            return made && needs(to.type, *made) && !(BuildingProperties::isMine(to.type) && isProvision(*made));
        }
        case ChainRole::Producer:
            return (to.role == ChainRole::Consumer && to.stage == 1) || to.role == ChainRole::Store;
        case ChainRole::Consumer:
        {
            if(to.role == ChainRole::Consumer && to.stage == from.stage + 1)
            {
                const std::vector<GoodType> made = getProducts(from.type);
                return std::ranges::any_of(made, [&to](const GoodType g) { return needs(to.type, g); })
                       && !BuildingProperties::isMine(from.type);
            }
            if(from.stage != 1)
                return false;
            return (to.role == ChainRole::Producer && produces(to.type, good)) || to.role == ChainRole::Store;
        }
        case ChainRole::Store:
        case ChainRole::None: break;
    }
    return false;
}

std::vector<std::pair<size_t, size_t>>
getLinks(const GoodType good, const std::vector<ChainPlace>& places,
         const std::function<std::optional<unsigned>(size_t from, size_t to)>& distance)
{
    std::vector<std::pair<size_t, size_t>> links;
    for(size_t i = 0; i < places.size(); i++)
    {
        std::optional<std::pair<unsigned, size_t>> nearest;
        for(size_t j = 0; j < places.size(); j++)
        {
            if(i == j || !isNextLink(good, places[i], places[j]))
                continue;
            const std::optional<unsigned> length = distance(i, j);
            if(length && (!nearest || *length < nearest->first))
                nearest = std::make_pair(*length, j);
        }
        if(!nearest)
            continue;
        const std::pair<size_t, size_t> link(std::min(i, nearest->second), std::max(i, nearest->second));
        if(std::ranges::find(links, link) == links.end())
            links.push_back(link);
    }
    return links;
}

Params getParams()
{
    const auto share = [](const reg::Key key) { return static_cast<float>(reg::value(key)) / 100.f; };
    const auto links = [](const reg::Key key) {
        return static_cast<unsigned>(std::clamp(reg::value(key), 0, static_cast<int>(MAX_DEPTH)));
    };
    return Params{Depth{links(reg::Key::far_view_goods_up), links(reg::Key::far_view_goods_down)},
                  share(reg::Key::far_view_goods_threads_percent), share(reg::Key::far_view_goods_tint_percent)};
}

std::vector<ChainMember> getChainMembers(const GamePlayer& player, const GoodType good, const PlaceTable& places,
                                         const size_t max)
{
    std::vector<ChainMember> members;
    const auto add = [&members](const noBaseBuilding& building, const ChainPlace& place) {
        if(place.role != ChainRole::None)
            members.push_back(ChainMember{&building, place});
    };
    const BuildingRegister& reg = player.getBuildingRegister();
    for(const BuildingType type : helpers::EnumRange<BuildingType>{})
    {
        if(places[type].role == ChainRole::None || BuildingProperties::isMilitary(type))
            continue;
        for(const nobUsual* building : reg.getBuildings(type))
            add(*building, places[type]);
    }
    // Coins go to the military buildings
    if(good == GoodType::Coins)
    {
        for(const nobMilitary* building : reg.getMilitaryBuildings())
        {
            if(takesCoins(building->isGoldDisabledVirtual(), building->getNumCoins()))
                add(*building, places[building->getBuildingType()]);
        }
    }
    for(const nobBaseWarehouse* store : reg.getStorehouses())
    {
        if(getStored(*store, good) > 0)
            add(*store, getStorePlace(store->getBuildingType()));
    }
    std::ranges::stable_sort(members, {}, [](const ChainMember& member) { return std::abs(member.place.stage); });
    if(members.size() > max)
        members.resize(max);
    return members;
}

bool takesCoins(const bool isGoldDisabled, const unsigned numCoins)
{
    return !isGoldDisabled || numCoins > 0;
}

std::vector<ChainPlace> getChainTypes(const std::vector<GoodType>& goods, const Depth depth)
{
    PlaceTable places;
    for(const GoodType good : goods)
        mergePlaces(places, getChainPlaces(good, depth, [](BuildingType) { return true; }));
    std::vector<ChainPlace> types;
    std::ranges::copy_if(places, std::back_inserter(types),
                         [](const ChainPlace& place) { return place.role != ChainRole::None; });
    std::ranges::stable_sort(types, {}, [](const ChainPlace& place) { return place.stage; });
    return types;
}

unsigned getRoleColor(const ChainRole role)
{
    switch(role)
    {
        case ChainRole::Producer: return PRODUCER_COLOR;
        case ChainRole::Supplier: return SUPPLIER_COLOR;
        case ChainRole::Consumer: return CONSUMER_COLOR;
        case ChainRole::Store: return STORE_COLOR;
        case ChainRole::None: break;
    }
    return 0;
}

std::vector<Spot> GoodsRenderer::getSpots(const BuildingFacts& building) const
{
    if(building.kind != BuildingFacts::Kind::Chain || building.role == ChainRole::None)
        return {};
    float strength = tint_ * getLinkShare(building.stage);
    if(building.role == ChainRole::Store)
        strength *= STORE_LEAST_SHARE
                    + ((1.f - STORE_LEAST_SHARE)
                       * std::min(1.f, static_cast<float>(building.stored) / static_cast<float>(STORE_FULL_PIECES)));
    return {Spot{building.x, building.y - BUILDING_CENTRE_UP, ROLE_RADIUS_NODES * NODE_WIDTH, strength,
                 getRoleColor(building.role)}};
}

bool isLit(const unsigned viewerId, const unsigned ownerId, const std::optional<GoodType> good)
{
    return good && isOwnLand(viewerId, ownerId + 1u) && isChosen(*good);
}

Spot getWareSpot(const float x, const float y, const bool isCarried)
{
    const float up = isCarried ? CARRIED_WARE_UP : LYING_WARE_UP;
    return Spot{x, y - up, WARE_RADIUS_NODES * NODE_WIDTH, getParams().tint * WARE_SHARE, WARE_COLOR};
}

void beginFrame()
{
    frameState().flags.clear();
}

void addFlag(const MapPoint pt, const PointF& pos)
{
    Frame& f = frameState();
    f.flags[(static_cast<unsigned>(pt.y) << 16u) | pt.x] = DrawnFlag{pt, pos};
}

void drawThreads(const frame::FrameContext& context, const GameWorldBase& world)
{
    Frame& f = frameState();
    const float opacity = getParams().threads;
    if(!showsGoodsPlan() || f.flags.empty() || opacity <= 0.f || !mapLook::isGlowing(context))
        return;
    const auto keyOf = [](const MapPoint pt) { return (static_cast<unsigned>(pt.y) << 16u) | pt.x; };
    // The way from node a to node b the short way across the edge of the map
    const Position mapSize(world.getWidth() * TR_W, world.getHeight() * TR_H);
    const auto getWay = [&](const MapPoint a, const MapPoint b) {
        Position way = world.getNodePos(b) - world.getNodePos(a);
        way.x = wrapShortest(way.x, mapSize.x);
        way.y = wrapShortest(way.y, mapSize.y);
        return PointF(static_cast<float>(way.x), static_cast<float>(way.y));
    };
    const double seconds = overlay::getSeconds();
    const auto time = static_cast<float>(std::fmod(seconds, 1000.0));
    const float scale = context.world.zoom * context.world.screenPerView;
    const chronicleEffects::Transform same = [](const PointF p) { return p; };
    glPushAttrib(GL_COLOR_BUFFER_BIT | GL_ENABLE_BIT | GL_CURRENT_BIT);
    glEnable(GL_BLEND);
    // The threads shine: their light is added to the map
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    for(const blueprint::GoldSegment& segment : blueprint::getGoldSegments())
    {
        if(segment.nodes.size() < 2)
            continue;
        // The first node of the way placed from a drawn flag: one of its ends, else any (those off the screen are not)
        const auto placeFirst = [&]() {
            for(const MapPoint end : {segment.nodes.front(), segment.nodes.back()})
            {
                if(const auto it = f.flags.find(keyOf(end)); it != f.flags.end())
                    return it->second.pos + getWay(end, segment.nodes.front());
            }
            const DrawnFlag& any = f.flags.begin()->second;
            return any.pos + getWay(any.pt, segment.nodes.front());
        };
        PointF pos = placeFirst();
        const std::vector<chronicleEffects::Strand> strands =
          chronicleEffects::getStrandsBetween(segment.nodes.front(), segment.nodes.back(), time);
        const uiTokens::Rgba color = tok::withAlpha(THREAD_GOLD, opacity * segment.share);
        for(const auto& [a, b] : blueprint::getThreadPieces(segment))
        {
            const PointF next = pos + getWay(a, b);
            for(const chronicleEffects::Strand& strand : strands)
                chronicleEffects::drawStrand(strand, pos, next, time, same, THREAD_SIZE, color, scale);
            pos = next;
        }
    }
    glPopAttrib();
}

} // namespace graphicsMod::farView::goods
