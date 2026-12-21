// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "graphicsMod/course/GameCourse.h"
#include "graphicsMod/ui/UiTokens.h"
#include <cstdint>
#include <vector>

/// The land of the players on the map of a course as it is drawn: its colours, its borders and the buildings on it
namespace graphicsMod::gameCourse {

/// A piece of the line between two territories, in nodes from the top left corner of the map: every second row stands
/// half a node to the right, the centre of the first node is at (0.5, 0.5)
struct BorderPiece
{
    PointF from, to;
    /// The owners at its sides, the lower one first (0 nobody)
    uint8_t ownerA, ownerB;
    /// Number of its place on the map: pieces of the same place run along the same line
    uint32_t place;
};
/// The borders through the middle between the nodes, not across the edges of the map; by their places, ascending
std::vector<BorderPiece> getBorderPieces(const std::vector<uint8_t>& land, const MapExtent& mapSize);
/// The centre of a node in the same units
PointF getNodeCentre(uint32_t node, const MapExtent& mapSize);

/// A building on the map
struct BuildingMark
{
    uint32_t node;
    uint8_t owner;
};

/// Fades the land, its borders and its buildings over from one owner to the next while the course runs
class LandFade
{
public:
    template<class T>
    struct Fading
    {
        T piece;
        /// How much of it is seen (0..1)
        float strength;
        /// It is not on the map anymore and fades out
        bool isGone;
    };
    using Border = Fading<BorderPiece>;
    using Building = Fading<BuildingMark>;

    /// ground: the colour of each node without an owner. Empty for the land alone, a layer to draw over a picture of
    /// the ground: its colours are multiplied with their alpha, which is 0 without an owner
    LandFade(const MapExtent& mapSize, const std::vector<uiTokens::Rgba>& ground,
             std::vector<uiTokens::Rgba> playerColors);

    /// Goes on to the time of playback. step is the part (0..1) of a fade that passed since the last call; 1 shows the
    /// land as it is at that time, and so does a step back in time. Land just taken is brighter for flashLength.
    /// False if everything looks as before.
    bool update(const Playback& playback, unsigned flashLength, float step);

    const std::vector<uiTokens::Rgba>& getNodeColors() const { return shown_; }
    const std::vector<Border>& getBorders() const { return borders_; }
    const std::vector<Building>& getBuildings() const { return buildings_; }
    /// Something is still on its way to the state of the last update
    bool isFading() const { return isFading_; }

private:
    void updateNodes(const Playback& playback, unsigned flashLength, float step);

    const MapExtent mapSize_;
    /// The ground stands back behind the colours of the players
    std::vector<uiTokens::Rgba> ground_;
    const std::vector<uiTokens::Rgba> playerColors_;
    /// The land and the time of the last update
    std::vector<uint8_t> land_, buildingOwners_;
    unsigned gf_ = 0;
    /// The colour of each node, the one it had when its owner changed, and how far it is from that one to its own
    std::vector<uiTokens::Rgba> shown_, from_;
    std::vector<float> progress_;
    std::vector<Border> borders_;
    std::vector<Building> buildings_;
    bool isFading_ = false;
};

} // namespace graphicsMod::gameCourse
