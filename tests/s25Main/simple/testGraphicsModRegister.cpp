// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/GraphicsModMenu.h"
#include "graphicsMod/Register.h"
#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>
#include <boost/test/unit_test.hpp>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace reg = graphicsMod::reg;

BOOST_AUTO_TEST_SUITE(GraphicsModRegister)

BOOST_AUTO_TEST_CASE(KeysAreUniqueAndFound)
{
    std::set<std::string> keys;
    for(const reg::Entry& e : reg::ENTRIES)
    {
        BOOST_TEST_INFO(e.key);
        BOOST_TEST(keys.insert(e.key).second);
        BOOST_TEST(reg::find(e.key) == &e);
        BOOST_TEST(&reg::entry(reg::keyOf(e)) == &e);
    }
    BOOST_TEST(!reg::find("no_such_switch"));
    BOOST_TEST(reg::entry(reg::Key::water_style).key == std::string("water_style"));
}

BOOST_AUTO_TEST_CASE(EveryEntryIsComplete)
{
    for(const reg::Entry& e : reg::ENTRIES)
    {
        BOOST_TEST_INFO(e.key);
        BOOST_TEST(e.minValue <= e.defaultValue);
        BOOST_TEST(e.defaultValue <= e.maxValue);
        BOOST_TEST(std::string(e.text).size() > 0u);
        BOOST_TEST(std::string(e.date).size() == 10u);
        if(*e.dependsOn)
            BOOST_TEST(reg::find(e.dependsOn));
        // A switch the menu shows has its default among the stages of the menu
        if(e.saved && e.menuStages != 0)
            BOOST_TEST(e.isMenuStage(e.defaultValue));
    }
}

BOOST_AUTO_TEST_CASE(SetClampsAndCountsChanges)
{
    reg::resetToDefaults();
    for(const reg::Entry& e : reg::ENTRIES)
    {
        BOOST_TEST_INFO(e.key);
        const reg::Key key = reg::keyOf(e);
        BOOST_TEST(reg::value(key) == e.defaultValue);
        const unsigned before = reg::version();
        reg::set(key, e.defaultValue);
        BOOST_TEST(reg::version() == before);
        reg::set(key, e.maxValue + 5);
        BOOST_TEST(reg::value(key) == e.maxValue);
        reg::set(key, e.minValue - 5);
        BOOST_TEST(reg::value(key) == e.minValue);
        BOOST_TEST(reg::version() != before);
    }
    reg::resetToDefaults();
    for(const reg::Entry& e : reg::ENTRIES)
        BOOST_TEST(reg::value(reg::keyOf(e)) == e.defaultValue);
}

BOOST_AUTO_TEST_CASE(SavedValuesOfOnOffSwitches)
{
    for(const reg::Entry& e : reg::ENTRIES)
    {
        BOOST_TEST_INFO(e.key);
        if(e.onOff)
        {
            BOOST_TEST(e.fromSaved(0) == 0);
            BOOST_TEST(e.fromSaved(7) == 1);
            BOOST_TEST(e.fromSaved(-1) == 1);
        } else
        {
            BOOST_TEST(e.fromSaved(e.maxValue + 1) == e.maxValue);
            BOOST_TEST(e.fromSaved(e.minValue - 1) == e.minValue);
        }
    }
}

// The recommended look differs from the defaults only in saved switches, with a stage of the menu each
BOOST_AUTO_TEST_CASE(RecommendedLookDiffersFromTheDefaults)
{
    std::set<std::string> keys;
    for(const reg::Recommendation& r : reg::RECOMMENDED)
    {
        const reg::Entry& e = reg::entry(r.key);
        BOOST_TEST_INFO(e.key);
        BOOST_TEST(keys.insert(e.key).second);
        BOOST_TEST(e.saved);
        BOOST_TEST(r.value != e.defaultValue);
        BOOST_TEST(e.clamp(r.value) == r.value);
        if(e.menuStages != 0)
            BOOST_TEST(e.isMenuStage(r.value));
        BOOST_TEST(reg::recommendedValue(r.key) == r.value);
    }
    BOOST_TEST(reg::recommendedValue(reg::Key::ui_theme) == 1);
    for(const reg::Entry& e : reg::ENTRIES)
    {
        if(!keys.count(e.key))
            BOOST_TEST(reg::recommendedValue(reg::keyOf(e)) == e.defaultValue, e.key);
    }
}

namespace {
/// The register as external tools read it (menu::writeJson)
boost::property_tree::ptree readRegisterJson(const std::vector<std::pair<std::string, std::string>>& otherKeys = {})
{
    std::stringstream json;
    graphicsMod::menu::writeJson(json, otherKeys);
    boost::property_tree::ptree tree;
    boost::property_tree::read_json(json, tree);
    return tree;
}

/// Values of a JSON array (the children without names)
std::vector<std::string> arrayValues(const boost::property_tree::ptree& array)
{
    std::vector<std::string> values;
    for(const auto& child : array)
        values.push_back(child.second.get_value<std::string>());
    return values;
}
} // namespace

BOOST_AUTO_TEST_CASE(JsonNamesEveryKey)
{
    const boost::property_tree::ptree json = readRegisterJson();
    BOOST_TEST(json.get<int>("schema") == 1);
    // A row per entry in the order of the register, with its stages
    std::vector<std::string> keys;
    for(const auto& row : json.get_child("eintraege"))
        keys.push_back(row.second.get<std::string>("key"));
    std::vector<std::string> expected;
    for(const reg::Entry& e : reg::ENTRIES)
        expected.push_back(e.key);
    BOOST_TEST(keys == expected, boost::test_tools::per_element());
    for(const auto& row : json.get_child("eintraege"))
    {
        // External tools take the recommended look from here
        const reg::Entry& e = *reg::find(row.second.get<std::string>("key"));
        BOOST_TEST(row.second.get<int>("empfohlen") == reg::recommendedValue(reg::keyOf(e)), e.key);
        if(row.second.get<std::string>("key") == reg::entry(reg::Key::water_reflection).key)
            BOOST_TEST(arrayValues(row.second.get_child("menuestufen")) == (std::vector<std::string>{"0", "2"}),
                       boost::test_tools::per_element());
    }
    BOOST_TEST(json.get_child("weitere").empty());
    // Keys outside the register with their defaults
    const boost::property_tree::ptree withOthers = readRegisterJson({{"all_key", "F5"}, {"dev_menu", "0"}});
    std::vector<std::pair<std::string, std::string>> others;
    for(const auto& row : withOthers.get_child("weitere"))
        others.emplace_back(row.second.get<std::string>("key"), row.second.get<std::string>("default"));
    BOOST_TEST((others == std::vector<std::pair<std::string, std::string>>{{"all_key", "F5"}, {"dev_menu", "0"}}));
}

BOOST_AUTO_TEST_SUITE_END()
