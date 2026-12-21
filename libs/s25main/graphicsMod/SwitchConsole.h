// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "ConsoleMessage.h"
#include <boost/filesystem/path.hpp>
#include <string>
#include <vector>

struct GraphicsModSettings;

/// Console of the graphics mod (iwGraphicsModConsole): sets switches of the register by their key, also those without
/// an item of a menu (prototypes), from a line like "lava_look=2 water_color 1" that can be pasted, gives them back
/// their factory setting ("reset") and tells what there is ("help", graphicsMod::consoleHelp). A value acts as a
/// change in the menu does: at once in the running game and in the settings. Only the switches of [graphics_mod]:
/// nothing here touches game state, savegames, replays or network.
namespace graphicsMod::switchConsole {

struct Outcome
{
    std::vector<Message> messages;
    /// A saved value changed, so the settings file should be written
    bool settingsChanged = false;
    /// The graphics are restored if the next line confirms it (Session)
    bool asksToRestore = false;
    /// A list to read from its start
    bool isHelp = false;
};

/// The words of a line: separated by blanks, ';' or ',', blanks around '=' are ignored ("a = 1; b=2" gives "a=1",
/// "b=2")
std::vector<std::string> splitWords(const std::string& line);

/// Runs a line: "help" and "reset" with their words, else "key=value" and "key value" set the switch (a value out of
/// its range changes nothing) and a key alone tells its value, one message per key in their order.
Outcome run(const std::string& line, GraphicsModSettings& settings);

/// The lines entered in an open console: "reset graphics" asks first, the next line confirms or cancels
class Session
{
public:
    Outcome enter(const std::string& line, GraphicsModSettings& settings);
    bool isAsking() const { return isAsking_; }

private:
    bool isAsking_ = false;
};

/// Keys of the register for a part of a key: those starting with it, then those containing it, each in the order of
/// the register. All keys for an empty part.
std::vector<std::string> findKeys(const std::string& part);
/// The keys meant by an unknown one, the most similar first: those containing it, else those differing in a few
/// letters. At most three.
std::vector<std::string> findSimilarKeys(const std::string& unknown);

struct Completion
{
    /// The line with its last word replaced by the match and '=' (no '=' after a command), unchanged without a match
    std::string line;
    std::vector<std::string> matches;
};
/// Completes the last word of the line (the key being typed) with the match number n (counted round the matches),
/// so repeated completion steps through them. A last word with '=' is not completed.
Completion complete(const std::string& line, unsigned n);

/// Key, value in the running game, range, factory setting and label of a switch, empty if the key is unknown
std::string describe(const std::string& key);
/// Hint for the line being typed: the description of the key of its last word, else the keys matching it
std::string hint(const std::string& line);

/// Lines entered before, the newest last, to call them up again (keys up and down)
class History
{
public:
    explicit History(unsigned maxSize = 30);
    /// Adds an entered line (not empty, not equal to the newest) and starts at the end again
    void add(const std::string& line);
    /// Next older line; current: the line being typed, given back after the newest one
    std::string older(const std::string& current);
    /// Next newer line, after the newest the line that was being typed
    /// Next newer line, after the newest the line that was being typed. On a fresh line (nothing newer) it gives the
    /// newest line, so down repeats the last command when nothing was recalled yet.
    std::string newer(const std::string& current);
    /// Replaces the lines by those of the file (one per line, the newest last); false if it cannot be read
    bool load(const boost::filesystem::path& file);
    /// Writes the lines to the file; false if it cannot be written
    bool save(const boost::filesystem::path& file) const;
    const std::vector<std::string>& getLines() const { return lines_; }

private:
    unsigned maxSize_;
    std::vector<std::string> lines_;
    /// Index of the line shown, lines_.size() for the line being typed
    unsigned pos_ = 0;
    std::string draft_;
};

} // namespace graphicsMod::switchConsole
