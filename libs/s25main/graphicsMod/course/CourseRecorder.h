// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/course/GameCourse.h"
#include "notifications/Subscription.h"
#include <boost/filesystem/path.hpp>
#include <cstdint>
#include <vector>

class GameWorldBase;
struct NodeNote;
struct BuildingNote;

namespace graphicsMod::gameCourse {

/// Writes the course of a running game. Reads the game only: it listens to the notes the world sends to the interface
/// and the AI when a node gets another owner or a building comes or goes, so a game frame in which nothing of that
/// happens costs a few additions per player.
class Recorder
{
public:
    /// Begins a course with the state of the world
    explicit Recorder(const GameWorldBase& world);
    Recorder(const Recorder&) = delete;
    Recorder& operator=(const Recorder&) = delete;

    /// Counts what changed since the last call. Call it after each game frame; a frame without a call is made up for by
    /// the next one, only a soldier lost and another recruited in between cancel each other out.
    void onGameFrame();

    /// The course up to now
    const Course& getCourse();
    /// Goes on with an older course that ends with exactly the state of the world, as the one kept with the savegame
    /// the game was loaded from. False if it is of another game, another time or another state: the recorder keeps its
    /// own course then.
    bool resume(Course older);

private:
    /// Owner of the building at the node as of the last note
    uint8_t getKnownBuildingOwner(uint32_t node) const;
    void onNote(const NodeNote& note);
    void onNote(const BuildingNote& note);
    /// The changes collected belong to an earlier step than this moment: they become one
    void closeOldStep();
    /// The changes collected become a step
    void closeStep();
    unsigned getGF() const;
    unsigned countSoldiers(unsigned player) const;
    void countGoods(unsigned player);

    const GameWorldBase& world_;
    Course course_;
    /// What changed since the last step, in the order it happened
    Step open_;
    /// The state after the last step
    std::vector<uint8_t> land_, buildings_;
    std::vector<unsigned> numSoldiers_;
    /// Position in the statistics of goods up to which the goods of each player are counted
    std::vector<uint16_t> goodsIndex_;
    Subscription nodeSubscription_, buildingSubscription_;
};

} // namespace graphicsMod::gameCourse
