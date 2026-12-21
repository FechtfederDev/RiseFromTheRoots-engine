// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <boost/filesystem/path.hpp>
#include <cstddef>
#include <ctime>
#include <map>
#include <utility>
#include <vector>

namespace libsiedler2 {
class Archiv;
class ArchivItem_Palette;
} // namespace libsiedler2

namespace texturePacks {

/// Shows the entries of an archive in place of the entries with the same index of another one and takes them back.
/// Entries are swapped and never destroyed, so pointers to an image of either archive stay valid (windows keep such
/// pointers while they are open). An entry the target has none for is added, an entry the target has a bitmap of
/// another kind for is left out: the game asks for player bitmaps by their kind.
class ObjectOverride
{
public:
    ObjectOverride();
    ~ObjectOverride();

    /// Read an archive in the format of the map files. It stays in memory until this object is destroyed, reading the
    /// unchanged file again returns the same archive. nullptr (with a log line) if it has no usable entry.
    libsiedler2::Archiv* read(const boost::filesystem::path& file, const libsiedler2::ArchivItem_Palette* palette);
    /// Show the entries of the archive in the target instead of what is shown now, nullptr for none of them. Returns
    /// false if that is what is shown already.
    bool apply(libsiedler2::Archiv& target, libsiedler2::Archiv* entries);
    /// Take everything back. Needs the target of the last apply to be still there.
    void restore();
    /// Number of entries shown now
    size_t getNumShown() const { return shown_.size(); }

private:
    using FileKey = std::pair<boost::filesystem::path, std::time_t>;
    std::map<FileKey, libsiedler2::Archiv> archives_;
    libsiedler2::Archiv* target_ = nullptr;
    libsiedler2::Archiv* entries_ = nullptr;
    std::vector<size_t> shown_;
};

} // namespace texturePacks
