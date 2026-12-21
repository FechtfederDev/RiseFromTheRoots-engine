// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/MapCoordinates.h"
#include "gameTypes/Nation.h"
#include <iosfwd>
#include <limits>
#include <optional>
#include <vector>

/// The course of a game as the settlement of one player grew: buildings, flags and roads with the game frames they
/// appeared and vanished, the border and the carriers sampled at intervals. Written from a replay by the capture mode
/// (data/RTTR/chronicles/README.md), drawn on the title page of the main menu.
namespace graphicsMod::chronicle {

/// Game frame of something that never happens
constexpr unsigned NEVER = std::numeric_limits<unsigned>::max();

struct Building
{
    MapPoint pos;
    BuildingType type;
    /// Placed as a building site (0 for buildings there from the start), finished, gone
    unsigned siteGf = 0, doneGf = NEVER, goneGf = NEVER;
};
struct Flag
{
    MapPoint pos;
    unsigned placedGf = 0, goneGf = NEVER;
};
struct Road
{
    /// From one flag to the other end
    std::vector<MapPoint> points;
    unsigned builtGf = 0, goneGf = NEVER;
};
/// Points sampled at a game frame (border, carriers)
struct Sample
{
    unsigned gf = 0;
    std::vector<MapPoint> points;
};

struct Chronicle
{
    MapExtent mapSize;
    Nation nation = Nation::Romans;
    /// Colour of the player, 0xRRGGBB
    unsigned color = 0;
    MapPoint hq;
    /// Last game frame
    unsigned endGf = 0;
    std::vector<Building> buildings;
    std::vector<Flag> flags;
    std::vector<Road> roads;
    /// Ordered by game frame
    std::vector<Sample> borders, carriers;
};

/// The chronicle in the text format, nothing if it is not one or broken. Records of other kinds are skipped.
std::optional<Chronicle> parse(std::istream& in);

/// The sample in effect at the game frame (the last one up to it), nullptr before the first
const Sample* findSample(const std::vector<Sample>& samples, unsigned gf);

/// Position of a node in pixels of the world, as the game draws it without heights (odd rows half a triangle right)
PointF getWorldPos(MapPoint pt);

/// The carriers at a game frame in pixels of the world: each one of the sample before moves towards the nearest one
/// of the sample after (not further than a few nodes, else it stays)
std::vector<PointF> getCarriers(const Chronicle& chronicle, float gf);

} // namespace graphicsMod::chronicle
