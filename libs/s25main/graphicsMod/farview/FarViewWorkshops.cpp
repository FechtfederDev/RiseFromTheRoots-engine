// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewWorkshops.h"
#include "BuildingRegister.h"
#include "GamePlayer.h"
#include "RTTR_Assert.h"
#include "buildings/nobUsual.h"
#include "drivers/VideoDriverWrapper.h"
#include "figures/nofFarmhand.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/MathHelpers.h"
#include "graphicsMod/farview/FarViewEconomy.h"
#include "graphicsMod/farview/FarViewMode.h"
#include "graphicsMod/farview/FarViewOverlay.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/maplook/MapLook.h"
#include "helpers/containerUtils.h"
#include "world/GameWorldBase.h"
#include "world/GameWorldView.h"
#include "world/GameWorldViewer.h"
#include "nodeObjs/noAnimal.h"
#include "nodeObjs/noTree.h"
#include "gameTypes/GO_Type.h"
#include "gameData/BuildingConsts.h"
#include "gameData/GameConsts.h"
#include "gameData/JobConsts.h"
#include "gameData/MapConsts.h"
#include <algorithm>
#include <cmath>

namespace graphicsMod::farView::workshops {

namespace {
    /// Near the marks grow with the world: never less than one pixel of the world for one of the interface
    constexpr float MIN_WORLD_PX = 1.f;
    /// Below this share of the productivity the pulse runs no slower: a workshop working a tenth pulses ten times
    /// slower than one working fully, and so faintly that it seems to stand still
    constexpr double SLOWEST_TEMPO_SHARE = 0.1;
    /// A workshop not asked for this many seconds is forgotten (it is gone or out of the view): back in the view it
    /// starts again at the phase of its id
    constexpr double FORGET_AFTER_S = 2.0;
    /// A step of the time longer than this (the game loaded, the time running backwards) moves no pulse on
    constexpr double LONGEST_STEP_S = 1.0;
    /// The fraction of the golden ratio: the start phases of the ids spread evenly over the cycle
    constexpr double GOLDEN_FRACTION = 0.6180339887498949;

    /// The clocks of the view, kept from frame to frame
    struct Clocks
    {
        PulseClock pulses;
        Rest mouse;
    };

    Clocks& clocks()
    {
        static Clocks c;
        return c;
    }

    PulseClock& clock() { return clocks().pulses; }

    std::vector<WorkArea>& frameAreas()
    {
        static std::vector<WorkArea> areas;
        return areas;
    }

    /// Where the world view draws a node, of all the places of the node on the map that wraps round: the one nearest
    /// to the middle of the drawn nodes (as GameWorldView::Draw places it, its offset subtracted)
    DrawPoint getNearestPos(const GameWorldBase& world, const MapPoint pt, const DrawPoint& middle,
                            const DrawPoint& offset)
    {
        const DrawPoint mapSize(world.getWidth() * TR_W, world.getHeight() * TR_H);
        DrawPoint pos = DrawPoint(world.getNodePos(pt)) - offset;
        pos.x += static_cast<int>(std::lround(static_cast<double>(middle.x - pos.x) / mapSize.x)) * mapSize.x;
        pos.y += static_cast<int>(std::lround(static_cast<double>(middle.y - pos.y) / mapSize.y)) * mapSize.y;
        return pos;
    }
} // namespace

std::optional<Resource> getResource(const BuildingType type)
{
    switch(type)
    {
        case BuildingType::Woodcutter: return Resource::Trees;
        case BuildingType::Forester: return Resource::YoungTrees;
        case BuildingType::Quarry: return Resource::Granite;
        case BuildingType::Fishery: return Resource::Water;
        case BuildingType::Hunter: return Resource::Game;
        case BuildingType::Skinner: return Resource::Carcasses;
        case BuildingType::Farm: return Resource::Grain;
        case BuildingType::Vineyard: return Resource::Grapes;
        case BuildingType::Charburner: return Resource::Charcoal;
        default: return std::nullopt;
    }
}

unsigned getWorkRadius(const GlobalGameSettings& ggs, const BuildingType type)
{
    RTTR_Assert(getResource(type));
    // (the hunter and the skinner look for animals as far as that, nofHunter and nofSkinner)
    if(type == BuildingType::Hunter || type == BuildingType::Skinner)
        return ANIMAL_RADIUS;
    const auto job = BLD_WORK_DESC[type].job;
    RTTR_Assert(job);
    return nofFarmhand::getWorkRadius(ggs, *job);
}

bool isResourceOf(const Resource resource, const noBase& object)
{
    const GO_Type got = object.getGOT();
    switch(resource)
    {
        case Resource::Trees:
        {
            if(got != GO_Type::Tree)
                return false;
            const auto& tree = static_cast<const noTree&>(object);
            return tree.isFullyGrown() && tree.producesWood();
        }
        case Resource::YoungTrees: return got == GO_Type::Tree && !static_cast<const noTree&>(object).isFullyGrown();
        case Resource::Granite: return got == GO_Type::Granite;
        case Resource::Water: return false;
        case Resource::Game:
        {
            if(got != GO_Type::Animal)
                return false;
            const auto& animal = static_cast<const noAnimal&>(object);
            return animal.canHunted() || animal.isHunted();
        }
        case Resource::Carcasses:
        {
            if(got != GO_Type::Animal)
                return false;
            const auto& animal = static_cast<const noAnimal&>(object);
            return animal.canBeSkinned() || animal.isGettingSkinned();
        }
        case Resource::Grain: return got == GO_Type::Grainfield;
        case Resource::Grapes: return got == GO_Type::Grapefield;
        case Resource::Charcoal: return got == GO_Type::Charburnerpile;
    }
    return false;
}

bool isLitIn(const GameWorldBase& world, const unsigned viewerId, const std::vector<WorkArea>& areas, const MapPoint pt,
             const noBase& object)
{
    // (an animal stands where it walks, whatever node the world view draws it at)
    const MapPoint at = object.getGOT() == GO_Type::Animal ? static_cast<const noAnimal&>(object).getPos() : pt;
    if(!at.isValid())
        return false;
    // Only on the own land: what stands on the land of others is no business of the viewer
    if(!isOwnLand(viewerId, world.getNode(at).owner))
        return false;
    return std::any_of(areas.begin(), areas.end(), [&](const WorkArea& area) {
        return isResourceOf(area.resource, object) && world.calcDistance(at, area.pt) <= area.radius;
    });
}

float getWorldPxPerInterfacePx(const frame::FrameContext& context)
{
    RTTR_Assert(context.world.zoom > 0.f);
    return VIDEODRIVER.getGuiScale().scaleFactor() * std::max(1.f / context.world.zoom, MIN_WORLD_PX);
}

float getAreaShare()
{
    return static_cast<float>(reg::value(reg::Key::far_view_workshop_area_percent)) / 100.f;
}

PulseParams getPulseParams()
{
    return PulseParams{static_cast<float>(reg::value(reg::Key::far_view_workshop_pulse_percent)) / 100.f,
                       static_cast<float>(reg::value(reg::Key::far_view_workshop_pulse_period_s))};
}

double getPeriod(const PulseParams& params, const unsigned productivity)
{
    return static_cast<double>(params.periodS) / std::max(getProductivityShare(productivity), SLOWEST_TEMPO_SHARE);
}

float getLevel(const double phase, const unsigned productivity)
{
    return static_cast<float>(getProductivityShare(productivity) * (0.5 - 0.5 * std::cos(math::TWO_PI * phase)));
}

double PulseClock::getPhase(const unsigned objId, const double periodS, const double seconds)
{
    RTTR_Assert(periodS > 0.);
    const auto it = phases_.find(objId);
    if(it == phases_.end())
    {
        const double start = std::fmod(objId * GOLDEN_FRACTION, 1.);
        phases_.emplace(objId, Phase{start, seconds});
        return start;
    }
    Phase& phase = it->second;
    const double step = seconds - phase.seconds;
    if(step > 0. && step <= LONGEST_STEP_S)
        phase.cycles = std::fmod(phase.cycles + step / periodS, 1.);
    phase.seconds = seconds;
    return phase.cycles;
}

void PulseClock::forget(const double seconds)
{
    for(auto it = phases_.begin(); it != phases_.end();)
    {
        if(std::abs(seconds - it->second.seconds) > FORGET_AFTER_S)
            it = phases_.erase(it);
        else
            ++it;
    }
}

double Rest::update(const unsigned objId, const double seconds)
{
    if(objId != objId_)
    {
        objId_ = objId;
        since_ = seconds;
    }
    // (the time of the overlay may start anew with a game: no rest from before it)
    if(objId_ == 0 || seconds < since_)
    {
        since_ = seconds;
        return 0.;
    }
    return seconds - since_;
}

Rest& getMouseRest()
{
    return clocks().mouse;
}

void beginFrame(const frame::FrameContext& context, const GameWorldView& view, const HoveredType getHovered)
{
    clock().forget(overlay::getSeconds());
    // (the mask pass draws the objects again: it keeps the areas of the image)
    if(context.isMaskPass())
        return;
    std::vector<WorkArea>& areas = frameAreas();
    areas.clear();
    const float share = getAreaShare();
    if(share <= 0.f || !showsEconomyPlan() || !context.world.viewer || !mapLook::isGlowing(context))
        return;
    const GameWorldViewer& viewer = *context.world.viewer;
    const GameWorldBase& world = viewer.getWorld();
    const GamePlayer& player = viewer.getPlayer();
    std::vector<BuildingType> types = getChosenWorkshops();
    if(const auto hovered = getHovered(player); hovered && !helpers::contains(types, *hovered))
        types.push_back(*hovered);
    // The drawn nodes: their middle and half their extent where the world view draws them
    const Position first = view.getFirstPt();
    const Position last = view.getLastPt();
    const DrawPoint middle = DrawPoint((first.x + last.x) * TR_W / 2, (first.y + last.y) * TR_H / 2) - view.getOffset();
    const DrawPoint half((last.x - first.x + 2) * TR_W / 2, (last.y - first.y + 2) * TR_H / 2);
    for(const BuildingType type : types)
    {
        const auto resource = getResource(type);
        if(!resource)
            continue;
        const unsigned radius = getWorkRadius(world.getGGS(), type);
        const float reach = static_cast<float>(radius) + AREA_EDGE_BEYOND_NODES;
        for(const nobUsual* building : player.getBuildingRegister().getBuildings(type))
        {
            const DrawPoint pos = getNearestPos(world, building->getPos(), middle, view.getOffset());
            // (an area wholly beyond the drawn nodes lights nothing there and takes no place in the overlay)
            if(std::abs(pos.x - middle.x) > half.x + (reach * TR_W)
               || std::abs(pos.y - middle.y) > half.y + (reach * TR_H))
                continue;
            areas.push_back(WorkArea{building->getPos(), radius, *resource});
            overlay::add(Spot{static_cast<float>(pos.x), static_cast<float>(pos.y), reach, share, AREA_COLOR,
                              *resource == Resource::Water ? SpotKind::WaterBand : SpotKind::Band});
        }
    }
}

const std::vector<WorkArea>& getAreas()
{
    return frameAreas();
}

bool isLit(const frame::FrameContext& context, const MapPoint pt, const noBase& object)
{
    // (called for every object drawn: the cheap tests first)
    const std::vector<WorkArea>& areas = getAreas();
    if(areas.empty() || !context.world.viewer)
        return false;
    return isLitIn(context.world.viewer->getWorld(), context.world.viewer->getPlayerId(), areas, pt, object);
}

float getPulseLevel(const nobUsual& building)
{
    const PulseParams params = getPulseParams();
    if(params.share <= 0.f)
        return 0.f;
    const unsigned productivity = building.getProductivity();
    const double phase = clock().getPhase(building.getObjId(), getPeriod(params, productivity), overlay::getSeconds());
    return getLevel(phase, productivity);
}

} // namespace graphicsMod::farView::workshops
