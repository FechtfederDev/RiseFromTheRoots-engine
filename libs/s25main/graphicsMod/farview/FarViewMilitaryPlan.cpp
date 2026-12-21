// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewMilitaryPlan.h"
#include "Loader.h"
#include "RTTR_Assert.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewMapTable.h"
#include "graphicsMod/farview/FarViewMilitary.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/maplook/MapLook.h"
#include "helpers/EnumArray.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "gameData/BuildingProperties.h"
#include <algorithm>
#include <cmath>

namespace graphicsMod::farView::militaryPlan {

namespace {
    /// The light under a building: its radius in nodes with a single private and how much it grows to the full power,
    /// and its share with a single private and at the full power (a white of 1 would wash out the ground)
    constexpr float GLOW_LEAST_NODES = 1.2f;
    constexpr float GLOW_GROWTH_NODES = 1.8f;
    constexpr float GLOW_LEAST_SHARE = 0.3f;
    constexpr float GLOW_FULL_SHARE = 0.8f;
    constexpr unsigned GLOW_COLOR = 0xFFFFFFFF;
    /// Radius in world pixels of the light or the circle under a building of a power from 0 to 1
    float getGlowRadius(const float power) { return (GLOW_LEAST_NODES + GLOW_GROWTH_NODES * power) * NODE_WIDTH; }
    /// The circle of the map table: pale bronze, engraved light on the slate
    constexpr unsigned RUNE_COLOR = 0xFFF2D49A;
    /// The middle of the ground of a building from its foot in world pixels, for each nation (Africans, Japanese,
    /// Romans, Vikings, Babylonians) a hut, a house, a castle and a harbour: the middle between the left and the right
    /// corner of the ground the building stands on, measured on the pictures of the original (a hut the mean of the
    /// barracks and the guardhouse, a castle that of the fortress and the headquarters). In front of it the circle
    /// shows as much as behind it. Below the foot is positive.
    struct GroundMiddle
    {
        float x, y;
    };
    constexpr helpers::EnumArray<std::array<GroundMiddle, 4>, Nation> GROUND_MIDDLES = {{
      {{{7.f, 2.f}, {4.f, 2.f}, {-13.f, -3.f}, {-16.f, 7.f}}},
      {{{2.f, 1.f}, {2.f, -1.f}, {-9.f, -1.f}, {-2.f, 6.f}}},
      {{{1.f, 1.f}, {-6.f, -2.f}, {-13.f, -3.f}, {-8.f, -7.f}}},
      {{{-5.f, 3.f}, {-3.f, 4.f}, {-14.f, 3.f}, {0.f, 3.f}}},
      {{{4.f, 2.f}, {0.f, 10.f}, {-19.f, -4.f}, {-6.f, 7.f}}},
    }};
    /// The band of a catapult: brick red, it is the reach of danger
    constexpr unsigned BAND_COLOR = 0xFFD2643C;
    /// A soldier walking: a light the size of a carried ware (FarViewGoods) round his body
    constexpr float SOLDIER_RADIUS_NODES = 0.7f;
    constexpr float SOLDIER_SHARE = 0.9f;
    constexpr unsigned SOLDIER_COLOR = 0xFFF4F6FF;
    /// On the map table its light is fainter: a spot as bright as on the plan would read as the light of a building
    constexpr float SOLDIER_TABLE_SHARE = 0.55f;
    constexpr float SOLDIER_UP = 10.f;
    /// The light of an enemy soldier at its full share: a little stronger than the own on the map table, a colour of
    /// a player is darker than its bronze
    constexpr float ENEMY_SOLDIER_SHARE = 0.7f;
    /// The first of the bitmaps of the ranks in the map textures (as the window of a military building draws them)
    constexpr unsigned RANK_TEXTURE = 2321;
    /// Pixels of the screen between two symbols of the troops and between the row of them and the building below
    constexpr float SYMBOL_GAP_PX = 1.f;
    constexpr float SYMBOL_LIFT_PX = 6.f;
    /// Near the symbols grow with the world: from the zoom where a pixel of a bitmap is this many pixels of the world
    /// in the size of the window (zoom 1), further out they keep the size of the window
    constexpr float SYMBOL_WORLD_PX = 1.f;

    struct Troops
    {
        PointF top;
        std::array<unsigned, NUM_RANKS> soldiersByRank;
    };
    std::vector<Troops>& frameTroops()
    {
        static std::vector<Troops> troops;
        return troops;
    }
} // namespace

Params getParams()
{
    const auto share = [](const reg::Key key) { return static_cast<float>(reg::value(key)) / 100.f; };
    const mapTable::Params table = mapTable::getParams();
    return Params{share(reg::Key::far_view_military_glow_percent),
                  share(reg::Key::far_view_military_band_percent),
                  share(reg::Key::far_view_military_troops_percent),
                  mapTable::hasRuneCircle(table),
                  reg::value(reg::Key::far_view_military_band_rim) > 0,
                  table.hasNationOrnament,
                  reachPulse::getParams()};
}

bool isMilitaryType(const BuildingType type)
{
    return BuildingProperties::isMilitary(type) || type == BuildingType::Catapult || type == BuildingType::LookoutTower;
}

bool isStoreType(const BuildingType type)
{
    return type == BuildingType::Headquarters || type == BuildingType::Storehouse
           || type == BuildingType::HarborBuilding;
}

namespace {
    Choice& choice()
    {
        static Choice chosen;
        return chosen;
    }
} // namespace

const Choice& getChoice()
{
    return choice();
}

void chooseType(const BuildingType type)
{
    RTTR_Assert(isMilitaryType(type));
    std::set<BuildingType>& types = choice().types;
    if(!types.erase(type))
        types.insert(type);
}

void chooseRank(const unsigned rank)
{
    RTTR_Assert(rank < NUM_RANKS);
    std::set<unsigned>& ranks = choice().ranks;
    if(!ranks.erase(rank))
        ranks.insert(rank);
}

void clearChoice()
{
    choice() = Choice{};
}

bool isHighlighted(const unsigned viewerId, const unsigned ownerId, const BuildingType type,
                   const std::array<unsigned, NUM_RANKS>& soldiersByRank, const Choice& choice, const bool isMapTable)
{
    if(!isOwnLand(viewerId, ownerId + 1u))
        return false;
    if(choice.isEmpty())
        return isMilitaryType(type) || (isMapTable && type == BuildingType::Headquarters);
    if(choice.hasType(type))
        return true;
    if(!isMilitaryType(type) && !isStoreType(type))
        return false;
    for(const unsigned rank : choice.ranks)
    {
        if(soldiersByRank[rank] > 0)
            return true;
    }
    return false;
}

namespace {
    /// The circle of the map table under a building of a power above 0 to 1, as strong as its power
    Spot getCircle(const bool hasNationOrnament, const BuildingFacts& building, const float power)
    {
        const PointF middle = PointF(building.x, building.y) + getGroundMiddle(building.size, building.nation);
        const float radius = packRadiusAndPhase(getGlowRadius(power), building.pulsePhase);
        const SpotKind kind = mapTable::getCircleKind(hasNationOrnament, building.nation);
        return Spot{middle.x, middle.y, radius, power, RUNE_COLOR, kind};
    }

    /// The plain white light on the ground under a building of a power above 0 to 1
    Spot getGroundLight(const float glow, const BuildingFacts& building, const float power)
    {
        const PointF middle = PointF(building.x, building.y) + getGroundMiddle(building.size, building.nation);
        return Spot{middle.x, middle.y, getGlowRadius(power),
                    glow * (GLOW_LEAST_SHARE + ((GLOW_FULL_SHARE - GLOW_LEAST_SHARE) * power)), GLOW_COLOR};
    }
} // namespace

Spot getHeadquartersCircle(const bool hasNationOrnament, const BuildingFacts& building)
{
    Spot circle = getCircle(hasNationOrnament, building, HEADQUARTERS_POWER);
    circle.color = building.color;
    circle.risesInColor = true;
    return circle;
}

std::vector<Spot> PlanRenderer::getSpots(const BuildingFacts& building) const
{
    switch(building.kind)
    {
        case BuildingFacts::Kind::Military:
        {
            const float power = getMilitaryStrength(building.soldiersByRank);
            if(power <= 0.f || params_.glow <= 0.f)
                return {};
            if(params_.hasRuneCircle)
                return {getCircle(params_.hasNationOrnament, building, power)};
            return {getGroundLight(params_.glow, building, power)};
        }
        case BuildingFacts::Kind::Headquarters:
            if(params_.glow <= 0.f)
                return {};
            if(params_.hasRuneCircle)
                return {getHeadquartersCircle(params_.hasNationOrnament, building)};
            return {getGroundLight(params_.glow, building, HEADQUARTERS_POWER)};
        case BuildingFacts::Kind::Catapult:
            if(reachPulse::isShown(params_.pulse, params_.hasBandRim))
                return {reachPulse::getSpot(params_.pulse, building.x, building.y, CATAPULT_REACH_NODES,
                                            building.pulsePhase, BAND_COLOR)};
            return {Spot{building.x, building.y, CATAPULT_REACH_NODES, params_.band, BAND_COLOR,
                         params_.hasBandRim ? SpotKind::BandRim : SpotKind::Band}};
        case BuildingFacts::Kind::Production:
        case BuildingFacts::Kind::Chain: break;
    }
    return {};
}

Spot getSoldierSpot(const Params& params, const float x, const float y)
{
    if(params.hasRuneCircle)
        return Spot{x, y - SOLDIER_UP, SOLDIER_RADIUS_NODES * NODE_WIDTH, SOLDIER_TABLE_SHARE, RUNE_COLOR};
    return Spot{x, y - SOLDIER_UP, SOLDIER_RADIUS_NODES * NODE_WIDTH, SOLDIER_SHARE, SOLDIER_COLOR};
}

Spot getEnemySoldierSpot(const float share, const float x, const float y, const unsigned color)
{
    RTTR_Assert(share > 0.f && share <= 1.f);
    return Spot{x, y - SOLDIER_UP, SOLDIER_RADIUS_NODES * NODE_WIDTH, ENEMY_SOLDIER_SHARE * share, color};
}

std::vector<SymbolPlace> getSymbolPlaces(const PointF& top, const std::array<unsigned, NUM_RANKS>& soldiersByRank,
                                         const float width, const float step)
{
    std::vector<SymbolPlace> places;
    unsigned count = 0;
    for(const unsigned soldiers : soldiersByRank)
        count += soldiers;
    if(count == 0)
        return places;
    const float rowWidth = width + step * static_cast<float>(count - 1);
    float x = top.x - (rowWidth / 2.f) + (width / 2.f);
    for(unsigned rank = NUM_RANKS; rank-- > 0;)
    {
        for(unsigned i = 0; i < soldiersByRank[rank]; i++)
        {
            places.push_back(SymbolPlace{rank, PointF(x, top.y)});
            x += step;
        }
    }
    return places;
}

void beginFrame()
{
    frameTroops().clear();
    mapTable::forgetPulses();
}

PointF getGroundMiddle(const BuildingQuality size, const Nation nation)
{
    unsigned column = 0;
    switch(size)
    {
        case BuildingQuality::Nothing:
        case BuildingQuality::Flag:
        case BuildingQuality::Mine:
        case BuildingQuality::Hut: column = 0; break;
        case BuildingQuality::House: column = 1; break;
        case BuildingQuality::Castle: column = 2; break;
        case BuildingQuality::Harbor: column = 3; break;
    }
    const GroundMiddle& middle = GROUND_MIDDLES[nation][column];
    return PointF(middle.x, middle.y);
}

float getTopHeight(const BuildingQuality size)
{
    switch(size)
    {
        case BuildingQuality::Castle:
        case BuildingQuality::Harbor: return 60.f;
        case BuildingQuality::House: return 44.f;
        case BuildingQuality::Nothing:
        case BuildingQuality::Flag:
        case BuildingQuality::Mine:
        case BuildingQuality::Hut: return 32.f;
    }
    return 32.f;
}

void addTroops(const PointF& top, const std::array<unsigned, NUM_RANKS>& soldiersByRank)
{
    frameTroops().push_back(Troops{top, soldiersByRank});
}

void drawTroops(const frame::FrameContext& context)
{
    const float scale = getParams().troopsScale;
    if(!showsMilitaryPlan() || frameTroops().empty() || scale <= 0.f || !mapLook::isGlowing(context))
        return;
    // The symbols keep the size of the window of a building (one pixel of a bitmap is scale pixels of the interface),
    // near they grow with the world
    const float perPixel = scale * std::max(1.f / context.world.zoom, SYMBOL_WORLD_PX);
    std::array<glArchivItem_Bitmap*, NUM_RANKS> bitmaps{};
    for(unsigned rank = 0; rank < NUM_RANKS; rank++)
        bitmaps[rank] = LOADER.getMapImage(RANK_TEXTURE + rank);
    const glArchivItem_Bitmap* widest =
      *std::max_element(bitmaps.begin(), bitmaps.end(),
                        [](const auto* a, const auto* b) { return (a ? a->getWidth() : 0) < (b ? b->getWidth() : 0); });
    if(!widest)
        return;
    const float width = static_cast<float>(widest->getWidth()) * perPixel;
    const float step = width + SYMBOL_GAP_PX * perPixel;
    for(const Troops& troops : frameTroops())
    {
        for(const SymbolPlace& place : getSymbolPlaces(troops.top, troops.soldiersByRank, width, step))
        {
            glArchivItem_Bitmap* bmp = bitmaps[place.rank];
            if(!bmp)
                continue;
            const Extent size(static_cast<unsigned>(std::lround(static_cast<float>(bmp->getWidth()) * perPixel)),
                              static_cast<unsigned>(std::lround(static_cast<float>(bmp->getHeight()) * perPixel)));
            const DrawPoint origin(
              static_cast<int>(std::lround(place.centre.x - (static_cast<float>(size.x) / 2.f))),
              static_cast<int>(std::lround(place.centre.y - (SYMBOL_LIFT_PX * perPixel) - static_cast<float>(size.y))));
            bmp->drawFull(Rect(origin, size));
        }
    }
}

} // namespace graphicsMod::farView::militaryPlan
