// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/GraphicsModMenu.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/GraphicsModSwitches.h"
#include "graphicsMod/SwitchConsole.h"
#include <boost/algorithm/string/predicate.hpp>
#include <boost/filesystem.hpp>
#include <boost/nowide/fstream.hpp>
#include <boost/test/unit_test.hpp>
#include <string>
#include <utility>
#include <vector>

namespace reg = graphicsMod::reg;
namespace console = graphicsMod::switchConsole;
using boost::algorithm::contains;
using boost::algorithm::starts_with;

namespace {
/// The register values of the running game are shared with the other suites: restore them afterwards
struct KeepRegister
{
    std::vector<int> values;
    KeepRegister()
    {
        for(const reg::Entry& e : reg::ENTRIES)
            values.push_back(reg::value(reg::keyOf(e)));
    }
    ~KeepRegister()
    {
        for(unsigned i = 0; i < values.size(); i++)
            reg::set(static_cast<reg::Key>(i), values[i]);
    }
};

/// Saved switches with stages and something always loaded they act on, the first and the second one of the register
std::vector<const reg::Entry*> getPlainStageSwitches()
{
    std::vector<const reg::Entry*> result;
    for(const reg::Entry& e : reg::ENTRIES)
    {
        const auto* sw = graphicsMod::switches::find(e.key);
        if(e.saved && !e.onOff && e.maxValue > e.minValue + 1 && !sw->available && !sw->apply)
            result.push_back(&e);
    }
    return result;
}

/// A saved prototype: it has no item in the menu
const reg::Entry* findPrototype()
{
    for(const reg::Entry& e : reg::ENTRIES)
    {
        if(e.saved && e.status == reg::Status::Prototype && !graphicsMod::menu::findItem(reg::keyOf(e)))
            return &e;
    }
    return nullptr;
}
} // namespace

BOOST_AUTO_TEST_SUITE(SwitchConsoleSuite)

BOOST_AUTO_TEST_CASE(LineIsSplitIntoWords)
{
    const std::vector<std::string> expected = {"a=1", "b=2", "c=3", "d", "e=4"};
    BOOST_TEST(console::splitWords("a=1 b = 2;c=3, d\ne= 4 ") == expected, boost::test_tools::per_element());
    BOOST_TEST(console::splitWords(" ;, ").empty());
}

BOOST_AUTO_TEST_CASE(SeveralAssignmentsInOneLine)
{
    const KeepRegister keep;
    const auto switches = getPlainStageSwitches();
    BOOST_TEST_REQUIRE(switches.size() >= 2u);
    const reg::Entry& a = *switches[0];
    const reg::Entry& b = *switches[1];
    GraphicsModSettings settings;
    const std::string line =
      std::string(a.key) + "=" + std::to_string(a.minValue + 1) + "; " + b.key + " = " + std::to_string(b.minValue);
    const console::Outcome outcome = console::run(line, settings);
    BOOST_TEST_REQUIRE(outcome.messages.size() == 2u);
    BOOST_TEST(outcome.messages[0].ok);
    BOOST_TEST(outcome.messages[1].ok);
    BOOST_TEST(starts_with(outcome.messages[0].text, std::string(a.key) + " = " + std::to_string(a.minValue + 1)));
    // In the settings and in the running game, as a change in the menu
    BOOST_TEST(settings.get(reg::keyOf(a)) == a.minValue + 1);
    BOOST_TEST(reg::value(reg::keyOf(a)) == a.minValue + 1);
    BOOST_TEST(settings.get(reg::keyOf(b)) == b.minValue);
    BOOST_TEST(reg::value(reg::keyOf(b)) == b.minValue);
    BOOST_TEST(outcome.settingsChanged == (a.defaultValue != a.minValue + 1 || b.defaultValue != b.minValue));
}

BOOST_AUTO_TEST_CASE(ValuesAreClampedToTheStages)
{
    const KeepRegister keep;
    const reg::Entry& e = *getPlainStageSwitches().front();
    GraphicsModSettings settings;
    const console::Outcome outcome = console::run(std::string(e.key) + "=" + std::to_string(e.maxValue + 7), settings);
    BOOST_TEST_REQUIRE(outcome.messages.size() == 1u);
    BOOST_TEST(outcome.messages[0].ok);
    BOOST_TEST(contains(outcome.messages[0].text, std::to_string(e.maxValue + 7) + " is out of "
                                                    + std::to_string(e.minValue) + ".." + std::to_string(e.maxValue)));
    BOOST_TEST(settings.get(reg::keyOf(e)) == e.maxValue);
    BOOST_TEST(reg::value(reg::keyOf(e)) == e.maxValue);
}

BOOST_AUTO_TEST_CASE(ErrorsChangeNothing)
{
    const KeepRegister keep;
    const reg::Entry& e = *getPlainStageSwitches().front();
    GraphicsModSettings settings;
    const int before = reg::value(reg::keyOf(e));
    const console::Outcome outcome =
      console::run("no_such_switch=1 " + std::string(e.key) + "=many; =2 hd_package=x", settings);
    BOOST_TEST_REQUIRE(outcome.messages.size() == 4u);
    for(const console::Message& message : outcome.messages)
        BOOST_TEST(!message.ok, message.text);
    BOOST_TEST(starts_with(outcome.messages[0].text, "Unknown key no_such_switch"));
    BOOST_TEST(outcome.messages[1].text == std::string(e.key) + ": many is no number");
    BOOST_TEST(outcome.messages[2].text == "Expected key=value: =2");
    BOOST_TEST(outcome.messages[3].text == "hd_package is no switch, set it in the settings file");
    BOOST_TEST(!outcome.settingsChanged);
    BOOST_TEST(reg::value(reg::keyOf(e)) == before);
}

BOOST_AUTO_TEST_CASE(PrototypeWithoutMenuItemIsSet)
{
    const KeepRegister keep;
    const reg::Entry* e = findPrototype();
    if(!e)
        return; // No prototype at the moment
    GraphicsModSettings settings;
    const int value = e->defaultValue == e->minValue ? e->maxValue : e->minValue;
    const console::Outcome outcome = console::run(std::string(e->key) + "=" + std::to_string(value), settings);
    BOOST_TEST_REQUIRE(outcome.messages.size() == 1u);
    BOOST_TEST(outcome.messages[0].ok);
    // Loading the settings file keeps it: no note about the menu
    BOOST_TEST(!contains(outcome.messages[0].text, "next start"), outcome.messages[0].text);
    BOOST_TEST(settings.get(reg::keyOf(*e)) == value);
    BOOST_TEST(outcome.settingsChanged);
    GraphicsModSettings loaded = settings;
    graphicsMod::menu::toItems(loaded);
    BOOST_TEST(loaded.get(reg::keyOf(*e)) == value);
}

BOOST_AUTO_TEST_CASE(ValueTheMenuSetsBackIsNoted)
{
    const KeepRegister keep;
    // A row of an item and a value of it that loading the settings file changes
    for(const graphicsMod::menu::Item& item : graphicsMod::menu::getItems())
    {
        for(const reg::Key key : item.keys)
        {
            const reg::Entry& e = reg::entry(key);
            if(!e.saved)
                continue;
            for(int value = e.minValue; value <= e.maxValue; value++)
            {
                GraphicsModSettings probe;
                probe.set(key, value);
                graphicsMod::menu::toItems(probe);
                if(probe.get(key) == value)
                    continue;
                GraphicsModSettings settings;
                const console::Outcome outcome =
                  console::run(std::string(e.key) + "=" + std::to_string(value), settings);
                BOOST_TEST_REQUIRE(outcome.messages.size() == 1u);
                BOOST_TEST(outcome.messages[0].ok);
                BOOST_TEST(contains(outcome.messages[0].text, "the menu item " + graphicsMod::menu::getLabel(item)
                                                                + " sets it to " + std::to_string(probe.get(key))
                                                                + " at the next start"),
                           outcome.messages[0].text);
                return;
            }
        }
    }
    BOOST_TEST_FAIL("no value found that the menu sets back");
}

BOOST_AUTO_TEST_CASE(KeyAloneTellsItsValue)
{
    const reg::Entry& e = *getPlainStageSwitches().front();
    GraphicsModSettings settings;
    const console::Outcome outcome = console::run(e.key, settings);
    BOOST_TEST_REQUIRE(outcome.messages.size() == 1u);
    BOOST_TEST(outcome.messages[0].ok);
    BOOST_TEST(outcome.messages[0].text == console::describe(e.key));
    BOOST_TEST(starts_with(outcome.messages[0].text, std::string(e.key) + " = "
                                                       + std::to_string(reg::value(reg::keyOf(e))) + " ("
                                                       + std::to_string(e.minValue) + ".." + std::to_string(e.maxValue)
                                                       + ", default " + std::to_string(e.defaultValue) + "): "));
    BOOST_TEST(!outcome.settingsChanged);
}

BOOST_AUTO_TEST_CASE(CompletionStepsThroughTheMatchingKeys)
{
    const std::string key = getPlainStageSwitches().front()->key;
    const std::string part = key.substr(0, 3);
    const std::vector<std::string> matches = console::findKeys(part);
    BOOST_TEST_REQUIRE(!matches.empty());
    for(const std::string& match : matches)
        BOOST_TEST(contains(match, part));
    // Keys starting with the part first
    BOOST_TEST(starts_with(matches.front(), part));
    BOOST_TEST(console::complete("x=1 " + part, 0).line == "x=1 " + matches[0] + "=");
    BOOST_TEST(console::complete("x=1 " + part, static_cast<unsigned>(matches.size())).line
               == "x=1 " + matches[0] + "=");
    if(matches.size() > 1u)
        BOOST_TEST(console::complete(part, 1).line == matches[1] + "=");
    // A value is no key, nor is the text after "key ="
    BOOST_TEST(console::complete(key + "=1", 0).line == key + "=1");
    BOOST_TEST(console::complete(key + " = ", 0).line == key + " = ");
    BOOST_TEST(console::complete("zzzz_no_key", 0).matches.empty());
    BOOST_TEST(console::complete("zzzz_no_key", 0).line == "zzzz_no_key");
    BOOST_TEST(console::hint(key + "=") == console::describe(key));
}

BOOST_AUTO_TEST_CASE(HistoryUpAndDown)
{
    console::History history(2);
    BOOST_TEST(history.older("typed") == "typed");
    history.add("a=1");
    history.add("b=2");
    history.add("b=2");
    history.add("");
    history.add("c=3");
    // At most two, the oldest dropped, no doubles
    BOOST_TEST(history.getLines() == (std::vector<std::string>{"b=2", "c=3"}), boost::test_tools::per_element());
    BOOST_TEST(history.older("typed") == "c=3");
    BOOST_TEST(history.older("c=3") == "b=2");
    BOOST_TEST(history.older("b=2") == "b=2");
    BOOST_TEST(history.newer("b=2") == "c=3");
    BOOST_TEST(history.newer("c=3") == "typed");
    BOOST_TEST(history.newer("typed") == "typed");
}

BOOST_AUTO_TEST_CASE(HistoryDownOnFreshLineRecallsNewest)
{
    console::History history;
    BOOST_TEST(history.newer("") == "");
    history.add("a=1");
    history.add("b=2");
    BOOST_TEST(history.newer("") == "b=2");
    BOOST_TEST(history.older("b=2") == "a=1");
    BOOST_TEST(history.newer("a=1") == "b=2");
    // Back at the end the typed line is given back
    BOOST_TEST(history.newer("b=2") == "");
    // A line being typed is kept, not replaced
    BOOST_TEST(history.newer("typed") == "typed");
}

BOOST_AUTO_TEST_CASE(HistoryKeptInFile)
{
    const boost::filesystem::path file = boost::filesystem::temp_directory_path() / boost::filesystem::unique_path();
    console::History history(2);
    history.add("a=1");
    history.add("b=2");
    BOOST_TEST_REQUIRE(history.save(file));
    console::History loaded(2);
    BOOST_TEST_REQUIRE(loaded.load(file));
    BOOST_TEST(loaded.getLines() == history.getLines(), boost::test_tools::per_element());
    BOOST_TEST(loaded.older("") == "b=2");
    // Only the newest lines fit a smaller history
    console::History small(1);
    BOOST_TEST_REQUIRE(small.load(file));
    BOOST_TEST(small.getLines() == (std::vector<std::string>{"b=2"}), boost::test_tools::per_element());
    boost::filesystem::remove(file);
    // Missing or unwritable files are reported and change nothing
    BOOST_TEST(!loaded.load(file));
    BOOST_TEST(loaded.getLines().size() == 2u);
    BOOST_TEST(!loaded.save(boost::filesystem::temp_directory_path() / "no_such_dir" / "x"));
}

BOOST_AUTO_TEST_SUITE_END()
