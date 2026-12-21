// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/postcards/PostArchive.h"
#include "helpers/containerUtils.h"
#include "helpers/format.hpp"
#include "helpers/reverse.h"
#include "mygettext/mygettext.h"
#include "postSystem/DiplomacyPostQuestion.h"
#include "postSystem/PostMsg.h"
#include "gameData/GameConsts.h"
#include <algorithm>
#include <chrono>
#include <utility>

namespace graphicsMod::postCards {

namespace {
    constexpr unsigned MINUTE_S = 60;
    constexpr unsigned HOUR_MIN = 60;

    bool isIn(const Entry& entry, const Filter& filter) { return !filter || entry.message.picture.category == *filter; }

    /// Both messages belong in one row: every question has its own
    bool isAlike(const Entry& a, const Entry& b)
    {
        return !a.question && !b.question && a.message.picture.category == b.message.picture.category
               && a.message.text == b.message.text;
    }
} // namespace

bool isOf(const Entry& entry, const PostMsg& msg)
{
    return entry.gf == msg.getSendFrame() && entry.message.pos == msg.getPos() && entry.message.text == msg.getText();
}

bool Group::hasUnread() const
{
    return helpers::containsIf(entries, [](const Entry* entry) { return !entry->isRead; });
}

unsigned PostArchive::add(const PostMsg& msg, const GameWorldBase& world)
{
    std::optional<Question> question;
    if(const auto* asked = dynamic_cast<const DiplomacyPostQuestion*>(&msg))
        question = Question{asked->isAccept(), asked->getPactType(), asked->getPactId(), asked->getPlayerId()};
    return add(read(msg, world), msg.getSendFrame(), question);
}

unsigned PostArchive::add(Message message, const unsigned gf, std::optional<Question> question)
{
    if(entries_.size() >= MAX_ENTRIES)
    {
        const auto oldest = helpers::findIf(entries_, [](const Entry& entry) { return !entry.question; });
        entries_.erase(oldest != entries_.end() ? oldest : entries_.begin());
    }
    Entry entry;
    entry.id = nextId_++;
    entry.message = std::move(message);
    entry.gf = gf;
    entry.question = question;
    const auto later =
      std::upper_bound(entries_.begin(), entries_.end(), gf, [](const unsigned g, const Entry& e) { return g < e.gf; });
    return entries_.insert(later, std::move(entry))->id;
}

std::vector<Group> PostArchive::getGroups(const Filter& filter) const
{
    std::vector<Group> groups;
    for(const Entry& entry : helpers::reverse(entries_))
    {
        if(!isIn(entry, filter))
            continue;
        const auto group =
          helpers::findIf(groups, [&entry](const Group& other) { return isAlike(other.getLatest(), entry); });
        if(group != groups.end())
            group->entries.push_back(&entry);
        else
            groups.push_back(Group{{&entry}});
    }
    return groups;
}

const Entry* PostArchive::find(const unsigned id) const
{
    const auto entry = std::find_if(entries_.begin(), entries_.end(), [id](const Entry& e) { return e.id == id; });
    return entry != entries_.end() ? &*entry : nullptr;
}

const Entry* PostArchive::findLatest(const std::string& text, const MapPoint pos) const
{
    const auto entry = std::find_if(entries_.rbegin(), entries_.rend(), [&text, pos](const Entry& e) {
        return e.message.text == text && (!pos.isValid() || e.message.pos == pos);
    });
    return entry != entries_.rend() ? &*entry : nullptr;
}

bool PostArchive::hasMessage(const PostMsg& msg) const
{
    return helpers::containsIf(entries_, [&msg](const Entry& entry) { return isOf(entry, msg); });
}

unsigned PostArchive::getNumMessages(const Filter& filter) const
{
    return static_cast<unsigned>(
      std::count_if(entries_.begin(), entries_.end(), [&filter](const Entry& entry) { return isIn(entry, filter); }));
}

unsigned PostArchive::getNumUnread(const Filter& filter) const
{
    return static_cast<unsigned>(std::count_if(entries_.begin(), entries_.end(), [&filter](const Entry& entry) {
        return isIn(entry, filter) && !entry.isRead;
    }));
}

void PostArchive::setRead(const std::vector<unsigned>& ids)
{
    for(Entry& entry : entries_)
        entry.isRead = entry.isRead || helpers::contains(ids, entry.id);
}

void PostArchive::remove(const std::vector<unsigned>& ids)
{
    helpers::eraseIf(entries_, [&ids](const Entry& entry) { return helpers::contains(ids, entry.id); });
}

std::vector<unsigned> PostArchive::getRemovable(const Filter& filter) const
{
    std::vector<unsigned> ids;
    for(const Entry& entry : entries_)
    {
        if(isIn(entry, filter) && !entry.question)
            ids.push_back(entry.id);
    }
    return ids;
}

unsigned getAgeS(const unsigned gf, const unsigned currentGF)
{
    using std::chrono::duration_cast;
    const unsigned age = currentGF > gf ? currentGF - gf : 0u;
    return static_cast<unsigned>(duration_cast<std::chrono::seconds>(gfsToDuration(age)).count());
}

std::string getAgeText(const unsigned ageS)
{
    const unsigned minutes = ageS / MINUTE_S;
    if(minutes == 0)
        return _("just now");
    if(minutes < HOUR_MIN)
        return helpers::format(_("%1% min ago"), minutes);
    return helpers::format(_("%1% h %2% min ago"), minutes / HOUR_MIN, minutes % HOUR_MIN);
}

} // namespace graphicsMod::postCards
