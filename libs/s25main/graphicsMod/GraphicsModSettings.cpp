// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GraphicsModSettings.h"
#include "libsiedler2/ArchivItem_Ini.h"
#include <algorithm>
#include <array>
#include <string>
#include <utility>
#include <vector>

namespace {
/// Keys that can switch the graphics: function keys without a meaning in game (dskGameInterface uses F2, F3, F8-F12)
/// and F6, F7 of the cheat mode, which the keys of the mod take while the mod is active
const std::array<std::pair<KeyType, const char*>, 5> TOGGLE_KEYS = {
  {{KeyType::F1, "F1"}, {KeyType::F4, "F4"}, {KeyType::F5, "F5"}, {KeyType::F6, "F6"}, {KeyType::F7, "F7"}}};
constexpr const char* RECOMMENDED_LOOK_DUE_KEY = "recommended_look_due";
} // namespace

std::string GraphicsModSettings::getKeyName(KeyType key)
{
    for(const auto& it : TOGGLE_KEYS)
    {
        if(it.first == key)
            return it.second;
    }
    return "none";
}

KeyType GraphicsModSettings::parseKeyName(const std::string& name)
{
    for(const auto& it : TOGGLE_KEYS)
    {
        if(name == it.second)
            return it.first;
    }
    return KeyType::Invalid;
}

std::array<int, graphicsMod::reg::NUM_KEYS> GraphicsModSettings::getDefaults()
{
    std::array<int, graphicsMod::reg::NUM_KEYS> values{};
    for(unsigned i = 0; i < graphicsMod::reg::NUM_KEYS; i++)
        values[i] = graphicsMod::reg::ENTRIES[i].defaultValue;
    return values;
}

void GraphicsModSettings::load(const libsiedler2::ArchivItem_Ini* section)
{
    *this = GraphicsModSettings();
    isRecommendedLookDue = true;
    if(!section)
        return;
    hdPackage = section->getValue("hd_package", hdPackage);
    hdPackageId = section->getValue("hd_package_id", hdPackageId);
    hdGroundPackageId = section->getValue("hd_ground_package_id", hdGroundPackageId);
    for(unsigned i = 0; i < NUM_TEXTURE_PACK_KEYS; i++)
        texturePacks[i] = section->getValue(TEXTURE_PACK_KEYS[i], texturePacks[i]);
    isTexturePackOn = section->getValue("texture_pack_on", isTexturePackOn) != 0;
    lookPackage = section->getValue("look_package", lookPackage);
    overlayFont = section->getValue("overlay_font", overlayFont);
    // Every saved switch of the register: on/off switches are on for every value other than 0, stages are clamped
    for(unsigned i = 0; i < graphicsMod::reg::NUM_KEYS; i++)
    {
        const graphicsMod::reg::Entry& e = graphicsMod::reg::ENTRIES[i];
        if(e.saved && section->find(e.key))
        {
            values_[i] = e.fromSaved(section->getValue(e.key, values_[i]));
            hasSavedSwitches_ = true;
        }
    }
    // Settings of a version without the window of the messages: it follows the cards, as one switch of the players sets
    // both
    using graphicsMod::reg::Key;
    if(!section->find(graphicsMod::reg::entry(Key::ui_post_window).key))
        set(Key::ui_post_window, get(Key::ui_post_cards));
    wallLightK = std::clamp(section->getValue("wall_light_k", wallLightK), -100, 100);
    // The keys of the first versions (toggle_key: HD, default F4; look_key: world look, default F5) are not read: the
    // game saves all values, so they are in every settings file and would keep the old layout. They get dropped on
    // the next save.
    allKey = parseKeyName(section->getValue("all_key", getKeyName(allKey)));
    hdKey = parseKeyName(section->getValue("hd_key", getKeyName(hdKey)));
    shaderKey = parseKeyName(section->getValue("shader_key", getKeyName(shaderKey)));
    featureKey = parseKeyName(section->getValue("feature_key", getKeyName(featureKey)));
    featureKeyTarget = section->getValue("feature_key_target", featureKeyTarget);
    devMenu = section->getValue("dev_menu", devMenu) != 0;
    isRecommendedLookDue = !hasSavedSwitches_ || section->getValue(RECOMMENDED_LOOK_DUE_KEY, 0) != 0;
}

void GraphicsModSettings::save(libsiedler2::ArchivItem_Ini& section) const
{
    section.setValue("hd_package", hdPackage);
    section.setValue("hd_package_id", hdPackageId);
    section.setValue("hd_ground_package_id", hdGroundPackageId);
    for(unsigned i = 0; i < NUM_TEXTURE_PACK_KEYS; i++)
        section.setValue(TEXTURE_PACK_KEYS[i], texturePacks[i]);
    section.setValue("texture_pack_on", isTexturePackOn);
    section.setValue("look_package", lookPackage);
    section.setValue("overlay_font", overlayFont);
    for(unsigned i = 0; i < graphicsMod::reg::NUM_KEYS; i++)
    {
        const graphicsMod::reg::Entry& e = graphicsMod::reg::ENTRIES[i];
        if(e.saved)
            section.setValue(e.key, values_[i]);
    }
    section.setValue("wall_light_k", wallLightK);
    section.setValue("all_key", getKeyName(allKey));
    section.setValue("hd_key", getKeyName(hdKey));
    section.setValue("shader_key", getKeyName(shaderKey));
    section.setValue("feature_key", getKeyName(featureKey));
    section.setValue("feature_key_target", featureKeyTarget);
    section.setValue("dev_menu", devMenu);
    if(isRecommendedLookDue)
        section.setValue(RECOMMENDED_LOOK_DUE_KEY, isRecommendedLookDue);
}

std::vector<std::pair<std::string, std::string>> GraphicsModSettings::getOtherDefaults()
{
    libsiedler2::ArchivItem_Ini section(SECTION_NAME);
    GraphicsModSettings().save(section);
    std::vector<std::pair<std::string, std::string>> others;
    for(unsigned i = 0; i < section.size(); i++)
    {
        const auto* item = section[i];
        if(item && !graphicsMod::reg::find(item->getName()))
            others.emplace_back(item->getName(), section.getValue(item->getName()));
    }
    return others;
}
