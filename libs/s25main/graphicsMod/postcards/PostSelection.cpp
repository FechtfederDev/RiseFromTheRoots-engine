// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/postcards/PostSelection.h"
#include "helpers/containerUtils.h"
#include <algorithm>

namespace graphicsMod::postCards {

namespace {
    std::vector<unsigned> getIds(const Group& group)
    {
        std::vector<unsigned> ids;
        ids.reserve(group.entries.size());
        for(const Entry* entry : group.entries)
            ids.push_back(entry->id);
        return ids;
    }
} // namespace

PostSelection::PostSelection(PostArchive& archive) : archive_(&archive)
{
    showLatest();
    for(const Group& group : getGroups())
    {
        if(group.getLatest().question && group.hasUnread())
        {
            shownId_ = group.getLatest().id;
            break;
        }
    }
}

void PostSelection::setFilter(const Filter& filter)
{
    filter_ = filter;
    showLatest();
}

void PostSelection::showLatest()
{
    shownId_.reset();
    showRow(0);
}

const Entry* PostSelection::getShown() const
{
    return shownId_ ? archive_->find(*shownId_) : nullptr;
}

std::optional<PostSelection::Place> PostSelection::getPlace(const std::vector<Group>& groups) const
{
    for(unsigned row = 0; row < groups.size(); row++)
    {
        const std::vector<const Entry*>& entries = groups[row].entries;
        for(unsigned index = 0; index < entries.size(); index++)
        {
            if(entries[index]->id == shownId_)
                return Place{row, index};
        }
    }
    return std::nullopt;
}

void PostSelection::showRow(const unsigned row)
{
    const std::vector<Group> groups = getGroups();
    if(row < groups.size())
        shownId_ = groups[row].getLatest().id;
}

void PostSelection::show(const Entry& entry)
{
    if(filter_ && entry.message.picture.category != *filter_)
        filter_.reset();
    shownId_ = entry.id;
}

void PostSelection::showNewestAlike()
{
    const std::vector<Group> groups = getGroups();
    if(const std::optional<Place> place = getPlace(groups))
        shownId_ = groups[place->row].entries.front()->id;
}

void PostSelection::showOldestAlike()
{
    const std::vector<Group> groups = getGroups();
    if(const std::optional<Place> place = getPlace(groups))
        shownId_ = groups[place->row].entries.back()->id;
}

void PostSelection::showOlder()
{
    const std::vector<Group> groups = getGroups();
    const std::optional<Place> place = getPlace(groups);
    if(!place)
        showLatest();
    else if(place->index + 1 < groups[place->row].entries.size())
        shownId_ = groups[place->row].entries[place->index + 1]->id;
    else if(place->row + 1 < groups.size())
        shownId_ = groups[place->row + 1].getLatest().id;
}

void PostSelection::showNewer()
{
    const std::vector<Group> groups = getGroups();
    const std::optional<Place> place = getPlace(groups);
    if(!place)
        showLatest();
    else if(place->index > 0)
        shownId_ = groups[place->row].entries[place->index - 1]->id;
    else if(place->row > 0)
        shownId_ = groups[place->row - 1].entries.back()->id;
}

void PostSelection::showAny()
{
    if(!getPlace(getGroups()))
        showLatest();
}

void PostSelection::setShownRead()
{
    const std::vector<Group> groups = getGroups();
    const std::optional<Place> place = getPlace(groups);
    if(place && groups[place->row].hasUnread())
        archive_->setRead(getIds(groups[place->row]));
}

void PostSelection::remove(const std::vector<unsigned>& ids)
{
    const std::vector<Group> before = getGroups();
    const std::optional<Place> place = getPlace(before);
    std::vector<unsigned> alike;
    if(place)
        alike = getIds(before[place->row]);
    archive_->remove(ids);
    if(!place || !helpers::contains(ids, alike[place->index]))
        return;
    const auto isKept = [this](const unsigned id) { return archive_->find(id) != nullptr; };
    const auto shown = alike.begin() + place->index;
    const auto older = std::find_if(shown, alike.end(), isKept);
    const auto newer = std::find_if(std::make_reverse_iterator(shown), alike.rend(), isKept);
    if(older != alike.end())
        shownId_ = *older;
    else if(newer != alike.rend())
        shownId_ = *newer;
    else
    {
        shownId_.reset();
        const auto numRows = static_cast<unsigned>(getGroups().size());
        if(numRows > 0)
            showRow(std::min(place->row, numRows - 1));
    }
}

} // namespace graphicsMod::postCards
