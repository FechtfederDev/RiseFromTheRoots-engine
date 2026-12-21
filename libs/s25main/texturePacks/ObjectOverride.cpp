// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ObjectOverride.h"
#include "libsiedler2/Archiv.h"
#include "libsiedler2/ArchivItem_BitmapBase.h"
#include "libsiedler2/ArchivItem_Bitmap_Player.h"
#include "libsiedler2/ErrorCodes.h"
#include "libsiedler2/libsiedler2.h"
#include "s25util/Log.h"
#include <boost/filesystem/operations.hpp>
#include <exception>
#include <stdexcept>

namespace bfs = boost::filesystem;
using libsiedler2::Archiv;
using libsiedler2::ArchivItem;

namespace texturePacks {
namespace {
    bool isBitmap(const ArchivItem& item) { return dynamic_cast<const libsiedler2::ArchivItem_BitmapBase*>(&item); }
    bool isPlayerBitmap(const ArchivItem& item)
    {
        return dynamic_cast<const libsiedler2::ArchivItem_Bitmap_Player*>(&item);
    }

    bool canReplace(const ArchivItem* original, const ArchivItem& entry)
    {
        return isBitmap(entry)
               && (!original || (isBitmap(*original) && isPlayerBitmap(*original) == isPlayerBitmap(entry)));
    }

    void swapEntry(Archiv& first, Archiv& second, const size_t index)
    {
        auto entry = first.release(index);
        first.set(index, second.release(index));
        second.set(index, std::move(entry));
    }

    Archiv readArchive(const bfs::path& file, const libsiedler2::ArchivItem_Palette* palette)
    {
        Archiv archive;
        if(const int ec = libsiedler2::load(file, archive, palette))
            throw std::runtime_error(libsiedler2::getErrorString(ec));
        for(const auto& entry : archive)
        {
            if(entry && isBitmap(*entry))
                return archive;
        }
        throw std::runtime_error("no image in the file");
    }
} // namespace

ObjectOverride::ObjectOverride() = default;
ObjectOverride::~ObjectOverride() = default;

Archiv* ObjectOverride::read(const bfs::path& file, const libsiedler2::ArchivItem_Palette* palette)
{
    try
    {
        FileKey key(file, bfs::last_write_time(file));
        const auto it = archives_.find(key);
        if(it != archives_.end())
            return &it->second;
        return &archives_.emplace(std::move(key), readArchive(file, palette)).first->second;
    } catch(const std::exception& e)
    {
        LOG.write("Texture pack file %1%: %2%\n") % file % e.what();
        return nullptr;
    }
}

bool ObjectOverride::apply(Archiv& target, Archiv* entries)
{
    if(entries == entries_ && (!entries || &target == target_))
        return false;
    restore();
    if(!entries)
        return true;
    target_ = &target;
    entries_ = entries;
    if(target.size() < entries->size())
        target.allocInc(entries->size() - target.size());
    for(size_t i = 0; i < entries->size(); i++)
    {
        const ArchivItem* const entry = entries->get(i);
        if(entry && canReplace(target.get(i), *entry))
        {
            swapEntry(target, *entries, i);
            shown_.push_back(i);
        }
    }
    return true;
}

void ObjectOverride::restore()
{
    for(const size_t index : shown_)
        swapEntry(*target_, *entries_, index);
    shown_.clear();
    target_ = entries_ = nullptr;
}

} // namespace texturePacks
