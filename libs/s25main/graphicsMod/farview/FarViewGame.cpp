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
#include "figures/nofBuildingWorker.h"
#include "figures/nofCarrier.h"
#include "figures/nofPassiveSoldier.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewBlueprint.h"
#include "graphicsMod/farview/FarViewChain.h"
#include "graphicsMod/farview/FarViewEconomy.h"
#include "graphicsMod/farview/FarViewGoods.h"
#include "graphicsMod/farview/FarViewMapTable.h"
#include "graphicsMod/farview/FarViewMilitary.h"
#include "graphicsMod/farview/FarViewMilitaryPlan.h"
#include "graphicsMod/farview/FarViewMilitaryZones.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewOverlay.h"
#include "graphicsMod/farview/FarViewReachPulse.h"
#include "graphicsMod/farview/FarViewRenderer.h"
#include "graphicsMod/farview/FarViewThreads.h"
#include "graphicsMod/farview/FarViewWorkshopCauses.h"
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
#include "gameData/ShieldConsts.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <utility>
#include <vector>

namespace graphicsMod::farView {

namespace {
    /// The renderer of the spots of a view, nullptr for none
    const Renderer* getRenderer(const View view)
    {
        // The renderers take their values from the register whenever a frame asks for them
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
                if(!showsEconomyPlan())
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

    /// A headquarters with its pulse, nothing of the soldiers in it
    BuildingFacts getHeadquartersFacts(const noBaseBuilding& building)
    {
        BuildingFacts facts;
        facts.kind = BuildingFacts::Kind::Headquarters;
        facts.pulsePhase = mapTable::getPulsePhase(building.getObjId(), militaryPlan::HEADQUARTERS_POWER);
        return facts;
    }

    /// Puts into the facts what everyone sees of a building whose foot is drawn at foot (world pixels)
    void addLooks(BuildingFacts& facts, const GameWorldBase& world, const noBaseBuilding& building, const PointF& foot)
    {
        facts.x = foot.x;
        facts.y = foot.y;
        facts.size = building.getSize();
        facts.nation = building.getNation();
        facts.color = world.getPlayer(building.getPlayer()).color;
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

    /// The role of a building in the chain of the economy view (a store by what it holds, if the chain has stores),
    /// and the pieces it holds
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
                const chain::Choice& choice = blueprint::getChoice();
                facts.stored = 0;
                for(const GoodType good : choice.hasStores ? choice.goods : std::vector<GoodType>{})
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

    /// Nodes the light of a role of the economy view reaches (with a little to spare)
    constexpr float GOODS_GLOW_REACH_NODES = 2.f;

    /// How far in pixels the glow of the view shown reaches from a building, 0 if the view has none
    float getGlowReachPx()
    {
        switch(current())
        {
            case View::Military: return showsMilitaryPlan() ? militaryPlan::CATAPULT_REACH_NODES * NODE_WIDTH : 0.f;
            case View::Economy: return showsEconomyPlan() ? GOODS_GLOW_REACH_NODES * NODE_WIDTH : 0.f;
            default: return 0.f;
        }
    }
} // namespace

namespace {
    /// A workshop of the viewer has the gauge of its productivity (with the causes of a low one over it): in the chain
    /// shown, or every workshop while nothing is chosen and the window shows the productivity of all
    bool hasGauge(const noBaseBuilding& building, const ChainRole role)
    {
        if(!isUsualBuilding(building.getGOT()) || !isWorkshop(building.getBuildingType()))
            return false;
        return role != ChainRole::None || (showsAllProductivity() && blueprint::getChoice().isEmpty());
    }

    /// The economy view as a plan: the own flags for the threads, the own buildings of the chain for the light of their
    /// roles and the gauges of the productivity over the workshops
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
        const Renderer* renderer = getRenderer(View::Economy);
        if(!renderer)
            return;
        BuildingFacts facts = getChainFacts(building);
        if(isUsualBuilding(object.getGOT()))
        {
            const auto& workshop = static_cast<const nobUsual&>(building);
            if(hasGauge(building, facts.role))
                workshopCauses::add(
                  world, viewerId, workshop,
                  workshopCauses::getRoof(building, PointF(static_cast<float>(pos.x), static_cast<float>(pos.y))));
        }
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
    /// The military view as a plan highlights the building for the viewer by the choice of its window
    bool isHighlightedInMilitaryPlan(const unsigned viewerId, const noBaseBuilding& building)
    {
        const bool isOnMapTable = building.getGOT() == GO_Type::NobHq && mapTable::getParams().isShown;
        return militaryPlan::isHighlighted(viewerId, building.getPlayer(), building.getBuildingType(),
                                           getSoldiers(building), militaryPlan::getChoice(), isOnMapTable);
    }

    /// The military view as a plan: the light and the band of the own military buildings and catapults, the troops for
    /// the symbols over them, on the map table the circle of the own headquarters (without symbols: a store holds too
    /// many soldiers for a row of them)
    void observeMilitary(const frame::FrameContext& context, const GameWorldBase& world, const noBase& object,
                         const DrawPoint& pos)
    {
        const bool isHeadquarters = object.getGOT() == GO_Type::NobHq;
        if(object.getGOT() != GO_Type::NobMilitary && !isHeadquarters && !isUsualBuilding(object.getGOT()))
            return;
        const auto& building = static_cast<const noBaseBuilding&>(object);
        const unsigned viewerId = context.world.viewer->getPlayerId();
        const PointF foot(static_cast<float>(pos.x), static_cast<float>(pos.y));
        // Of the buildings of others at most the mark of an enemy (the circle of a headquarters), never their light,
        // band or troops (an enemy seen without the mark is highlighted, HighlightScope)
        if(!isOwnLand(viewerId, building.getPlayer() + 1u))
        {
            const std::optional<Spot> mark =
              getEnemyMark(world, mapTable::getParams(), viewerId,
                           context.world.viewer->getVisibility(building.getPos()), building, foot);
            if(mark)
                overlay::add(*mark);
            return;
        }
        if(!isHighlightedInMilitaryPlan(viewerId, building))
            return;
        BuildingFacts facts;
        if(object.getGOT() == GO_Type::NobMilitary)
        {
            facts = getMilitaryFacts(static_cast<const nobMilitary&>(object));
            facts.pulsePhase = mapTable::getPulsePhase(object.getObjId(), getMilitaryStrength(facts.soldiersByRank));
            militaryPlan::addTroops(foot - PointF(0.f, militaryPlan::getTopHeight(building.getSize())),
                                    facts.soldiersByRank);
        } else if(isHeadquarters && mapTable::getParams().isShown)
            facts = getHeadquartersFacts(building);
        else if(building.getBuildingType() == BuildingType::Catapult)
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
        addLooks(facts, world, building, foot);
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

    /// A military building, catapult or headquarters of a player the viewer is not allied with
    bool isEnemyBuilding(const GameWorldBase& world, const unsigned viewerId, const noBaseBuilding& building)
    {
        const bool isMilitary = building.getGOT() == GO_Type::NobMilitary || building.getGOT() == GO_Type::NobHq
                                || building.getBuildingType() == BuildingType::Catapult;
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
    // (with a share or a glow of 0 no circle is drawn: the plain mark then)
    if(building.getGOT() == GO_Type::NobHq && mapTable::hasRuneCircle(params) && militaryPlan::getParams().glow > 0.f)
    {
        BuildingFacts facts = getHeadquartersFacts(building);
        addLooks(facts, world, building, foot);
        return militaryPlan::getHeadquartersCircle(params.hasNationOrnament, facts);
    }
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

bool isHighlightedBuilding(const unsigned viewerId, const noBase& object)
{
    // (called for every object drawn: the cheap tests first)
    if(showsMilitaryPlan())
    {
        if(!isBuilding(object.getGOT()))
            return false;
        const auto& building = static_cast<const noBaseBuilding&>(object);
        return isHighlightedInMilitaryPlan(viewerId, building);
    }
    if(showsEconomyPlan())
    {
        if(!isBuilding(object.getGOT()))
            return false;
        const auto& building = static_cast<const noBaseBuilding&>(object);
        if(!isOwnLand(viewerId, building.getPlayer() + 1u))
            return false;
        const ChainRole role = getChainFacts(building).role;
        return role != ChainRole::None || hasGauge(building, role);
    }
    return false;
}

const noBase& getShownObject(const GameWorldBase& world, const noBase& object, const MapPoint pt)
{
    // (called for every object drawn: the cheap tests first. The object belongs to the world, it is never a temporary)
    if(object.getType() != NodalObjectType::Figure || !pt.isValid())
        return object; // NOLINT(bugprone-return-const-ref-from-parameter)
    const noBase* const nodeObject = world.getNO(pt);
    if(!nodeObject || nodeObject->getType() != NodalObjectType::Building
       || !dynamic_cast<const nofBuildingWorker*>(&object))
        return object; // NOLINT(bugprone-return-const-ref-from-parameter)
    return *nodeObject;
}

HighlightScope::HighlightScope(const frame::FrameContext& context, const noBase& drawnObject, const MapPoint pt,
                               const workshops::ViewState& workshopView)
{
    // (called for every object drawn: the cheap tests first)
    if(!showsPlanLook() || !context.world.viewer || !mapLook::isGlowing(context))
        return;
    const noBase& object = getShownObject(context.world.viewer->getWorld(), drawnObject, pt);
    if(isHighlightedBuilding(context.world.viewer->getPlayerId(), object))
    {
        isHighlighted_ = true;
        mapLook::setHighlight(true);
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
        std::vector<GoodType> chosen = chain::getLitGoods();
        if(chosen != goodsOfStacks)
        {
            goodsOfStacks = std::move(chosen);
            stacks.clear();
            for(const GoodType good : helpers::EnumRange<GoodType>{})
            {
                if(!helpers::contains(goodsOfStacks, convertShields(good)))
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
    if(object.getGOT() != GO_Type::Flag || !showsEconomyPlan() || !context.world.viewer || !mapLook::isGlowing(context))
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
    if(figure.getGOT() != GO_Type::NofCarrier || !showsEconomyPlan() || !context.world.viewer
       || !mapLook::isGlowing(context))
        return;
    const auto& carrier = static_cast<const nofCarrier&>(figure);
    const Ware* ware = carrier.getCarriedWare();
    isLit_ = chain::isLit(context.world.viewer->getPlayerId(), carrier.getPlayer(),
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
        return (showsEconomyPlan() || showsMilitaryPlan()) && mapLook::isGlowing(context);
    return hidesObject(context, layer);
}

void observeObject(const frame::FrameContext& context, goods::Threads& threads, const GameWorldBase& world,
                   const noBase& object, const DrawPoint& pos)
{
    // (called for every object drawn: the cheap tests first)
    if(showsEconomyPlan() && context.world.viewer)
        observeChain(context, threads, world, object, pos);
    else if(showsMilitaryPlan() && context.world.viewer)
        observeMilitary(context, world, object, pos);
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
