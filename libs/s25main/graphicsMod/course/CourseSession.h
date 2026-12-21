// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <boost/filesystem/path.hpp>
#include <vector>

class GameWorldBase;

/// The course of the running game and the window that shows it at its end (switch victory_review, a part of the
/// interface theme). The only interface the game screen and the capture mode use. Nothing is recorded, written or
/// shown while the switch or the theme is not chosen.
namespace graphicsMod::gameCourse {

/// The game screen shows this game from now on: its course is recorded. A game loaded from a savegame goes on with the
/// course kept beside that one (empty path: none); without it the course begins with the state loaded.
void startGame(const GameWorldBase& world, const boost::filesystem::path& savegamePath);
void leaveGame();

/// After each game frame
void onGameFrame();
/// The game was written to this savegame: its course is kept beside it
void onGameSaved(const boost::filesystem::path& savegamePath);

/// Writes the course up to now, reads one to go on with (the capture mode, for a savegame made without a course). False
/// if there is no course, the file cannot be written or read, or it does not fit to the game.
bool writeCourse(const boost::filesystem::path& filePath);
bool resumeCourse(const boost::filesystem::path& filePath);

/// Opens the window with the course and the statistics of the game won by these players. False (and nothing is opened)
/// while the interface theme is not shown or without a course: the caller opens the original window.
bool showVictory(const std::vector<unsigned>& winners);
/// The window of showVictory is open and not minimized
bool isReviewOpen();

} // namespace graphicsMod::gameCourse
