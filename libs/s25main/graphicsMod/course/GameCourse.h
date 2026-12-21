// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "gameTypes/MapCoordinates.h"
#include "gameTypes/StatisticTypes.h"
#include <boost/filesystem/path.hpp>
#include <array>
#include <cstdint>
#include <vector>

class Serializer;

/// The course of a game as plain data: who owned which node of the map when, and what each player built, produced and
/// recruited. Written beside the running game and kept in a file of its own next to a savegame, never inside of it.
namespace graphicsMod::gameCourse {

/// A node of the map by its index (row by row) that got another owner: 0 for nobody, else the index of the player + 1
struct NodeChange
{
    uint32_t node;
    uint8_t owner;

    bool operator==(const NodeChange& other) const { return node == other.node && owner == other.owner; }
};

/// What changed on the map at one time of the game
struct Step
{
    unsigned gf = 0;
    /// Nodes of the territories, ascending
    std::vector<NodeChange> land;
    /// Finished buildings: their node and owner, 0 for a building that is gone
    std::vector<NodeChange> buildings;
};

/// What the game itself does not count, or not exactly, since the first step
struct Counts
{
    unsigned built = 0;
    /// Military buildings taken from others
    unsigned captured = 0;
    unsigned recruited = 0;
    unsigned lostSoldiers = 0;
    /// Goods produced, by the categories of the statistics of goods (GamePlayer::Statistic::merchandiseData)
    std::array<unsigned, NUM_STAT_MERCHANDISE_TYPES> goods{};

    bool operator==(const Counts& other) const;
};

struct Course
{
    MapExtent mapSize = MapExtent(0, 0);
    /// By time. The first one holds everything that stood when the recording began.
    std::vector<Step> steps;
    /// The time up to which the course is known, at least that of the last step
    unsigned endGF = 0;
    /// One per player
    std::vector<Counts> counts;

    unsigned getNumNodes() const { return static_cast<unsigned>(mapSize.x) * mapSize.y; }
    unsigned getStartGF() const { return steps.empty() ? endGF : steps.front().gf; }
    /// Recorded from the first game frame on
    bool isComplete() const { return getStartGF() == 0; }
};

/// The state of the map at one time of a course. Moves forwards step by step, backwards from the start again.
class Playback
{
public:
    explicit Playback(const Course& course);

    /// The state at this time of the game
    void seek(unsigned gf);

    unsigned getGF() const { return gf_; }
    unsigned getStartGF() const { return course_.getStartGF(); }
    /// Owner of each node
    const std::vector<uint8_t>& getLand() const { return land_; }
    /// Owner of the building at each node, 0 without a building
    const std::vector<uint8_t>& getBuildings() const { return buildings_; }
    /// Time of the last change of owner of each node
    const std::vector<unsigned>& getChangeTimes() const { return changeTimes_; }
    /// Number of nodes of each player
    const std::vector<unsigned>& getLandSizes() const { return landSizes_; }
    const std::vector<unsigned>& getNumBuildings() const { return numBuildings_; }

private:
    void reset();
    void apply(const Step& step);

    const Course& course_;
    size_t nextStep_ = 0;
    unsigned gf_ = 0;
    std::vector<uint8_t> land_, buildings_;
    std::vector<unsigned> changeTimes_, landSizes_, numBuildings_;
};

/// The land of each player over the time of a course
struct LandCurve
{
    struct Point
    {
        unsigned gf;
        /// One per player
        std::vector<unsigned> sizes;
    };
    std::vector<Point> points;
};
/// At most maxPoints points, evenly spread from the start to the end of the course
LandCurve getLandCurve(const Course& course, unsigned maxPoints);

struct Peak
{
    unsigned size = 0;
    unsigned gf = 0;
};
/// The largest land of each player and the first time it had that size
std::vector<Peak> getLargestLands(const Course& course);

/// Throws std::range_error or std::runtime_error for data that is no course (deserialize)
void serialize(const Course& course, Serializer& ser);
Course deserialize(Serializer& ser);

/// The file of the course of a savegame: beside it, with an extension of its own
boost::filesystem::path getFilePath(const boost::filesystem::path& savegamePath);
/// False if the file cannot be written
bool saveFile(const Course& course, const boost::filesystem::path& filePath);
/// False if there is no such file or it is none of this version or damaged; course is unchanged then
bool loadFile(Course& course, const boost::filesystem::path& filePath);

} // namespace graphicsMod::gameCourse
