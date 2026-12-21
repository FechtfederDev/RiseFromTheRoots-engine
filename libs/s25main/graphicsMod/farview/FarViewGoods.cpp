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
#include "mygettext/mygettext.h"
#include "world/GameWorldBase.h"
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include "gameData/GoodConsts.h"
#include "gameData/MapConsts.h"
#include "gameData/ShieldConsts.h"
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

    bool produces(const BuildingType type, const GoodType good)
    {
        const auto* made = boost::variant2::get_if<GoodType>(&BLD_WORK_DESC[type].producedWare);
        return made && *made == good;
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

    unsigned getStored(const nobBaseWarehouse& store, const GoodType good) { return store.getInventory()[good]; }
} // namespace

namespace {
    /// The good chosen in the window (none: the good of the register); a category chosen in the window is the register
    /// far_view_goods_category, so scenes can choose one
    std::optional<GoodType>& windowGood()
    {
        static std::optional<GoodType> good;
        return good;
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
    if(const std::optional<Category> category = getChosenCategory())
        return getCategoryName(*category);
    return _(WARE_NAMES[windowGood().value_or(getGood())]);
}

void choose(const int step)
{
    windowGood().reset();
    setCategoryValue(0);
    const auto num = static_cast<int>(CHOICES.size());
    const auto at = std::ranges::find(CHOICES, getGood()) - CHOICES.begin();
    switches::setByKey(reg::entry(reg::Key::far_view_goods).key, static_cast<int>((((at + step) % num) + num) % num));
}

ChainPlace getPlace(const GoodType good, const BuildingType type, const unsigned maxLinks)
{
    if(produces(type, good))
        return ChainPlace{ChainRole::Producer, type, 0};
    if(needs(type, good))
        return ChainPlace{ChainRole::Consumer, type, 1};
    if(maxLinks > 0)
    {
        if(const std::optional<unsigned> links = getSupplyLinks(good, type, maxLinks))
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

void chooseGood(const GoodType good)
{
    RTTR_Assert(std::ranges::find(GOODS, convertShields(good)) != GOODS.end());
    windowGood() = convertShields(good);
    setCategoryValue(0);
}

void chooseCategory(const Category category)
{
    windowGood().reset();
    setCategoryValue(static_cast<int>(category) + 1);
}

std::optional<Category> getChosenCategory()
{
    const int value = reg::value(reg::Key::far_view_goods_category);
    if(value < 1 || value > static_cast<int>(NUM_CATEGORIES))
        return std::nullopt;
    return static_cast<Category>(value - 1);
}

std::vector<GoodType> getGoods()
{
    if(const std::optional<Category> category = getChosenCategory())
        return getGoodsOf(*category);
    return {windowGood().value_or(getGood())};
}

bool isChosen(const GoodType good)
{
    const GoodType general = convertShields(good);
    if(const std::optional<Category> category = getChosenCategory())
        return std::ranges::find(GOODS, general) != GOODS.end() && getCategory(general) == *category;
    return general == windowGood().value_or(getGood());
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

ChainRole getRole(const GoodType good, const BuildingType type, const unsigned maxLinks)
{
    return getPlace(good, type, maxLinks).role;
}

PlaceTable getChainPlaces(const GoodType good, const unsigned maxLinks, const std::function<bool(BuildingType)>& has)
{
    PlaceTable places;
    for(const BuildingType type : helpers::EnumRange<BuildingType>{})
    {
        places[type] = getPlace(good, type, maxLinks);
        if(!has(type))
            places[type].role = ChainRole::None;
    }
    // The suppliers link by link away from the producers: kept where a building of the link before is kept
    for(int stage = -1; stage >= -static_cast<int>(maxLinks); stage--)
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
    return places;
}

float getLinkShare(const int stage)
{
    const int beyondFirst = -stage - 1;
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
        case ChainRole::Producer: return to.role == ChainRole::Consumer || to.role == ChainRole::Store;
        case ChainRole::Consumer:
            return (to.role == ChainRole::Producer && produces(to.type, good)) || to.role == ChainRole::Store;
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
    return Params{static_cast<unsigned>(reg::value(reg::Key::far_view_goods_links)),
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
            add(*building, places[building->getBuildingType()]);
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
