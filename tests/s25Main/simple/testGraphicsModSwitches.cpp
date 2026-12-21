// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/GraphicsModMenu.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/GraphicsModSwitches.h"
#include "graphicsMod/WorldLook.h"
#include "hd/HdAssets.h"
#include "helpers/containerUtils.h"
#include "libsiedler2/ArchivItem_Ini.h"
#include <boost/test/unit_test.hpp>
#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using K = graphicsMod::reg::Key;

namespace switches = graphicsMod::switches;
namespace menu = graphicsMod::menu;

namespace {
std::vector<std::string> getSavedKeys(const GraphicsModSettings& settings)
{
    libsiedler2::ArchivItem_Ini section(GraphicsModSettings::SECTION_NAME);
    settings.save(section);
    std::vector<std::string> keys;
    for(unsigned i = 0; i < section.size(); i++)
    {
        if(const auto* item = section[i])
            keys.push_back(item->getName());
    }
    return keys;
}

GraphicsModSettings loadWith(const std::string& key, int value)
{
    libsiedler2::ArchivItem_Ini section(GraphicsModSettings::SECTION_NAME);
    GraphicsModSettings().save(section);
    section.setValue(key, value);
    GraphicsModSettings settings;
    settings.load(&section);
    return settings;
}
/// The features keep their state between the tests of other suites (they expect their own defaults): note the state
/// of the running game and restore it afterwards
struct KeepRunningGame
{
    std::vector<std::pair<const switches::Switch*, unsigned>> values;
    KeepRunningGame()
    {
        for(const switches::Switch& sw : switches::getAll())
        {
            if(sw.available && !sw.available())
                continue;
            values.emplace_back(&sw, switches::getCurrent(sw, GraphicsModSettings()));
        }
    }
    ~KeepRunningGame()
    {
        for(const auto& it : values)
            switches::applyToGame(*it.first, it.second);
    }
};
} // namespace

BOOST_AUTO_TEST_SUITE(GraphicsModSwitchesSuite)

// Every key of [graphics_mod] is a switch of the menu or one of the other keys (packages, keys). A new setting without
// a line in the table of graphicsMod::switches fails here with its key.
BOOST_AUTO_TEST_CASE(TableHasEverySetting)
{
    const auto keys = getSavedKeys(GraphicsModSettings());
    BOOST_TEST_REQUIRE(!keys.empty());
    for(const std::string& key : keys)
    {
        const switches::Switch* sw = switches::find(key);
        const bool other = helpers::contains(switches::getOtherKeys(), key);
        BOOST_TEST((sw != nullptr || other), "[graphics_mod] " << key << " is missing in graphicsMod::switches");
        BOOST_TEST(!(sw && other), key << " is a switch and an other key");
        if(sw)
            BOOST_TEST(sw->isSaved(), key << " is saved, but its switch has no field of the settings");
    }
    // ... and nothing more: every saved switch and other key is written by the settings
    for(const switches::Switch& sw : switches::getAll())
    {
        if(sw.isSaved())
            BOOST_TEST(helpers::contains(keys, std::string(sw.key)), sw.key << " is not saved by the settings");
        else
            BOOST_TEST(!helpers::contains(keys, std::string(sw.key)), sw.key << " is saved, but has no field");
    }
    for(const std::string& key : switches::getOtherKeys())
        BOOST_TEST(helpers::contains(keys, key), key << " is not saved by the settings");
}

BOOST_AUTO_TEST_CASE(EntriesAreComplete)
{
    std::set<std::string> keys;
    for(const switches::Switch& sw : switches::getAll())
    {
        BOOST_TEST(keys.insert(sw.key).second, "duplicate switch " << sw.key);
        BOOST_TEST(!std::string(sw.label).empty());
        BOOST_TEST(sw.minValue <= sw.maxValue);
        // (a row without an item of the menu, e.g. a prototype, may have more values: set by key)
        BOOST_TEST((!menu::findItem(sw.regKey) || sw.maxValue - sw.minValue < 10u),
                   sw.key << ": the menu has room for 10 stages");
        // A switch of the running game only acts with a function of its own, every other one at least in the register
        const bool internal =
          sw.getEntry().art == graphicsMod::reg::Art::Internal || sw.getEntry().art == graphicsMod::reg::Art::Fixed;
        BOOST_TEST((sw.apply != nullptr || sw.isSaved() || internal),
                   sw.key << " cannot be applied to the running game");
        BOOST_TEST(std::string(sw.key) == sw.getEntry().key);
        if((sw.isSaved() && sw.isOnOff()) || (!sw.isSaved() && !internal))
            BOOST_TEST((sw.minValue == 0u && sw.maxValue == 1u && sw.isOnOff()));
        const unsigned def = switches::getDefault(sw);
        BOOST_TEST((def >= sw.minValue && def <= sw.maxValue), sw.key << ": default outside the stages");
    }
    BOOST_TEST(switches::find("no_such_switch") == nullptr);
}

// The stages of the table are those the settings accept: a value above or below is clamped by load to them
BOOST_AUTO_TEST_CASE(StagesMatchTheSettings)
{
    for(const switches::Switch& sw : switches::getAll())
    {
        if(!sw.isSaved())
            continue;
        for(unsigned value = sw.minValue; value <= sw.maxValue; value++)
            BOOST_TEST(sw.getValue(loadWith(sw.key, static_cast<int>(value))) == value, sw.key << "=" << value);
        if(!sw.isOnOff())
        {
            BOOST_TEST(sw.getValue(loadWith(sw.key, static_cast<int>(sw.maxValue) + 1)) == sw.maxValue,
                       sw.key << ": maximum of the table differs from the settings");
            BOOST_TEST(sw.getValue(loadWith(sw.key, static_cast<int>(sw.minValue) - 1)) == sw.minValue,
                       sw.key << ": minimum of the table differs from the settings");
        }
    }
}

BOOST_FIXTURE_TEST_CASE(SetChangesSettingsAndRunningGame, KeepRunningGame)
{
    GraphicsModSettings settings;
    for(const switches::Switch& sw : switches::getAll())
    {
        // Switches needing a package (HD, look, font) are not loaded here: only the settings change
        if(sw.available && !sw.available())
        {
            if(sw.isSaved())
            {
                const unsigned other = sw.getValue(settings) == sw.minValue ? sw.maxValue : sw.minValue;
                switches::set(sw, settings, other);
                BOOST_TEST(sw.getValue(settings) == other, sw.key);
            }
            continue;
        }
        const unsigned before = switches::getCurrent(sw, settings);
        for(unsigned value = sw.minValue; value <= sw.maxValue; value++)
        {
            switches::set(sw, settings, value);
            if(sw.isSaved())
                BOOST_TEST(sw.getValue(settings) == value, sw.key << "=" << value);
            // The running game has the value: the table applies to and reads from the same feature
            if(sw.current)
                BOOST_TEST(sw.current() == value, sw.key << "=" << value << " not applied");
        }
        // Clamped to the stages
        switches::set(sw, settings, sw.maxValue + 7);
        BOOST_TEST(switches::getCurrent(sw, settings) == sw.maxValue, sw.key);
        switches::set(sw, settings, before);
    }
    switches::restoreDefaults(settings);
    const GraphicsModSettings defaults;
    for(const switches::Switch& sw : switches::getAll())
    {
        if(sw.isSaved())
            BOOST_TEST(sw.getValue(settings) == sw.getValue(defaults), sw.key);
    }
}

// The start of the program applies every saved switch of the table:
// after applyAtStart the running game has the value of the settings, for all at their maximum and all at their minimum
BOOST_FIXTURE_TEST_CASE(StartAppliesEverySwitch, KeepRunningGame)
{
    for(const bool maximum : {true, false})
    {
        GraphicsModSettings settings;
        for(const switches::Switch& sw : switches::getAll())
        {
            if(sw.isSaved())
                sw.setValue(settings, maximum ? sw.maxValue : sw.minValue);
        }
        // The main switch of the new look stays on: off it hides HD, look and font at the start (newLook::applyAtStart)
        settings.set(K::new_look, 1);
        switches::applyAtStart(settings);
        for(const switches::Switch& sw : switches::getAll())
        {
            const auto art = sw.getEntry().art;
            if((art == graphicsMod::reg::Art::Internal || art == graphicsMod::reg::Art::Fixed)
               && (!sw.available || sw.available()))
            {
                BOOST_TEST(switches::getCurrent(sw, GraphicsModSettings()) == switches::getDefault(sw), sw.key);
                continue;
            }
            if(!sw.isSaved() || sw.regKey == K::new_look)
                continue;
            // The look is shown only with a package or the shaders without one, the moods only with a package
            if(sw.available && !sw.available())
                continue;
            BOOST_TEST(switches::getCurrent(sw, GraphicsModSettings()) == sw.getValue(settings),
                       sw.key << " is not applied at the start");
        }
    }
    // KeepRunningGame restores what is available here; the others back to their state at the start of the program
    hdAssets::setAreaEnabled(hdAssets::Area::World, true);
    hdAssets::setAreaEnabled(hdAssets::Area::Ui, true);
    graphicsMod::worldLook::setShown(false);
    graphicsMod::worldLook::setMood(0);
}

BOOST_FIXTURE_TEST_CASE(RestoreDefaultsKeepsPackagesAndKeys, KeepRunningGame)
{
    GraphicsModSettings settings;
    settings.hdPackage = "hd";
    settings.lookPackage = "look";
    settings.overlayFont = "font";
    settings.hdKey = KeyType::F1;
    settings.featureKeyTarget = "water";
    settings.devMenu = true;
    settings.set(K::water_toxic, 3);
    settings.set(K::roads, 0);
    switches::restoreDefaults(settings);
    BOOST_TEST(settings.hdPackage == "hd");
    BOOST_TEST(settings.lookPackage == "look");
    BOOST_TEST(settings.overlayFont == "font");
    BOOST_TEST((settings.hdKey == KeyType::F1));
    BOOST_TEST(settings.featureKeyTarget == "water");
    BOOST_TEST(settings.devMenu);
    BOOST_TEST(settings.get(K::water_toxic) == GraphicsModSettings().get(K::water_toxic));
    BOOST_TEST(settings.get(K::roads));
}

// The defaults of the keys that are no switches (s25client --list-switches) are those of the other keys of the menu
BOOST_AUTO_TEST_CASE(OtherDefaultsAreTheOtherKeys)
{
    const auto others = GraphicsModSettings::getOtherDefaults();
    std::set<std::string> keys;
    for(const auto& other : others)
        keys.insert(other.first);
    const auto& expected = switches::getOtherKeys();
    BOOST_TEST((keys == std::set<std::string>(expected.begin(), expected.end())));
    BOOST_TEST(helpers::contains(others, std::make_pair(std::string("all_key"), std::string("F5"))));
}

// The control channel and the scenes set and read every switch by its key over the register: every stage is taken and
// read back, values outside the stages, unknown keys and switches without anything loaded give an error
BOOST_FIXTURE_TEST_CASE(SetAndGetByKey, KeepRunningGame)
{
    for(const switches::Switch& sw : switches::getAll())
    {
        BOOST_TEST_INFO(sw.key);
        if(sw.available && !sw.available())
        {
            BOOST_TEST(!switches::setByKey(sw.key, static_cast<int>(sw.minValue)).empty());
            continue;
        }
        for(unsigned value = sw.minValue; value <= sw.maxValue; value++)
        {
            BOOST_TEST_INFO(value);
            BOOST_TEST(switches::setByKey(sw.key, static_cast<int>(value)).empty());
            BOOST_TEST(switches::getByKey(sw.key).value_or(sw.maxValue + 1u) == value);
        }
        BOOST_TEST(!switches::setByKey(sw.key, static_cast<int>(sw.minValue) - 1).empty());
        BOOST_TEST(!switches::setByKey(sw.key, static_cast<int>(sw.maxValue) + 1).empty());
        BOOST_TEST(switches::getByKey(sw.key).value_or(sw.maxValue + 1u) == sw.maxValue);
    }
    BOOST_TEST(switches::setByKey("no_such_switch", 0) == "unknown key 'no_such_switch'");
    BOOST_TEST(!switches::getByKey("no_such_switch"));
    BOOST_TEST(switches::setByKey("water_style", 4) == "'water_style' must be 0 to 3, not 4");
}

BOOST_AUTO_TEST_SUITE_END()
