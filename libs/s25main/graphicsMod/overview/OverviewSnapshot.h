// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/overview/OverviewPainter.h"
#include "gameTypes/MapCoordinates.h"
#include <cstdint>
#include <vector>

class GameWorldBase;
class GameWorldViewer;

namespace graphicsMod::overview {

/// What stands on a node the player has seen, as bits
namespace mark {
    constexpr uint8_t ROAD_EAST = 1;
    constexpr uint8_t ROAD_SOUTH_EAST = 2;
    constexpr uint8_t ROAD_SOUTH_WEST = 4;
    constexpr uint8_t BUILDING = 8;
} // namespace mark

/// The map as one player knows it: a node never seen is always an empty Node without marks, so nothing about it can
/// get into a picture. In the fog it holds what the player saw last.
class Snapshot
{
public:
    explicit Snapshot(const MapExtent& size);

    /// Reads numRows rows on from where the last call ended, from the top again after the last one. Returns true if
    /// it ended with the last row
    bool readRows(const GameWorldViewer& viewer, unsigned numRows);
    void readAll(const GameWorldViewer& viewer);

    const std::vector<Node>& getNodes() const { return nodes_; }
    const std::vector<uint8_t>& getMarks() const { return marks_; }

private:
    const MapExtent size_;
    std::vector<Node> nodes_;
    std::vector<uint8_t> marks_;
    unsigned nextRow_ = 0;
};

/// The whole map without fog, as everybody sees it once a game is over. The owners are those of the world now, set
/// others to show the land at another time
std::vector<Node> getUncoveredNodes(const GameWorldBase& world);

/// The owner of each node for gameCourse::getBorderPieces, UNSEEN_OWNER where the player has not been
constexpr uint8_t UNSEEN_OWNER = 0xFF;
std::vector<uint8_t> getKnownLand(const std::vector<Node>& nodes);

} // namespace graphicsMod::overview
