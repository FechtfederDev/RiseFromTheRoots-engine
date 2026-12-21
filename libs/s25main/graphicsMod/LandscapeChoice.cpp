// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "LandscapeChoice.h"
#include "GraphicsModSettings.h"
#include "OverlayFont.h"
#include "RTTR_Assert.h"
#include "WorldLook.h"
#include "hd/HdAssets.h"
#include "hd/HdPackages.h"
#include "helpers/containerUtils.h"
#include "texturePacks/TexturePacks.h"
#include <array>
#include <mygettext/mygettext.h>
#include <optional>
#include <utility>

namespace graphicsMod::landscapeChoice {

static_assert(GraphicsModSettings::NUM_TEXTURE_PACK_KEYS == texturePacks::NUM_LANDSCAPES);

namespace {
    /// Names of the landscapes texture packs have files for, in the order of texturePacks
    constexpr std::array<const char*, texturePacks::NUM_LANDSCAPES> LANDSCAPE_NAMES{
      {gettext_noop("Greenland"), gettext_noop("Wasteland"), gettext_noop("Winter world")}};
    std::vector<texturePacks::Pack> packs;
    bool arePacksFound = false;
    std::string failedPack;
    /// The pack the textures of the terrain were cut from at the last call of sync
    std::string terrainPack;
    /// State of the all key while a pack is chosen, not set: as the setting of the main switch says
    std::optional<bool> packKey;
    std::optional<unsigned> gameLandscape;

    const texturePacks::Pack* findPack(const std::string& name)
    {
        if(!arePacksFound)
            findPacks();
        const auto it =
          helpers::findIf(packs, [&name](const texturePacks::Pack& pack) { return pack.name == name && !pack.isHd; });
        return it == packs.end() ? nullptr : &*it;
    }

    /// The pack the choice for the landscape of the game means, nullptr if it is none, it is gone or has no files for
    /// it
    const texturePacks::Pack* findChosenPack(const GraphicsModSettings& settings)
    {
        if(!gameLandscape)
            return nullptr;
        const std::string choice = getChoice(settings, *gameLandscape);
        if(choice.empty() || choice == failedPack)
            return nullptr;
        const texturePacks::Pack* pack = findPack(choice);
        return pack && texturePacks::hasLandscape(*pack, *gameLandscape) ? pack : nullptr;
    }

    bool isOriginalChosen(const GraphicsModSettings& settings)
    {
        return gameLandscape && getChoice(settings, *gameLandscape) == texturePacks::ORIGINAL_NAME;
    }

    bool isListed(const texturePacks::Pack& pack)
    {
        if(pack.isHd)
            return false;
        return !texturePacks::hasFiles(pack) || !gameLandscape || texturePacks::hasLandscape(pack, *gameLandscape);
    }

    std::string getActiveName()
    {
        const texturePacks::Pack* active = texturePacks::getActive();
        return active ? active->name : std::string();
    }

    bool isPackKeyOn(const GraphicsModSettings& settings)
    {
        return packKey.value_or(settings.get(reg::Key::new_look) != 0);
    }

    void holdBackNewLook(const bool heldBack)
    {
        hdAssets::setHeldBack(heldBack);
        worldLook::setHeldBack(heldBack);
        overlayFont::setHeldBack(heldBack);
    }
} // namespace

void findPacks()
{
    packs = texturePacks::findPacks(texturePacks::getDefaultRoots());
    arePacksFound = true;
}

std::vector<Entry> getEntries()
{
    std::vector<Entry> entries(1);
    if(!arePacksFound)
        findPacks();
    for(const texturePacks::Pack& pack : packs)
    {
        if(isListed(pack))
        {
            Entry entry;
            entry.packName = pack.name;
            entries.push_back(std::move(entry));
        }
    }
    for(const hdAssets::PackageInfo* package : hdAssets::getTexturePacks())
    {
        Entry entry;
        entry.hdPackage = package;
        entries.push_back(std::move(entry));
    }
    return entries;
}

unsigned getCurrent(const std::vector<Entry>& entries, const GraphicsModSettings& settings)
{
    const texturePacks::Pack* pack = findChosenPack(settings);
    const bool isOriginal = isOriginalChosen(settings);
    const hdAssets::PackageInfo* hdPackage = hdAssets::getActivePackage();
    const int index = helpers::indexOfIf(entries, [&](const Entry& entry) {
        if(pack)
            return entry.packName == pack->name;
        return isOriginal ? entry.isOriginal() : entry.hdPackage && entry.hdPackage == hdPackage;
    });
    return index < 0 ? 0u : static_cast<unsigned>(index);
}

bool select(const Entry& entry, GraphicsModSettings& settings)
{
    if(!entry.packName.empty())
        return selectPack(entry.packName, settings);
    if(entry.hdPackage)
    {
        if(!selectHdPackage(entry.hdPackage->id))
            return false;
        settings.hdPackageId = entry.hdPackage->id;
        useHdPackage(settings);
    } else
    {
        settings.texturePacks.fill(texturePacks::ORIGINAL_NAME);
        settings.isTexturePackOn = true;
        failedPack.clear();
        packKey.reset();
    }
    return true;
}

bool selectPack(const std::string& name, GraphicsModSettings& settings)
{
    const texturePacks::Pack* pack = findPack(name);
    if(!pack || !texturePacks::canRead(*pack))
    {
        failedPack = name;
        return false;
    }
    for(unsigned i = 0; i < texturePacks::NUM_LANDSCAPES; i++)
    {
        if(texturePacks::hasLandscape(*pack, i))
            settings.texturePacks[i] = name;
    }
    settings.isTexturePackOn = true;
    failedPack.clear();
    packKey = true;
    return true;
}

std::string getLandscapeName(const unsigned landscape)
{
    RTTR_Assert(landscape < texturePacks::NUM_LANDSCAPES);
    return _(LANDSCAPE_NAMES[landscape]);
}

std::vector<std::string> getPacks(const unsigned landscape)
{
    RTTR_Assert(landscape < texturePacks::NUM_LANDSCAPES);
    if(!arePacksFound)
        findPacks();
    std::vector<std::string> names;
    for(const texturePacks::Pack& pack : packs)
    {
        if(!pack.isHd && texturePacks::hasLandscape(pack, landscape))
            names.push_back(pack.name);
    }
    return names;
}

std::string getChoice(const GraphicsModSettings& settings, const unsigned landscape)
{
    RTTR_Assert(landscape < texturePacks::NUM_LANDSCAPES);
    if(!settings.isTexturePackOn)
        return std::string();
    const std::string& choice = settings.texturePacks[landscape];
    return choice.empty() ? texturePacks::ORIGINAL_NAME : choice;
}

void setTexturePackOn(const bool isOn, GraphicsModSettings& settings)
{
    settings.isTexturePackOn = isOn;
    failedPack.clear();
    packKey.reset();
}

bool selectFor(const unsigned landscape, const std::string& choice, GraphicsModSettings& settings)
{
    RTTR_Assert(landscape < texturePacks::NUM_LANDSCAPES);
    const bool isPack = !choice.empty() && choice != texturePacks::ORIGINAL_NAME;
    if(isPack)
    {
        const texturePacks::Pack* pack = findPack(choice);
        if(!pack || !texturePacks::hasLandscape(*pack, landscape) || !texturePacks::canRead(*pack))
        {
            failedPack = choice;
            return false;
        }
    }
    settings.texturePacks[landscape] = choice;
    settings.isTexturePackOn = true;
    failedPack.clear();
    if(isPack)
        packKey = true;
    else
        packKey.reset();
    return true;
}

void useHdPackage(GraphicsModSettings& settings)
{
    settings.texturePacks.fill(std::string());
    settings.isTexturePackOn = false;
    failedPack.clear();
    packKey.reset();
}

bool selectHdPackage(const std::string& id)
{
    // The layers of a package bind to the graphics in the archives, which have to be those of the original files
    texturePacks::hideObjects();
    const bool isSelected = hdAssets::selectPackage(id);
    texturePacks::syncObjects();
    return isSelected;
}

void enterGame(const unsigned landscape)
{
    gameLandscape =
      landscape < texturePacks::NUM_LANDSCAPES ? std::optional<unsigned>(landscape) : std::optional<unsigned>();
}

std::optional<unsigned> getLandscape()
{
    return gameLandscape;
}

bool sync(const GraphicsModSettings& settings)
{
    const texturePacks::Pack* pack = findChosenPack(settings);
    if(!pack)
        packKey.reset();
    const bool isWanted = pack && isPackKeyOn(settings);
    if(isWanted && pack->name != getActiveName() && !texturePacks::activate(*pack))
    {
        failedPack = pack->name;
        pack = nullptr;
    }
    if(!pack || !isWanted)
        texturePacks::deactivate();
    // First the new look: filling the caches makes the HD textures only if it is not held back
    holdBackNewLook(pack || isOriginalChosen(settings));
    texturePacks::syncObjects();
    std::string active = getActiveName();
    if(active == terrainPack)
        return false;
    terrainPack = std::move(active);
    return true;
}

void leaveGame()
{
    holdBackNewLook(false);
    gameLandscape.reset();
    arePacksFound = false;
    failedPack.clear();
    packKey.reset();
}

bool isPackChosen(const GraphicsModSettings& settings)
{
    return findChosenPack(settings) != nullptr;
}

bool isHeldBack(const GraphicsModSettings& settings)
{
    return isPackChosen(settings) || isOriginalChosen(settings);
}

bool togglePack(const GraphicsModSettings& settings)
{
    packKey = !isPackKeyOn(settings);
    return *packKey;
}

const std::string& getFailedPack()
{
    return failedPack;
}

} // namespace graphicsMod::landscapeChoice
