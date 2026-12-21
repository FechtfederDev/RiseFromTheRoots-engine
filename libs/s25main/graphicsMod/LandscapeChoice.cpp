// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "LandscapeChoice.h"
#include "GraphicsModSettings.h"
#include "NewLook.h"
#include "hd/HdPackages.h"
#include "helpers/containerUtils.h"
#include "texturePacks/TexturePacks.h"
#include <utility>

namespace graphicsMod::landscapeChoice {

namespace {
    std::vector<texturePacks::Pack> packs;
    bool arePacksFound = false;
    std::string failedPack;
    /// The pack the textures of the terrain were cut from at the last call of sync
    std::string terrainPack;

    const texturePacks::Pack* findPack(const std::string& name)
    {
        if(!arePacksFound)
            findPacks();
        const auto it =
          helpers::findIf(packs, [&name](const texturePacks::Pack& pack) { return pack.name == name && !pack.isHd; });
        return it == packs.end() ? nullptr : &*it;
    }

    bool activate(const std::string& name)
    {
        const texturePacks::Pack* pack = findPack(name);
        if(pack && texturePacks::activate(*pack))
        {
            failedPack.clear();
            return true;
        }
        failedPack = name;
        return false;
    }

    std::string getActiveName()
    {
        const texturePacks::Pack* active = texturePacks::getActive();
        return active ? active->name : std::string();
    }

    /// False if the new look is switched off. With nothing else of the new look there is nothing to switch.
    bool isNewLookShown() { return newLook::isOn() || !newLook::isAvailable(); }
} // namespace

void findPacks()
{
    packs = texturePacks::findPacks(texturePacks::getDefaultRoots());
    arePacksFound = true;
}

std::vector<Entry> getEntries()
{
    std::vector<Entry> entries(1);
    for(const hdAssets::PackageInfo* package : hdAssets::getGroundPackages())
    {
        Entry entry;
        entry.groundPackage = package;
        entries.push_back(std::move(entry));
    }
    if(!arePacksFound)
        findPacks();
    for(const texturePacks::Pack& pack : packs)
    {
        if(!pack.isHd)
        {
            Entry entry;
            entry.packName = pack.name;
            entries.push_back(std::move(entry));
        }
    }
    return entries;
}

unsigned getCurrent(const std::vector<Entry>& entries, const GraphicsModSettings& settings)
{
    const hdAssets::PackageInfo* ground = hdAssets::getGroundPackage();
    const bool isPackShown = !settings.texturePack.empty() && settings.texturePack != failedPack;
    const int index = helpers::indexOfIf(entries, [&](const Entry& entry) {
        return isPackShown ? entry.packName == settings.texturePack :
                             entry.groundPackage == ground && entry.packName.empty();
    });
    return index < 0 ? 0u : static_cast<unsigned>(index);
}

bool select(const Entry& entry, GraphicsModSettings& settings)
{
    if(entry.packName.empty())
    {
        const std::string groundId = entry.groundPackage ? entry.groundPackage->id : std::string();
        if(!hdAssets::selectGroundPackage(groundId))
            return false;
        settings.hdGroundPackageId = groundId;
        failedPack.clear();
    } else
    {
        if(!activate(entry.packName))
            return false;
        hdAssets::selectGroundPackage("");
        settings.hdGroundPackageId.clear();
    }
    settings.texturePack = entry.packName;
    return true;
}

bool sync(const GraphicsModSettings& settings)
{
    const std::string& wanted = settings.texturePack;
    const bool isShown = !wanted.empty() && wanted != failedPack && isNewLookShown();
    if(!isShown || (wanted != getActiveName() && !activate(wanted)))
        texturePacks::deactivate();
    std::string active = getActiveName();
    if(active == terrainPack)
        return false;
    if(!active.empty())
        hdAssets::selectGroundPackage("");
    terrainPack = std::move(active);
    return true;
}

const std::string& getFailedPack()
{
    return failedPack;
}

} // namespace graphicsMod::landscapeChoice
