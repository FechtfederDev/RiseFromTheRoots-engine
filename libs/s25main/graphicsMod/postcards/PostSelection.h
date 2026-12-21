// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/postcards/PostArchive.h"
#include <optional>
#include <vector>

namespace graphicsMod::postCards {

/// Which messages of the archive the window lists and which one it shows. The message shown stays while others come;
/// where it goes, the next one takes its place.
class PostSelection
{
public:
    /// Shows the latest question not read yet, else the latest message
    explicit PostSelection(PostArchive& archive);

    const Filter& getFilter() const { return filter_; }
    /// Lists the category and shows its latest message
    void setFilter(const Filter& filter);

    /// The rows of the list
    std::vector<Group> getGroups() const { return archive_->getGroups(filter_); }
    /// The message shown, none if the list is empty
    const Entry* getShown() const;
    /// Where the message shown stands: its row and its place among the messages alike
    struct Place
    {
        unsigned row;
        unsigned index;
    };
    std::optional<Place> getPlace(const std::vector<Group>& groups) const;

    /// Shows the latest message of the row
    void showRow(unsigned row);
    /// Shows this message, in the list of all if its category is not listed
    void show(const Entry& entry);
    /// Shows the latest or the oldest one of the messages alike
    void showNewestAlike();
    void showOldestAlike();
    /// Shows the next older or newer message: through the messages alike, then those of the next row
    void showOlder();
    void showNewer();
    /// Shows the latest message if none is shown, as when the first one comes while the window is open
    void showAny();
    /// The message shown and those alike are read
    void setShownRead();
    /// Removes the messages from the archive. Without the one shown the next older one alike takes its place, then the
    /// row that moves up.
    void remove(const std::vector<unsigned>& ids);

private:
    void showLatest();

    PostArchive* archive_;
    Filter filter_;
    std::optional<unsigned> shownId_;
};

} // namespace graphicsMod::postCards
