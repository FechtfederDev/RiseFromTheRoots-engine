// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewGame.h"
#include "CaptureMask.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "TerrainRenderer.h"
#include "Ware.h"
#include "buildings/noBaseBuilding.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobMilitary.h"
#include "buildings/nobUsual.h"
#include "figures/noFigure.h"
#include "figures/nofActiveSoldier.h"
#include "figures/nofCarrier.h"
#include "figures/nofPassiveSoldier.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewBlueprint.h"
#include "graphicsMod/farview/FarViewEconomy.h"
#include "graphicsMod/farview/FarViewGoods.h"
#include "graphicsMod/farview/FarViewMapTable.h"
#include "graphicsMod/farview/FarViewMilitary.h"
#include "graphicsMod/farview/FarViewMilitaryPlan.h"
#include "graphicsMod/farview/FarViewMilitaryZones.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewOverlay.h"
#include "graphicsMod/farview/FarViewReachHover.h"
#include "graphicsMod/farview/FarViewReachPulse.h"
#include "graphicsMod/farview/FarViewRenderer.h"
#include "graphicsMod/farview/FarViewThreads.h"
#include "graphicsMod/farview/FarViewWorkshopCauses.h"
#include "graphicsMod/farview/FarViewWorkshopChain.h"
#include "graphicsMod/farview/FarViewWorkshops.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/maplook/MapLook.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldViewer.h"
#include "nodeObjs/noBase.h"
#include "nodeObjs/noFighting.h"
#include "nodeObjs/noFlag.h"
#include "gameTypes/GO_Type.h"
#include "gameTypes/JobTypes.h"
#include "gameData/MapConsts.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <utility>
#include <vector>

namespace graphicsMod::farView {

namespace {
    /// Opacity of the spots from 0 to 1 (register far_view_opacity in tens of per cent)
    float getOpacity() { return static_cast<float>(reg::value(reg::Key::far_view_opacity)) / 10.f; }

    /// The renderer of the spots of a view, nullptr for none
    const Renderer* getRenderer(const View view)
    {
        // The renderers take their values from the register whenever a frame asks for them
        static EconomyRenderer economy(0.f, 0.f);
        static goods::GoodsRenderer goodsPlan(0.f);
        static militaryPlan::PlanRenderer militaryPlan(militaryPlan::Params{});
        switch(view)
        {
            case View::Military:
                if(!showsMilitaryPlan())
                    break;
                militaryPlan = militaryPlan::PlanRenderer(militaryPlan::getParams());
                return &militaryPlan;
            case View::Economy:
                economy = EconomyRenderer(static_cast<float>(reg::value(reg::Key::far_view_spot_radius)), getOpacity(),
                                          getEconomyLook(), getPlinthParams());
                return &economy;
            case View::Transport:
                if(!showsGoodsPlan())
                    break;
                goodsPlan = goods::GoodsRenderer(goods::getParams().tint);
                return &goodsPlan;
            case View::Off: break;
        }
        return nullptr;
    }

    BuildingFacts getMilitaryFacts(const nobMilitary& building)
    {
        BuildingFacts facts;
        facts.kind = BuildingFacts::Kind::Military;
        for(const nofPassiveSoldier& soldier : building.getTroops())
            facts.soldiersByRank[std::min<unsigned>(soldier.getRank(), NUM_RANKS - 1)]++;
        return facts;
    }

    /// The soldiers standing in a building by their ranks: the troops of a military building, the soldiers in a store,
    /// none in others
    std::array<unsigned, NUM_RANKS> getSoldiers(const noBaseBuilding& building)
    {
        std::array<unsigned, NUM_RANKS> soldiers{};
        switch(building.getGOT())
        {
            case GO_Type::NobMilitary:
                return getMilitaryFacts(static_cast<const nobMilitary&>(building)).soldiersByRank;
            case GO_Type::NobHq:
            case GO_Type::NobStorehouse:
            case GO_Type::NobHarborbuilding:
            {
                const auto& store = static_cast<const nobBaseWarehouse&>(building);
                for(unsigned rank = 0; rank < NUM_RANKS; rank++)
                    soldiers[rank] = store.getInventory()[SOLDIER_JOBS[rank]];
                break;
            }
            default: break;
        }
        return soldiers;
    }

    bool isBuilding(const GO_Type got)
    {
        switch(got)
        {
            case GO_Type::NobMilitary:
            case GO_Type::NobHq:
            case GO_Type::NobStorehouse:
            case GO_Type::NobHarborbuilding: return true;
            default: return isUsualBuilding(got);
        }
    }

    /// The role of a building in the chain of the good of the goods and roads view (a store by what it holds), and
    /// the pieces it holds
    BuildingFacts getChainFacts(const noBaseBuilding& building)
    {
        BuildingFacts facts;
        facts.kind = BuildingFacts::Kind::Chain;
        switch(building.getGOT())
        {
            case GO_Type::NobHq:
            case GO_Type::NobStorehouse:
            case GO_Type::NobHarborbuilding:
            {
                const auto& store = static_cast<const nobBaseWarehouse&>(building);
                facts.stored = 0;
                for(const GoodType good : goods::getGoods())
                    facts.stored += store.getInventory()[good];
                facts.role = facts.stored > 0 ? ChainRole::Store : ChainRole::None;
                break;
            }
            case GO_Type::NobMilitary:
            {
                const auto& military = static_cast<const nobMilitary&>(building);
                const goods::ChainPlace& place = blueprint::getChainPlace(building.getBuildingType());
                const bool isConsuming = goods::takesCoins(military.isGoldDisabledVirtual(), military.getNumCoins());
                facts.role = isConsuming ? place.role : ChainRole::None;
                facts.stage = place.stage;
                break;
            }
            default:
            {
                const goods::ChainPlace& place = blueprint::getChainPlace(building.getBuildingType());
                facts.role = place.role;
                facts.stage = place.stage;
                break;
            }
        }
        return facts;
    }

    /// Nodes the light of a role of the goods and roads view reaches (with a little to spare)
    constexpr float GOODS_GLOW_REACH_NODES = 2.f;

    /// How far in pixels the glow of the view shown reaches from a building, 0 if the view has none
    float getGlowReachPx()
    {
        switch(current())
        {
            case View::Military: return showsMilitaryPlan() ? militaryPlan::CATAPULT_REACH_NODES * NODE_WIDTH : 0.f;
            case View::Economy: return static_cast<float>(reg::value(reg::Key::far_view_spot_radius)) * NODE_WIDTH;
            case View::Transport: return showsGoodsPlan() ? GOODS_GLOW_REACH_NODES * NODE_WIDTH : 0.f;
            default: return 0.f;
        }
    }
} // namespace

namespace {
    /// The goods and roads view as a plan: the own flags for the threads, the own buildings of the chain for the light
    /// of their roles
    void observeChain(const frame::FrameContext& context, goods::Threads& threads, const GameWorldBase& world,
                      const noBase& object, const DrawPoint& pos)
    {
        const unsigned viewerId = context.world.viewer->getPlayerId();
        if(object.getGOT() == GO_Type::Flag)
        {
            const auto& flag = static_cast<const noFlag&>(object);
            if(isOwnLand(viewerId, flag.getPlayer() + 1u))
                threads.addFlag(flag.getPos(), PointF(static_cast<float>(pos.x), static_cast<float>(pos.y)));
            return;
        }
        if(!isBuilding(object.getGOT()))
            return;
        const auto& building = static_cast<const noBaseBuilding&>(object);
        // Only what the viewer owns: the chains of others are no business of the viewer
        if(!isOwnLand(viewerId, building.getPlayer() + 1u))
            return;
        const Renderer* renderer = getRenderer(View::Transport);
        if(!renderer)
            return;
        BuildingFacts facts = getChainFacts(building);
        if(facts.role == ChainRole::None)
            return;
        facts.x = static_cast<float>(pos.x);
        facts.y = static_cast<float>(pos.y);
        facts.color = world.getPlayer(building.getPlayer()).color;
        for(const Spot& spot : renderer->getSpots(facts))
            overlay::add(spot);
    }
} // namespace

namespace {
    /// The military view as a plan: the light and the band of the own military buildings and catapults, the troops for
    /// the symbols over them
    void observeMilitary(const frame::FrameContext& context, const GameWorldBase& world, const noBase& object,
                         const DrawPoint& pos)
    {
        if(object.getGOT() != GO_Type::NobMilitary && !isUsualBuilding(object.getGOT()))
            return;
        const auto& building = static_cast<const noBaseBuilding&>(object);
        const unsigned viewerId = context.world.viewer->getPlayerId();
        // Of the buildings of others at most the mark of an enemy, never their light, band or troops (an enemy seen
        // without the mark is highlighted, HighlightScope)
        if(!isOwnLand(viewerId, building.getPlayer() + 1u))
        {
            const std::optional<Spot> mark = getEnemyMark(
              world, mapTable::getParams(), viewerId, context.world.viewer->getVisibility(building.getPos()), building,
              PointF(static_cast<float>(pos.x), static_cast<float>(pos.y)));
            if(mark)
                overlay::add(*mark);
            return;
        }
        if(!militaryPlan::isHighlighted(context.world.viewer->getPlayerId(), building.getPlayer(),
                                        building.getBuildingType(), getSoldiers(building), militaryPlan::getChoice()))
            return;
        BuildingFacts facts;
        if(object.getGOT() == GO_Type::NobMilitary)
        {
            facts = getMilitaryFacts(static_cast<const nobMilitary&>(object));
            facts.pulsePhase = mapTable::getPulsePhase(object.getObjId(), getMilitaryStrength(facts.soldiersByRank));
            militaryPlan::addTroops(PointF(static_cast<float>(pos.x),
                                           static_cast<float>(pos.y) - militaryPlan::getTopHeight(building.getSize())),
                                    facts.soldiersByRank);
        } else if(building.getBuildingType() == BuildingType::Catapult)
        {
            facts.kind = BuildingFacts::Kind::Catapult;
            const militaryPlan::Params plan = militaryPlan::getParams();
            if(reachPulse::isShown(plan.pulse, plan.hasBandRim))
                facts.pulsePhase = reachPulse::getPhase(plan.pulse, overlay::getSeconds());
        } else
            return;
        const Renderer* renderer = getRenderer(View::Military);
        if(!renderer)
            return;
        facts.x = static_cast<float>(pos.x);
        facts.y = static_cast<float>(pos.y);
        facts.size = building.getSize();
        facts.nation = building.getNation();
        facts.color = world.getPlayer(building.getPlayer()).color;
        for(const Spot& spot : renderer->getSpots(facts))
            overlay::add(spot);
    }
} // namespace

namespace {
    /// Another player the viewer is not allied with
    bool isEnemyPlayer(const GameWorldBase& world, const unsigned viewerId, const unsigned ownerId)
    {
        return !isOwnLand(viewerId, ownerId + 1u) && !world.getPlayer(viewerId).isAlly(ownerId);
    }

    /// A military building or catapult of a player the viewer is not allied with
    bool isEnemyBuilding(const GameWorldBase& world, const unsigned viewerId, const noBaseBuilding& building)
    {
        const bool isMilitary =
          building.getGOT() == GO_Type::NobMilitary || building.getBuildingType() == BuildingType::Catapult;
        return isMilitary && isEnemyPlayer(world, viewerId, building.getPlayer());
    }
} // namespace

float getEnemyHighlight(const GameWorldBase& world, const mapTable::Params& params, const unsigned viewerId,
                        const Visibility visibility, const noBaseBuilding& building)
{
    return mapTable::highlightsEnemy(params, isEnemyBuilding(world, viewerId, building), visibility) ?
             std::min(params.enemies, 1.f) :
             0.f;
}

std::optional<Spot> getEnemyMark(const GameWorldBase& world, const mapTable::Params& params, const unsigned viewerId,
                                 const Visibility visibility, const noBaseBuilding& building, const PointF& foot)
{
    if(!mapTable::marksEnemy(params, isEnemyBuilding(world, viewerId, building), visibility))
        return std::nullopt;
    const PointF middle = foot + militaryPlan::getGroundMiddle(building.getSize(), building.getNation());
    return mapTable::getEnemyMark(params, middle.x, middle.y, world.getPlayer(building.getPlayer()).color);
}

void observeGround(mapTable::GroundTexture& ground, const GameWorldViewer& viewer, const Position& firstPt,
                   const Position& lastPt)
{
    const mapTable::Params params = mapTable::getParams();
    if(!mapTable::needsGround(params))
    {
        ground.setNodes({});
        return;
    }
    const GameWorldBase& world = viewer.getWorld();
    const TerrainRenderer& terrainRenderer = viewer.getTerrainRenderer();
    mapTable::Ground nodes;
    // (a node more on each side: the cells of the grid at the edge reach into the triangles beyond)
    nodes.firstX = firstPt.x - 1;
    nodes.firstY = firstPt.y - 1;
    nodes.columns = static_cast<unsigned>(lastPt.x - firstPt.x + 3);
    const auto rows = static_cast<unsigned>(lastPt.y - firstPt.y + 3);
    std::vector<MapPoint> pts;
    pts.reserve(static_cast<size_t>(nodes.columns) * rows);
    nodes.altitudes.reserve(pts.capacity());
    for(unsigned y = 0; y < rows; y++)
    {
        for(unsigned x = 0; x < nodes.columns; x++)
        {
            const MapPoint pt = terrainRenderer.convertCoords(
              Position(nodes.firstX + static_cast<int>(x), nodes.firstY + static_cast<int>(y)));
            pts.push_back(pt);
            nodes.altitudes.push_back(world.getNode(pt).altitude);
        }
    }
    if(mapTable::showsZones(params))
    {
        nodes.zones = militaryZones::getCodes(viewer, pts);
        for(unsigned i = 0; i < world.getNumPlayers(); i++)
            nodes.colors[i] = world.getPlayer(i).color;
    }
    ground.setNodes(std::move(nodes));
}

bool isHighlightedBuilding(const unsigned viewerId, const noBase& object, const workshopChain::Chain& chain)
{
    // (called for every object drawn: the cheap tests first)
    if(showsMilitaryPlan())
    {
        if(!isBuilding(object.getGOT()))
            return false;
        const auto& building = static_cast<const noBaseBuilding&>(object);
        return militaryPlan::isHighlighted(viewerId, building.getPlayer(), building.getBuildingType(),
                                           getSoldiers(building), militaryPlan::getChoice());
    }
    if(showsGoodsPlan())
    {
        if(!isBuilding(object.getGOT()))
            return false;
        const auto& building = static_cast<const noBaseBuilding&>(object);
        return isOwnLand(viewerId, building.getPlayer() + 1u) && getChainFacts(building).role != ChainRole::None;
    }
    if(showsEconomyPlan())
    {
        if(!isBuilding(object.getGOT()))
            return false;
        // (the partners of the chain keep their colours with the workshops of the chosen types)
        const auto& building = static_cast<const noBaseBuilding&>(object);
        return isOwnLand(viewerId, building.getPlayer() + 1u)
               && ((isUsualBuilding(object.getGOT()) && isHighlightedWorkshop(building.getBuildingType()))
                   || chain.isPartner(building.getPos()));
    }
    return false;
}

HighlightScope::HighlightScope(const frame::FrameContext& context, const noBase& object, const MapPoint pt,
                               const workshopChain::Chain& chain, workshops::ViewState& workshopView)
{
    // (called for every object drawn: the cheap tests first)
    if(!showsPlanLook() || !context.world.viewer || !mapLook::isGlowing(context))
        return;
    if(isHighlightedBuilding(context.world.viewer->getPlayerId(), object, chain))
    {
        isHighlighted_ = true;
        // (the workshops view lets its workshops pulse by their productivity, not the stores of the chain)
        const bool isPulsing = showsEconomyPlan() && isUsualBuilding(object.getGOT());
        mapLook::setHighlight(true, isPulsing ? workshopView.getPulseLevel(static_cast<const nobUsual&>(object)) : 0.f);
        return;
    }
    if(showsMilitaryPlan() && isBuilding(object.getGOT()))
    {
        const auto& building = static_cast<const noBaseBuilding&>(object);
        const GameWorldViewer& viewer = *context.world.viewer;
        const float enemy = getEnemyHighlight(viewer.getWorld(), mapTable::getParams(), viewer.getPlayerId(),
                                              viewer.getVisibility(building.getPos()), building);
        isHighlighted_ = enemy > 0.f;
        if(isHighlighted_)
            mapLook::setHighlight(true, 0.f, enemy);
        return;
    }
    isHighlighted_ = showsEconomyPlan() && workshopView.isLit(context, pt, object);
    if(isHighlighted_)
        mapLook::setHighlight(true);
}

HighlightScope::~HighlightScope()
{
    if(isHighlighted_)
        mapLook::setHighlight(false);
}

namespace {
    /// The bitmaps of the stacks of the chosen goods as the flags draw them (the shields of all nations for a shield)
    const std::vector<const glArchivItem_Bitmap*>& getChosenStacks()
    {
        static std::vector<GoodType> goodsOfStacks;
        static std::vector<const glArchivItem_Bitmap*> stacks;
        std::vector<GoodType> chosen = goods::getGoods();
        if(chosen != goodsOfStacks)
        {
            goodsOfStacks = std::move(chosen);
            stacks.clear();
            for(const GoodType good : helpers::EnumRange<GoodType>{})
            {
                if(!goods::isChosen(good))
                    continue;
                if(const auto* bmp = dynamic_cast<const glArchivItem_Bitmap*>(LOADER.getWareStackTex(good)))
                    stacks.push_back(bmp);
            }
        }
        return stacks;
    }
} // namespace

FlagWaresScope::FlagWaresScope(const frame::FrameContext& context, const noBase& object)
{
    // (called for every object drawn: the cheap tests first)
    if(object.getGOT() != GO_Type::Flag || !showsGoodsPlan() || !context.world.viewer || !mapLook::isGlowing(context))
        return;
    const auto& flag = static_cast<const noFlag&>(object);
    if(flag.getNumWares() == 0 || !isOwnLand(context.world.viewer->getPlayerId(), flag.getPlayer() + 1u))
        return;
    isActive_ = true;
}

FlagWaresScope::~FlagWaresScope()
{
    if(!isActive_)
        return;
    mapLook::setHighlight(false);
}

void FlagWaresScope::lightWare(const glArchivItem_Bitmap& bmp, const Position& origin)
{
    const bool isLit = helpers::contains(getChosenStacks(), &bmp);
    mapLook::setHighlight(isLit);
    if(isLit)
        overlay::add(goods::getWareSpot(static_cast<float>(origin.x), static_cast<float>(origin.y), false));
}

namespace {
    /// Where a figure standing on the node drawn at pos is drawn: walking (or stopped between two nodes) it is as far
    /// on its way as its Draw puts it, with the time of the frame in the GF (noFigure::interpolateWalkDrawPos),
    /// standing it is at the node
    DrawPoint getDrawnPos(const noFigure& figure, const DrawPoint& pos, const bool isStanding)
    {
        if(isStanding || !(figure.isMoving() || figure.isStoppedBetweenNodes()))
            return pos;
        return figure.interpolateWalkDrawPos(pos);
    }

    /// A carrier waiting for a ware or for room at the flag stands (nofCarrier::Draw)
    bool isCarrierStanding(const nofCarrier& carrier)
    {
        return carrier.getCarrierState() == CarrierState::WaitForWare
               || carrier.getCarrierState() == CarrierState::WaitForWareSpace;
    }

    /// A soldier waiting for a fight, around a building or at his flag stands (nofActiveSoldier::Draw); a passive
    /// soldier is drawn walking
    bool isSoldierStanding(const noFigure& soldier)
    {
        using State = nofActiveSoldier::SoldierState;
        constexpr std::array waitingStates{State::WaitingForFight, State::AttackingWaitingAroundBuilding,
                                           State::AttackingWaitingForDefender, State::DefendingWaiting};
        return soldier.getGOT() != GO_Type::NofPassivesoldier
               && helpers::contains(waitingStates, static_cast<const nofActiveSoldier&>(soldier).getState());
    }
} // namespace

CarrierScope::CarrierScope(const frame::FrameContext& context, const noBase& figure, const DrawPoint& pos)
{
    // (called for every figure drawn: the cheap tests first)
    if(figure.getGOT() != GO_Type::NofCarrier || !showsGoodsPlan() || !context.world.viewer
       || !mapLook::isGlowing(context))
        return;
    const auto& carrier = static_cast<const nofCarrier&>(figure);
    const Ware* ware = carrier.getCarriedWare();
    isLit_ = goods::isLit(context.world.viewer->getPlayerId(), carrier.getPlayer(),
                          ware ? std::optional<GoodType>(ware->type) : std::nullopt);
    if(!isLit_)
        return;
    mapLook::setHighlight(true);
    const DrawPoint drawn = getDrawnPos(carrier, pos, isCarrierStanding(carrier));
    overlay::add(goods::getWareSpot(static_cast<float>(drawn.x), static_cast<float>(drawn.y), true));
}

CarrierScope::~CarrierScope()
{
    if(isLit_)
        mapLook::setHighlight(false);
}

bool glowsFlags()
{
    return showsRoadLight();
}

std::optional<SoldierLight> getSoldierLight(const GameWorldBase& world, const SoldierLighting& lighting,
                                            const unsigned viewerId, const unsigned ownerId,
                                            const Visibility visibility, const PointF& foot)
{
    if(isOwnLand(viewerId, ownerId + 1u))
        return SoldierLight{1.f, militaryPlan::getSoldierSpot(lighting.plan, foot.x, foot.y)};
    // Of the others only enemies the viewer sees now: where they walk in the fog of war is no business of him
    if(!mapTable::lightsEnemySoldier(lighting.table, isEnemyPlayer(world, viewerId, ownerId), visibility))
        return std::nullopt;
    const float share = std::min(lighting.table.enemySoldiers, 1.f);
    return SoldierLight{share,
                        militaryPlan::getEnemySoldierSpot(share, foot.x, foot.y, world.getPlayer(ownerId).color)};
}

namespace {
    /// Pixels of the world a fighter stands left or right of the node of his fight, as noFighting::Draw puts his armour
    constexpr int FIGHTER_SIDE_PX = 12;
} // namespace

FightLight::FightLight(const DrawPoint& pos, std::vector<Fighter> fighters) : pos_(pos), fighters_(std::move(fighters))
{}

void FightLight::onSprite(const unsigned playerColor, const frame::SpriteArrays* arrays, const GLsizei numVertices)
{
    // (a sprite without a player colour, the armour of a fighter, belongs to the fighter drawn before it)
    if(playerColor == 0)
        return;
    const auto fighter = helpers::findIf(fighters_, [playerColor](const Fighter& f) { return f.color == playerColor; });
    if(fighter == fighters_.end())
    {
        current_.reset();
        mapLook::setHighlight(false);
        return;
    }
    const auto index = static_cast<size_t>(std::distance(fighters_.begin(), fighter));
    current_ = index;
    if(fighter->light)
        mapLook::setHighlight(true, 0.f, fighter->light->highlight);
    else
        mapLook::setHighlight(false);
    if(helpers::containsIf(drawn_, [index](const Drawn& d) { return d.fighter == index; }))
        return;
    // The side of his sprite: the middle of the quad of its body
    bool isLeft = drawn_.empty();
    if(arrays && arrays->vertices && numVertices >= 4)
    {
        const GLfloat* v = arrays->vertices;
        isLeft = (v[0] + v[2] + v[4] + v[6]) / 4.f < static_cast<float>(pos_.x);
    }
    drawn_.push_back(Drawn{index, isLeft});
}

float FightLight::getHighlight() const
{
    return current_ && fighters_[*current_].light ? fighters_[*current_].light->highlight : 0.f;
}

std::vector<Spot> FightLight::getSpots() const
{
    std::vector<Spot> spots;
    for(size_t i = 0; i < drawn_.size(); i++)
    {
        const std::optional<SoldierLight>& light = fighters_[drawn_[i].fighter].light;
        if(!light)
            continue;
        const bool isLeft = drawn_.size() > 1 ? i == 0 : drawn_[i].isLeft;
        Spot spot = light->spot;
        spot.x += static_cast<float>(isLeft ? -FIGHTER_SIDE_PX : FIGHTER_SIDE_PX);
        spots.push_back(spot);
    }
    return spots;
}

SoldierScope::SoldierScope(const frame::FrameContext& context, const noBase& figure, const DrawPoint& pos,
                           const MapPoint pt)
{
    // (called for every figure drawn: the cheap tests first)
    if(!showsMilitaryPlan() || !context.world.viewer || !mapLook::isGlowing(context))
        return;
    const GameWorldViewer& viewer = *context.world.viewer;
    const GameWorldBase& world = viewer.getWorld();
    switch(figure.getGOT())
    {
        case GO_Type::NofAttacker:
        case GO_Type::NofDefender:
        case GO_Type::NofAggressivedefender:
        case GO_Type::NofPassivesoldier: break;
        case GO_Type::Fighting:
        {
            const auto& fight = static_cast<const noFighting&>(figure);
            const SoldierLighting lighting{militaryPlan::getParams(), mapTable::getParams()};
            const PointF foot(static_cast<float>(pos.x), static_cast<float>(pos.y));
            // (a fight never walks: it stands on the node drawn)
            const Visibility visibility = pt.isValid() ? viewer.getVisibility(pt) : Visibility::Invisible;
            std::vector<FightLight::Fighter> fighters;
            for(unsigned player = 0; player < world.getNumPlayers(); player++)
            {
                if(fight.isSoldierOfPlayer(static_cast<unsigned char>(player)))
                    fighters.push_back(FightLight::Fighter{
                      world.getPlayer(player).color,
                      getSoldierLight(world, lighting, viewer.getPlayerId(), player, visibility, foot)});
            }
            if(!helpers::containsIf(fighters, [](const FightLight::Fighter& f) { return f.light.has_value(); }))
                return;
            fight_.emplace(pos, std::move(fighters));
            return;
        }
        default: return;
    }
    const auto& soldier = static_cast<const noFigure&>(figure);
    const DrawPoint drawn = getDrawnPos(soldier, pos, isSoldierStanding(soldier));
    const SoldierLighting lighting{militaryPlan::getParams(), mapTable::getParams()};
    const std::optional<SoldierLight> light = getSoldierLight(
      world, lighting, viewer.getPlayerId(), soldier.getPlayer(), viewer.getVisibility(soldier.getPos()),
      PointF(static_cast<float>(drawn.x), static_cast<float>(drawn.y)));
    isLit_ = light.has_value();
    if(!isLit_)
        return;
    mapLook::setHighlight(true, 0.f, light->highlight);
    overlay::add(light->spot);
}

SoldierScope::~SoldierScope()
{
    if(fight_)
    {
        for(const Spot& spot : fight_->getSpots())
            overlay::add(spot);
        mapLook::setHighlight(false);
        return;
    }
    if(isLit_)
        mapLook::setHighlight(false);
}

bool hidesObject(const frame::FrameContext& context, const captureMask::Layer layer)
{
    return (layer == captureMask::Layer::Tree || layer == captureMask::Layer::Nature) && showsPlanLook()
           && mapLook::isGlowing(context);
}

bool hidesObject(const frame::FrameContext& context, const captureMask::Layer layer, const GO_Type got)
{
    if(got == GO_Type::Sign)
        return (showsGoodsPlan() || showsMilitaryPlan()) && mapLook::isGlowing(context);
    return hidesObject(context, layer);
}

void observeObject(const frame::FrameContext& context, goods::Threads& threads, const GameWorldBase& world,
                   const noBase& object, const DrawPoint& pos)
{
    // (called for every object drawn: the cheap tests first)
    if(showsGoodsPlan() && context.world.viewer)
    {
        observeChain(context, threads, world, object, pos);
        return;
    }
    if(showsMilitaryPlan() && context.world.viewer)
    {
        observeMilitary(context, world, object, pos);
        return;
    }
    // (the threads and the lights of the chain of the workshops view are placed from the own flags)
    if(object.getGOT() == GO_Type::Flag && showsEconomyPlan() && context.world.viewer)
    {
        const auto& flag = static_cast<const noFlag&>(object);
        if(isOwnLand(context.world.viewer->getPlayerId(), flag.getPlayer() + 1u))
            threads.addFlag(flag.getPos(), PointF(static_cast<float>(pos.x), static_cast<float>(pos.y)));
        return;
    }
    if(object.getGOT() != GO_Type::NobMilitary && !isUsualBuilding(object.getGOT()))
        return;
    const Renderer* renderer = getRenderer(current());
    if(!renderer || !context.world.viewer)
        return;
    BuildingFacts facts;
    unsigned char owner;
    switch(object.getGOT())
    {
        case GO_Type::NobMilitary:
        {
            const auto& building = static_cast<const nobMilitary&>(object);
            owner = building.getPlayer();
            facts = getMilitaryFacts(building);
            break;
        }
        case GO_Type::NobUsual:
        case GO_Type::NobShipyard:
        case GO_Type::NobTemple:
        {
            const auto& building = static_cast<const nobUsual&>(object);
            owner = building.getPlayer();
            // (catapults mostly stand about: they only confuse in the view of the workshops)
            if(building.getBuildingType() == BuildingType::Catapult)
                return;
            if(showsEconomyPlan() && !hasProductivitySpot(building.getBuildingType()))
                return;
            facts.kind = BuildingFacts::Kind::Production;
            facts.productivity = std::min<unsigned>(building.getProductivity(), 100u);
            break;
        }
        default: return;
    }
    // Only what the viewer owns: the strength and the productivity of others are no business of the viewer
    if(!isOwnLand(context.world.viewer->getPlayerId(), owner + 1u))
        return;
    if(isUsualBuilding(object.getGOT()) && showsEconomyPlan())
    {
        const auto& building = static_cast<const nobUsual&>(object);
        if(isHighlightedWorkshop(building.getBuildingType()))
            workshopCauses::add(world, context.world.viewer->getPlayerId(), building,
                                PointF(static_cast<float>(pos.x),
                                       static_cast<float>(pos.y) - militaryPlan::getTopHeight(building.getSize())));
        if(const std::optional<Spot> reach =
             reachHover::observe(building, static_cast<float>(pos.x), static_cast<float>(pos.y)))
            overlay::add(*reach);
    }
    facts.x = static_cast<float>(pos.x);
    facts.y = static_cast<float>(pos.y);
    facts.color = world.getPlayer(owner).color;
    for(const Spot& spot : renderer->getSpots(facts))
        overlay::add(spot);
}

void observeSurroundings(const frame::FrameContext& context, goods::Threads& threads, const GameWorldBase& world,
                         const TerrainRenderer& terrainRenderer, const DrawPoint& offset, const Position& firstPt,
                         const Position& lastPt)
{
    const float reachPx = getGlowReachPx();
    if(reachPx <= 0.f || !context.world.viewer || !mapLook::isGlowing(context))
        return;
    const int columns = static_cast<int>(std::ceil(reachPx / static_cast<float>(TR_W))) + 1;
    const int rows = static_cast<int>(std::ceil(reachPx / static_cast<float>(TR_H))) + 1;
    for(int y = firstPt.y - rows; y <= lastPt.y + rows; y++)
    {
        const bool isInnerRow = y >= firstPt.y && y <= lastPt.y;
        for(int x = firstPt.x - columns; x <= lastPt.x + columns; x++)
        {
            // (the nodes the world view draws add theirs themselves)
            if(isInnerRow && x >= firstPt.x && x <= lastPt.x)
            {
                x = lastPt.x;
                continue;
            }
            Position nodeOffset;
            const MapPoint pt = terrainRenderer.convertCoords(Position(x, y), &nodeOffset);
            const noBase* object = world.getNO(pt);
            if(!isBuilding(object->getGOT()))
                continue;
            observeObject(context, threads, world, *object, world.getNodePos(pt) - offset + nodeOffset);
        }
    }
}

} // namespace graphicsMod::farView
