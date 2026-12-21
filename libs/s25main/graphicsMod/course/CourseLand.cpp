// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/course/CourseLand.h"
#include "RTTR_Assert.h"
#include "graphicsMod/core/MathHelpers.h"
#include "helpers/containerUtils.h"
#include <algorithm>
#include <array>
#include <tuple>
#include <utility>

namespace graphicsMod::gameCourse {

namespace {
    using uiTokens::mix;
    using uiTokens::Rgba;

    /// The ground stands back behind the colours of the players
    constexpr float GROUND_BRIGHTNESS = 0.62f;
    /// Share of the colour of the player on its land, and how much more on land just taken
    constexpr float LAND_OPACITY = 0.46f;
    constexpr float FLASH_OPACITY = 0.44f;
    /// In a triangle between three nodes a border cuts off one of the corners or runs from one of the sides to the
    /// centre
    constexpr uint32_t PLACES_PER_TRIANGLE = 6;

    PointF halfway(const PointF& a, const PointF& b) { return (a + b) / 2.f; }

    /// Orders the pieces by place and owners; pieces that are the same are in no order
    bool isBefore(const BorderPiece& a, const BorderPiece& b)
    {
        return std::tie(a.place, a.ownerA, a.ownerB) < std::tie(b.place, b.ownerA, b.ownerB);
    }
    bool isBefore(const BuildingMark& a, const BuildingMark& b)
    {
        return std::tie(a.node, a.owner) < std::tie(b.node, b.owner);
    }

    std::vector<BuildingMark> getBuildingMarks(const std::vector<uint8_t>& owners)
    {
        std::vector<BuildingMark> marks;
        for(uint32_t node = 0; node < owners.size(); ++node)
        {
            if(owners[node])
                marks.push_back({node, owners[node]});
        }
        return marks;
    }

    /// Puts the present pieces into those shown, new ones unseen. Both are in the order of isBefore.
    template<class T>
    void merge(std::vector<LandFade::Fading<T>>& shown, const std::vector<T>& present)
    {
        std::vector<LandFade::Fading<T>> merged;
        auto old = shown.cbegin();
        for(const T& piece : present)
        {
            for(; old != shown.cend() && isBefore(old->piece, piece); ++old)
                merged.push_back({old->piece, old->strength, true});
            const bool isKept = old != shown.cend() && !isBefore(piece, old->piece);
            merged.push_back({piece, isKept ? old->strength : 0.f, false});
            if(isKept)
                ++old;
        }
        for(; old != shown.cend(); ++old)
            merged.push_back({old->piece, old->strength, true});
        shown = std::move(merged);
    }

    /// Returns whether any of them is still on its way
    template<class T>
    bool fade(std::vector<LandFade::Fading<T>>& shown, const float step)
    {
        for(LandFade::Fading<T>& piece : shown)
            piece.strength = std::clamp(piece.strength + (piece.isGone ? -step : step), 0.f, 1.f);
        const auto isOver = [](const auto& piece) { return piece.isGone && piece.strength <= 0.f; };
        shown.erase(std::remove_if(shown.begin(), shown.end(), isOver), shown.end());
        return helpers::containsIf(shown, [](const auto& piece) { return piece.strength < 1.f; });
    }
} // namespace

PointF getNodeCentre(const uint32_t node, const MapExtent& mapSize)
{
    const uint32_t y = node / mapSize.x;
    return PointF(static_cast<float>(node % mapSize.x) + (y % 2u ? 1.f : 0.5f), static_cast<float>(y) + 0.5f);
}

std::vector<BorderPiece> getBorderPieces(const std::vector<uint8_t>& land, const MapExtent& mapSize)
{
    RTTR_Assert(land.size() == static_cast<size_t>(mapSize.x) * mapSize.y);
    std::vector<BorderPiece> pieces;
    const auto add = [&pieces](const PointF& from, const PointF& to, const uint8_t a, const uint8_t b,
                               const uint32_t place) {
        pieces.push_back({from, to, std::min(a, b), std::max(a, b), place});
    };
    const auto addTriangle = [&](const std::array<uint32_t, 3>& nodes, const uint32_t triangle) {
        const uint32_t firstPlace = triangle * PLACES_PER_TRIANGLE;
        const std::array<uint8_t, 3> owners = {land[nodes[0]], land[nodes[1]], land[nodes[2]]};
        if(owners[0] == owners[1] && owners[1] == owners[2])
            return;
        const std::array<PointF, 3> points = {getNodeCentre(nodes[0], mapSize), getNodeCentre(nodes[1], mapSize),
                                              getNodeCentre(nodes[2], mapSize)};
        for(unsigned i = 0; i < 3; ++i)
        {
            const unsigned j = (i + 1) % 3, k = (i + 2) % 3;
            // The corner that differs from the other two is cut off
            if(owners[j] == owners[k])
            {
                add(halfway(points[i], points[j]), halfway(points[i], points[k]), owners[i], owners[j], firstPlace + i);
                return;
            }
        }
        const PointF centre = (points[0] + points[1] + points[2]) / 3.f;
        for(unsigned i = 0; i < 3; ++i)
        {
            const unsigned j = (i + 1) % 3;
            add(halfway(points[i], points[j]), centre, owners[i], owners[j], firstPlace + 3u + i);
        }
    };
    for(uint32_t y = 0; y + 1u < mapSize.y; ++y)
    {
        for(uint32_t x = 0; x < mapSize.x; ++x)
        {
            const uint32_t node = y * mapSize.x + x;
            // The right one of the two nodes below
            const uint32_t belowX = x + y % 2u;
            const uint32_t below = (y + 1u) * mapSize.x + belowX;
            if(belowX >= 1u && belowX < mapSize.x)
                addTriangle({node, below - 1u, below}, 2u * node);
            if(x + 1u < mapSize.x && belowX < mapSize.x)
                addTriangle({node, below, node + 1u}, 2u * node + 1u);
        }
    }
    return pieces;
}

LandFade::LandFade(const MapExtent& mapSize, const std::vector<Rgba>& ground, std::vector<Rgba> playerColors)
    : mapSize_(mapSize), playerColors_(std::move(playerColors))
{
    const size_t numNodes = static_cast<size_t>(mapSize.x) * mapSize.y;
    RTTR_Assert(ground.empty() || ground.size() == numNodes);
    // (mixing from nothing to a colour multiplies it with its alpha)
    ground_.reserve(numNodes);
    for(const Rgba color : ground)
        ground_.push_back(mix(Rgba(0, 0, 0, 0xff), color, GROUND_BRIGHTNESS));
    ground_.resize(numNodes, Rgba(0, 0, 0, 0));
    shown_ = ground_;
    from_ = ground_;
    progress_.resize(ground_.size(), 1.f);
}

bool LandFade::update(const Playback& playback, const unsigned flashLength, float step)
{
    RTTR_Assert(ground_.size() == playback.getLand().size());
    const bool isFirst = land_.empty();
    const bool isSameLand = land_ == playback.getLand();
    if(!isFirst && isSameLand && !isFading_ && gf_ == playback.getGF())
        return false;
    if(isFirst || playback.getGF() < gf_)
        step = 1.f;
    updateNodes(playback, flashLength, step);
    land_ = playback.getLand();
    gf_ = playback.getGF();
    if(!isSameLand)
        merge(borders_, getBorderPieces(land_, mapSize_));
    if(buildingOwners_ != playback.getBuildings())
    {
        buildingOwners_ = playback.getBuildings();
        merge(buildings_, getBuildingMarks(buildingOwners_));
    }
    const bool areBordersFading = fade(borders_, step);
    const bool areBuildingsFading = fade(buildings_, step);
    isFading_ = areBordersFading || areBuildingsFading
                || helpers::containsIf(progress_, [](const float progress) { return progress < 1.f; });
    return true;
}

void LandFade::updateNodes(const Playback& playback, const unsigned flashLength, const float step)
{
    for(uint32_t node = 0; node < ground_.size(); ++node)
    {
        const uint8_t owner = playback.getLand()[node];
        const unsigned changeTime = playback.getChangeTimes()[node];
        Rgba color = ground_[node];
        if(owner)
        {
            float opacity = LAND_OPACITY;
            const unsigned age = playback.getGF() - changeTime;
            // (land held since the beginning was not just taken)
            if(changeTime > playback.getStartGF() && age < flashLength)
                opacity += FLASH_OPACITY * (1.f - static_cast<float>(age) / static_cast<float>(flashLength));
            color = mix(color, playerColors_[owner - 1u], opacity);
        }
        // Also land that was lost and taken back since the last update: it is bright again
        if(!land_.empty() && changeTime > gf_)
        {
            from_[node] = shown_[node];
            progress_[node] = 0.f;
        }
        if(progress_[node] < 1.f)
        {
            progress_[node] = std::min(1.f, progress_[node] + step);
            color = mix(from_[node], color, math::smoothstep(0.f, 1.f, progress_[node]));
        }
        shown_[node] = color;
    }
}

} // namespace graphicsMod::gameCourse
