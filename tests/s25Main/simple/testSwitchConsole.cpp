// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/FactorySettings.h"
#include "graphicsMod/GraphicsModMenu.h"
#include "graphicsMod/GraphicsModSettings.h"
#include "graphicsMod/GraphicsModSwitches.h"
#include "graphicsMod/RiverFlow.h"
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
namespace factory = graphicsMod::factorySettings;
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

/// All messages, each on a new line
std::string join(const console::Outcome& outcome)
{
    std::string text = "\n";
    for(const console::Message& message : outcome.messages)
        text += message.text + "\n";
    return text;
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

BOOST_AUTO_TEST_CASE(ValuesOutOfTheRangeChangeNothing)
{
    const KeepRegister keep;
    const reg::Entry& e = *getPlainStageSwitches().front();
    GraphicsModSettings settings;
    const int savedBefore = settings.get(reg::keyOf(e));
    const int valueBefore = reg::value(reg::keyOf(e));
    for(const int value : {e.maxValue + 7, e.minValue - 1})
    {
        const console::Outcome outcome = console::run(std::string(e.key) + "=" + std::to_string(value), settings);
        BOOST_TEST_REQUIRE(outcome.messages.size() == 1u);
        BOOST_TEST(!outcome.messages[0].ok);
        BOOST_TEST(contains(outcome.messages[0].text, std::to_string(value) + " is out of " + std::to_string(e.minValue)
                                                        + ".." + std::to_string(e.maxValue)));
        BOOST_TEST(!outcome.settingsChanged);
        BOOST_TEST(settings.get(reg::keyOf(e)) == savedBefore);
        BOOST_TEST(reg::value(reg::keyOf(e)) == valueBefore);
    }
}

BOOST_AUTO_TEST_CASE(ValueAfterABlankIsSetToo)
{
    const KeepRegister keep;
    const auto switches = getPlainStageSwitches();
    const reg::Entry& a = *switches[0];
    const reg::Entry& b = *switches[1];
    GraphicsModSettings settings;
    const console::Outcome outcome =
      console::run(std::string(a.key) + " " + std::to_string(a.maxValue) + " " + b.key, settings);
    // The second key alone tells its value
    BOOST_TEST_REQUIRE(outcome.messages.size() == 2u);
    BOOST_TEST(settings.get(reg::keyOf(a)) == a.maxValue);
    BOOST_TEST(outcome.messages[1].text == console::describe(b.key));
    BOOST_TEST(console::run(std::string(a.key) + " many", settings).messages[0].text
               == std::string(a.key) + ": many is no number");
    BOOST_TEST(console::run("no_such_switch 1", settings).messages.size() == 1u);
}

BOOST_AUTO_TEST_CASE(UnknownKeyTellsTheSimilarOnes)
{
    BOOST_TEST(console::findSimilarKeys("watr_toxic").front() == "water_toxic");
    BOOST_TEST(console::findSimilarKeys("water_toxci").front() == "water_toxic");
    BOOST_TEST(console::findSimilarKeys("zzzz").empty());
    BOOST_TEST(console::findSimilarKeys("water").size() == 3u);
    GraphicsModSettings settings;
    const console::Outcome outcome = console::run("watr_toxic=1", settings);
    BOOST_TEST(!outcome.messages[0].ok);
    BOOST_TEST(starts_with(outcome.messages[0].text, "Unknown key watr_toxic, meant water_toxic"));
}

BOOST_AUTO_TEST_CASE(HelpListsTheCommandsAndEveryKeyAPlayerCanSet)
{
    GraphicsModSettings settings;
    const console::Outcome outcome = console::run("help", settings);
    BOOST_TEST(outcome.isHelp);
    BOOST_TEST(!outcome.settingsChanged);
    BOOST_TEST_REQUIRE(outcome.messages.size() > 2u);
    // The way back to the factory settings first
    BOOST_TEST((outcome.messages[0].style == console::Style::Heading));
    BOOST_TEST(starts_with(outcome.messages[1].text, "reset graphics: "));
    const std::string text = join(outcome);
    for(const reg::Entry& e : reg::ENTRIES)
    {
        const std::string line = "\n" + std::string(e.key) + " = "
                                 + std::to_string(console::getShownValue(reg::keyOf(e))) + " ("
                                 + std::to_string(e.minValue) + ".." + std::to_string(e.maxValue) + ")";
        const bool isParameter = e.art == reg::Art::Internal || e.art == reg::Art::Fixed;
        BOOST_TEST(contains(text, line) == !isParameter, e.key);
    }
}

BOOST_AUTO_TEST_CASE(HelpWithAWordFiltersAndWithAKeyDescribes)
{
    GraphicsModSettings settings;
    const std::string shadows = join(console::run("help SHADOW", settings));
    BOOST_TEST(contains(shadows, "\ncast_shadow_strength = "));
    BOOST_TEST(!contains(shadows, "\nwater_toxic = "));
    BOOST_TEST(!contains(shadows, "\nCommands\n"));

    const reg::Entry& e = *reg::find("water_toxic");
    const console::Outcome details = console::run("help water_toxic", settings);
    const std::string text = join(details);
    BOOST_TEST(contains(text, "\n" + std::string(e.text)));
    BOOST_TEST(contains(text, "Value now " + std::to_string(reg::value(reg::Key::water_toxic)) + ", range "
                                + std::to_string(e.minValue) + ".." + std::to_string(e.maxValue) + ", factory setting "
                                + std::to_string(factory::getValue(reg::Key::water_toxic))));

    const console::Outcome nothing = console::run("help zzzz", settings);
    BOOST_TEST_REQUIRE(nothing.messages.size() == 1u);
    BOOST_TEST(!nothing.messages[0].ok);
}

BOOST_AUTO_TEST_CASE(ResetOfAKeyGivesItsFactorySetting)
{
    const KeepRegister keep;
    const reg::Entry& e = *getPlainStageSwitches().front();
    const reg::Key key = reg::keyOf(e);
    GraphicsModSettings settings;
    const int factoryValue = factory::getValue(key);
    console::run(std::string(e.key) + "=" + std::to_string(factoryValue == e.maxValue ? e.minValue : e.maxValue),
                 settings);
    BOOST_TEST_REQUIRE(settings.get(key) != factoryValue);
    const console::Outcome outcome = console::run("reset " + std::string(e.key), settings);
    BOOST_TEST(outcome.settingsChanged);
    BOOST_TEST(settings.get(key) == factoryValue);
    BOOST_TEST(reg::value(key) == factoryValue);
    // Without a key or with an unknown one nothing changes
    for(const std::string line : {"reset", "reset zzzz"})
    {
        const console::Outcome error = console::run(line, settings);
        BOOST_TEST_REQUIRE(error.messages.size() == 1u);
        BOOST_TEST(!error.messages[0].ok);
        BOOST_TEST(!error.settingsChanged);
        BOOST_TEST(!error.asksToRestore);
    }
}

BOOST_AUTO_TEST_CASE(ResetOfTheGraphicsAsksFirstAndLeavesTheRest)
{
    const KeepRegister keep;
    GraphicsModSettings settings;
    console::Session session;
    // From the factory settings to three changed values of the graphics and some that are none
    factory::restoreGraphics(settings);
    BOOST_TEST_REQUIRE(factory::getNumChanged(settings) == 0u);
    // No view for the development
    BOOST_TEST(!graphicsMod::riverFlow::isViewOn());
    BOOST_TEST(!session.enter("reset graphics", settings).asksToRestore);
    BOOST_TEST(!session.isAsking());
    const auto change = [&settings](const reg::Key key) {
        const reg::Entry& e = reg::entry(key);
        const int value = factory::getValue(key) == e.maxValue ? e.minValue : e.maxValue;
        BOOST_TEST_REQUIRE(console::run(std::string(e.key) + "=" + std::to_string(value), settings).messages[0].ok);
        return value;
    };
    const std::vector<reg::Key> graphics{reg::Key::water_toxic, reg::Key::cast_shadow_strength,
                                         reg::Key::wall_light_percent};
    std::vector<int> changedValues;
    for(const reg::Key key : graphics)
        changedValues.push_back(change(key));
    const std::vector<reg::Key> others{reg::Key::ui_theme, reg::Key::far_view, reg::Key::power_saving};
    std::vector<int> otherValues;
    for(const reg::Key key : others)
        otherValues.push_back(change(key));
    settings.hdPackageId = "set";
    settings.isTexturePackOn = true;
    settings.texturePacks[0] = "pack";
    settings.hdKey = KeyType::F1;
    settings.devMenu = true;
    BOOST_TEST(factory::getNumChanged(settings) == graphics.size());

    // Every other answer cancels, also one that would be a command
    for(const std::string answer : {"", "no", "water_toxic=1", "reset graphics"})
    {
        const console::Outcome question = session.enter("reset graphics", settings);
        BOOST_TEST(question.asksToRestore);
        BOOST_TEST(starts_with(question.messages[0].text, "3 values"));
        BOOST_TEST(session.isAsking());
        BOOST_TEST(!session.enter(answer, settings).settingsChanged);
        BOOST_TEST(!session.isAsking());
        for(unsigned i = 0; i < graphics.size(); i++)
            BOOST_TEST(settings.get(graphics[i]) == changedValues[i]);
    }

    for(const std::string answer : {"yes", "Ja"})
    {
        change(graphics[0]);
        BOOST_TEST(session.enter("reset all", settings).asksToRestore);
        BOOST_TEST(session.enter(answer, settings).settingsChanged);
        BOOST_TEST(factory::getNumChanged(settings) == 0u);
        for(const reg::Key key : graphics)
        {
            BOOST_TEST(settings.get(key) == factory::getValue(key));
            BOOST_TEST(reg::value(key) == factory::getValue(key));
        }
    }
    for(unsigned i = 0; i < others.size(); i++)
    {
        BOOST_TEST(settings.get(others[i]) == otherValues[i]);
        BOOST_TEST(reg::value(others[i]) == otherValues[i]);
    }
    BOOST_TEST(settings.hdPackageId == "set");
    BOOST_TEST(settings.isTexturePackOn);
    BOOST_TEST(settings.texturePacks[0] == "pack");
    BOOST_TEST((settings.hdKey == KeyType::F1));
    BOOST_TEST(settings.devMenu);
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
    BOOST_TEST(starts_with(outcome.messages[0].text,
                           std::string(e.key) + " = " + std::to_string(reg::value(reg::keyOf(e))) + " ("
                             + std::to_string(e.minValue) + ".." + std::to_string(e.maxValue) + ", factory setting "
                             + std::to_string(factory::getValue(reg::keyOf(e))) + "): "));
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
    // The commands before the keys, the key after a command without a value
    BOOST_TEST(console::complete("he", 0).line == "help");
    BOOST_TEST(console::complete("reset gr", 0).line == "reset graphics");
    BOOST_TEST(console::complete("help " + key, 0).line == "help " + key);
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
