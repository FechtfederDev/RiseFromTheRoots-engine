// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/course/GameCourse.h"
#include <optional>
#include <string>
#include <vector>

class GameWorldBase;

/// The statistics of a game at its end as the rows of a table with a column per player
namespace graphicsMod::gameCourse {

struct Row
{
    std::string name;
    /// One per player of the table; empty for a heading over the rows that follow
    std::vector<std::string> values;
    /// The players with the highest value, if it is above 0 (nobody in a row without numbers)
    std::vector<bool> isBest;
    /// Counted by the record of the course only, so not before it began
    bool isRecorded = false;

    bool isHeading() const { return values.empty(); }
};

/// A number with its digits in groups of three
std::string formatNumber(unsigned number);
/// The ids of the players who took part in the game
std::vector<unsigned> getPlayers(const GameWorldBase& world);
/// The time each player lost its last land, nullopt for one who has land or lost it before the course begins
std::vector<std::optional<unsigned>> getFallTimes(const Course& course);
/// The table for these players. The values at the end are those of the world now.
std::vector<Row> getRows(const GameWorldBase& world, const Course& course, const std::vector<unsigned>& players,
                         const std::vector<unsigned>& winners);

} // namespace graphicsMod::gameCourse
