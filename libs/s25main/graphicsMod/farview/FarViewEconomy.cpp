// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/farview/FarViewEconomy.h"
#include "RTTR_Assert.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/farview/FarViewMilitary.h"
#include "graphicsMod/ui/UiTokens.h"
#include "helpers/containerUtils.h"
#include "ingameWindows/iwBuildingProductivities.h"
#include "gameTypes/GO_Type.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace graphicsMod::farView {

namespace {
    /// Colours (0xRRGGBB) of a look at the productivity 0, a half and the full one
    using Ramp = std::array<unsigned, 3>;
    /// Oxidised copper (cuprite, red brown), bare copper, verdigris
    constexpr Ramp PATINA_RAMP = {0xA8402A, 0xC8642E, 0x4E9E86};
    /// Red embers, the glow of copper, bright copper near gold (saturated: the light added onto the slate blue of the
    /// plan loses colour)
    constexpr Ramp COPPER_GLOW_RAMP = {0xB02A18, 0xD8621E, 0xF29A3C};
    /// Below this share of the productivity the copper glow turns red, above it it only grows brighter
    constexpr float COPPER_GLOW_RED_BELOW = 1.f / 3.f;
    /// The gauge of the plate: red, orange, the green of young corn and verdigris at the productivity 0, a third, two
    /// thirds and the full one (clear of the pale bronze of the engraving at every share)
    constexpr std::array<unsigned, 4> PLINTH_RAMP = {0xD23C28, 0xE8962C, 0xA8CC48, 0x3CC08C};
    /// Strength of the copper glow of a building standing still and of one working fully, as shares of the opacity
    constexpr float COPPER_GLOW_LEAST = 0.6f;

    /// The colour a share of the way between two colours of a ramp (0xRRGGBB), opaque
    unsigned mix(const unsigned from, const unsigned to, const float share)
    {
        constexpr unsigned OPAQUE_ALPHA = 0xFF000000;
        return uiTokens::toArgb(
          uiTokens::mix(uiTokens::fromArgb(from | OPAQUE_ALPHA), uiTokens::fromArgb(to | OPAQUE_ALPHA), share));
    }

} // namespace

double getProductivityShare(const unsigned productivity)
{
    constexpr unsigned MAX_PER_CENT = 100;
    return static_cast<double>(std::min(productivity, MAX_PER_CENT)) / static_cast<double>(MAX_PER_CENT);
}

EconomyLook getEconomyLook()
{
    const auto value = static_cast<unsigned>(reg::value(reg::Key::far_view_workshop_look));
    return value < NUM_ECONOMY_LOOKS ? static_cast<EconomyLook>(value) : EconomyLook::Traffic;
}

PlinthParams getPlinthParams()
{
    return {static_cast<float>(reg::value(reg::Key::far_view_workshop_plinth_px)),
            reg::value(reg::Key::far_view_workshop_plinth_ornament) == 1 ? PlinthOrnament::Ears :
                                                                           PlinthOrnament::Gears};
}

unsigned getProductivityColor(const unsigned productivity, const EconomyLook look)
{
    const auto share = static_cast<float>(getProductivityShare(productivity));
    switch(look)
    {
        case EconomyLook::Traffic: return mix(PRODUCTIVITY_BAD_COLOR, PRODUCTIVITY_GOOD_COLOR, share);
        case EconomyLook::Plinth:
        {
            const float step = share * static_cast<float>(PLINTH_RAMP.size() - 1u);
            const auto from = std::min(static_cast<size_t>(step), PLINTH_RAMP.size() - 2u);
            return mix(PLINTH_RAMP[from], PLINTH_RAMP[from + 1u], step - static_cast<float>(from));
        }
        case EconomyLook::Patina:
            return share < 0.5f ? mix(PATINA_RAMP[0], PATINA_RAMP[1], share * 2.f) :
                                  mix(PATINA_RAMP[1], PATINA_RAMP[2], (share - 0.5f) * 2.f);
        case EconomyLook::CopperGlow:
            return share < COPPER_GLOW_RED_BELOW ?
                     mix(COPPER_GLOW_RAMP[0], COPPER_GLOW_RAMP[1], share / COPPER_GLOW_RED_BELOW) :
                     mix(COPPER_GLOW_RAMP[1], COPPER_GLOW_RAMP[2],
                         (share - COPPER_GLOW_RED_BELOW) / (1.f - COPPER_GLOW_RED_BELOW));
    }
    RTTR_Assert(false);
    return PRODUCTIVITY_GOOD_COLOR;
}

bool isWorkshop(const BuildingType type)
{
    const auto& types = iwBuildingProductivities::allIcons;
    return std::find(types.begin(), types.end(), type) != types.end();
}

bool isUsualBuilding(const GO_Type got)
{
    switch(got)
    {
        case GO_Type::NobUsual:
        case GO_Type::NobShipyard:
        case GO_Type::NobTemple: return true;
        default: return false;
    }
}

namespace {
    std::vector<BuildingType>& chosenWorkshops()
    {
        static std::vector<BuildingType> chosen;
        return chosen;
    }
} // namespace

const std::vector<BuildingType>& getChosenWorkshops()
{
    return chosenWorkshops();
}

bool hasChosenWorkshops()
{
    return !chosenWorkshops().empty();
}

bool isChosenWorkshop(const BuildingType type)
{
    return helpers::contains(chosenWorkshops(), type);
}

void chooseWorkshop(const BuildingType type)
{
    RTTR_Assert(isWorkshop(type));
    std::vector<BuildingType>& chosen = chosenWorkshops();
    const auto it = std::find(chosen.begin(), chosen.end(), type);
    if(it == chosen.end())
        chosen.push_back(type);
    else
        chosen.erase(it);
}

void clearChosenWorkshops()
{
    chosenWorkshops().clear();
}

namespace {
    bool isAllProductivityShown_ = true;
} // namespace

bool showsAllProductivity()
{
    return isAllProductivityShown_;
}

void setAllProductivity(const bool isShown)
{
    isAllProductivityShown_ = isShown;
}

bool isHighlightedWorkshop(const BuildingType type)
{
    return isWorkshop(type) && (!hasChosenWorkshops() || isChosenWorkshop(type));
}

bool hasProductivitySpot(const BuildingType type)
{
    return !hasChosenWorkshops() || isChosenWorkshop(type);
}

std::vector<Spot> EconomyRenderer::getSpots(const BuildingFacts& building) const
{
    if(building.kind != BuildingFacts::Kind::Production)
        return {};
    const unsigned color = getProductivityColor(building.productivity, look_);
    switch(look_)
    {
        case EconomyLook::Traffic:
        case EconomyLook::Patina:
            return {Spot{building.x, building.y - BUILDING_CENTRE_UP, spotRadiusNodes_ * NODE_WIDTH, opacity_, color}};
        case EconomyLook::CopperGlow:
        {
            const auto share = static_cast<float>(getProductivityShare(building.productivity));
            const float strength = opacity_ * (COPPER_GLOW_LEAST + (1.f - COPPER_GLOW_LEAST) * share);
            return {Spot{building.x, building.y - BUILDING_CENTRE_UP, spotRadiusNodes_ * NODE_WIDTH, strength, color}};
        }
        case EconomyLook::Plinth:
        {
            // (the productivity as the fraction of the radius, as the circle of the map table carries its phase)
            const auto share = static_cast<float>(getProductivityShare(building.productivity));
            return {Spot{building.x, building.y, packRadiusAndPhase(plinth_.radiusPx, share), opacity_, color,
                         plinth_.ornament == PlinthOrnament::Ears ? SpotKind::PlinthEars : SpotKind::PlinthGears}};
        }
    }
    RTTR_Assert(false);
    return {};
}

} // namespace graphicsMod::farView
