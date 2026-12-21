// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/postcards/PostCardStack.h"
#include "postSystem/PostCategory.h"
#include "gameTypes/PactTypes.h"
#include <optional>
#include <string>
#include <vector>

/// The messages of the running game for the window of the messages: more of them than the post office of the game
/// holds, messages alike in one row. Only kept while the game runs, as those of the post office. Display only.
namespace graphicsMod::postCards {

/// What the answer to a question of another player needs
struct Question
{
    /// A new treaty is offered, else the other player wants to end one
    bool isOffer = true;
    PactType pact = PactType::TreatyOfAlliance;
    unsigned pactId = 0;
    unsigned playerId = 0;
};

struct Entry
{
    /// Names the message while it is kept
    unsigned id = 0;
    Message message;
    unsigned gf = 0;
    bool isRead = false;
    std::optional<Question> question;
};

/// The entry was made of this message of the post office
bool isOf(const Entry& entry, const PostMsg& msg);

/// Messages alike as one row, the latest first; the pointers hold until the archive changes
struct Group
{
    std::vector<const Entry*> entries;

    const Entry& getLatest() const { return *entries.front(); }
    bool hasUnread() const;
};

/// A category, or all of them
using Filter = std::optional<PostCategory>;

class PostArchive
{
public:
    /// The oldest message that asks nothing goes for a new one when there are so many
    static constexpr unsigned MAX_ENTRIES = 300;

    /// Keeps the message, after those that came before it, and returns its id
    unsigned add(const PostMsg& msg, const GameWorldBase& world);
    unsigned add(Message message, unsigned gf, std::optional<Question> question = std::nullopt);
    /// The rows of the category, the one with the latest message first
    std::vector<Group> getGroups(const Filter& filter) const;
    const Entry* find(unsigned id) const;
    /// The message is kept
    bool hasMessage(const PostMsg& msg) const;
    unsigned getNumMessages(const Filter& filter) const;
    unsigned getNumUnread(const Filter& filter) const;

    /// The latest message of this text; at the place, if it is valid
    const Entry* findLatest(const std::string& text, MapPoint pos) const;

    void setRead(const std::vector<unsigned>& ids);
    void remove(const std::vector<unsigned>& ids);
    /// The messages of the category that go all at once: not the questions, which wait for an answer
    std::vector<unsigned> getRemovable(const Filter& filter) const;
    void clear() { entries_.clear(); }

private:
    /// The oldest first
    std::vector<Entry> entries_;
    unsigned nextId_ = 0;
};

/// Seconds of the time of the game from the one game frame to the other
unsigned getAgeS(unsigned gf, unsigned currentGF);
/// How long ago a message came, from the time of the game that passed since then, e.g. "3 min ago"
std::string getAgeText(unsigned ageS);

} // namespace graphicsMod::postCards
