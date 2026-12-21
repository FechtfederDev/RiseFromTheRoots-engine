// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "SwitchConsole.h"
#include "ConsoleHelp.h"
#include "FactorySettings.h"
#include "GraphicsModMenu.h"
#include "GraphicsModSettings.h"
#include "GraphicsModSwitches.h"
#include "NewLook.h"
#include "helpers/containerUtils.h"
#include "helpers/format.hpp"
#include <boost/algorithm/string/predicate.hpp>
#include <boost/nowide/fstream.hpp>
#include <algorithm>
#include <array>
#include <charconv>
#include <mygettext/mygettext.h>
#include <numeric>
#include <system_error>
#include <utility>

namespace graphicsMod::switchConsole {

namespace {
    Message makeMessage(const bool ok, std::string text)
    {
        Message message;
        message.ok = ok;
        message.text = std::move(text);
        return message;
    }

    constexpr const char* HELP = "help";
    constexpr const char* RESET = "reset";
    /// What "reset" restores besides a single key
    constexpr std::array RESET_TARGETS{"graphics", "all"};
    /// Answers that confirm a question, in every language of the game
    constexpr std::array CONFIRMATIONS{"yes", "ja"};

    template<std::size_t N>
    bool isOneOf(const std::array<const char*, N>& words, const std::string& word)
    {
        return std::any_of(words.begin(), words.end(),
                           [&word](const char* w) { return boost::algorithm::iequals(word, w); });
    }

    bool isCommand(const std::string& word)
    {
        return boost::algorithm::iequals(word, HELP) || boost::algorithm::iequals(word, RESET);
    }

    /// Separators of the words of a line
    bool isSeparator(const char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == ';' || c == ','; }

    /// Start of the last word of the line
    std::size_t lastWordStart(const std::string& line)
    {
        std::size_t start = line.size();
        while(start > 0 && !isSeparator(line[start - 1]))
            --start;
        return start;
    }

    std::string join(const std::vector<std::string>& words)
    {
        std::string joined;
        for(const std::string& word : words)
            joined += (joined.empty() ? "" : ", ") + word;
        return joined;
    }

    bool hasValue(const std::string& word) { return word.find('=') != std::string::npos; }
    std::string keyOfWord(const std::string& word) { return word.substr(0, word.find('=')); }

    /// Whole number of the text, nothing else in it
    bool parseNumber(const std::string& text, int& value)
    {
        const char* begin = text.data();
        const char* end = begin + text.size();
        if(begin != end && *begin == '+')
            ++begin;
        const auto result = std::from_chars(begin, end, value);
        return begin != end && result.ec == std::errc() && result.ptr == end;
    }

    /// What else the user should know about the switch after setting it, empty if nothing
    std::vector<std::string> getNotes(const switches::Switch& sw, const GraphicsModSettings& settings)
    {
        std::vector<std::string> notes;
        if(!sw.isSaved())
        {
            notes.push_back(_("not saved, acts until the program ends"));
        } else
        {
            // The items of the menu get their stages when the settings file is loaded: a value one of them sets
            // differently does not last
            GraphicsModSettings loaded = settings;
            menu::toItems(loaded);
            if(loaded.get(sw.regKey) != settings.get(sw.regKey))
            {
                const menu::Item* item = menu::findItem(sw.regKey);
                notes.push_back(helpers::format(_("the menu item %1% sets it to %2% at the next start"),
                                                item ? menu::getLabel(*item) : std::string(sw.key),
                                                loaded.get(sw.regKey)));
            }
        }
        if(!switches::isAvailable(sw))
            notes.push_back(_("nothing is loaded it acts on"));
        if(reg::isFailed(sw.regKey))
            notes.push_back(helpers::format(_("draws as the original: %1%"), reg::getError(sw.regKey)));
        return notes;
    }

    Message setSwitch(const switches::Switch& sw, const std::string& valueText, GraphicsModSettings& settings,
                      bool& settingsChanged)
    {
        int value = 0;
        if(!parseNumber(valueText, value))
            return makeMessage(false, helpers::format(_("%1%: %2% is no number"), sw.key, valueText));
        const reg::Entry& e = sw.getEntry();
        if(value != e.clamp(value))
        {
            return makeMessage(false, helpers::format(_("%1%: %2% is out of %3%..%4%, nothing changed"), sw.key, value,
                                                      e.minValue, e.maxValue));
        }
        const int before = getShownValue(sw.regKey);
        const int savedBefore = settings.get(sw.regKey);
        if(sw.regKey == reg::Key::new_look)
            newLook::choose(settings, value != 0);
        else
            switches::set(sw, settings, static_cast<unsigned>(value));
        settingsChanged = settingsChanged || (sw.isSaved() && settings.get(sw.regKey) != savedBefore);

        std::string text = before == getShownValue(sw.regKey) ?
                             helpers::format(_("%1% = %2% (unchanged)"), sw.key, value) :
                             helpers::format(_("%1% = %2% (was %3%)"), sw.key, value, before);
        for(const std::string& note : getNotes(sw, settings))
            text += "; " + note;
        return makeMessage(true, text);
    }

    Message runWord(const std::string& word, GraphicsModSettings& settings, bool& settingsChanged)
    {
        const std::size_t equals = word.find('=');
        const std::string key = word.substr(0, equals);
        if(key.empty())
            return makeMessage(false, helpers::format(_("Expected key=value: %1%"), word));
        const switches::Switch* sw = switches::find(key);
        if(!sw)
        {
            if(helpers::contains(switches::getOtherKeys(), key))
                return makeMessage(false, helpers::format(_("%1% is no switch, set it in the settings file"), key));
            const std::vector<std::string> similar = findSimilarKeys(key);
            if(similar.empty())
                return makeMessage(false, helpers::format(_("Unknown key %1%"), key));
            return makeMessage(false, helpers::format(_("Unknown key %1%, meant %2%?"), key, join(similar)));
        }
        if(equals == std::string::npos)
            return makeMessage(true, describe(key));
        return setSwitch(*sw, word.substr(equals + 1), settings, settingsChanged);
    }

    /// "key value" is "key=value": the next word is the value of a key if it is no key itself, a number always is
    std::vector<std::string> joinValues(const std::vector<std::string>& words)
    {
        std::vector<std::string> joined;
        for(std::size_t i = 0; i < words.size(); i++)
        {
            joined.push_back(words[i]);
            if(hasValue(words[i]) || i + 1 == words.size() || hasValue(words[i + 1]))
                continue;
            int number = 0;
            if(parseNumber(words[i + 1], number) || (switches::find(words[i]) && !switches::find(words[i + 1])))
                joined.back() += "=" + words[++i];
        }
        return joined;
    }

    /// "help", "help <key>" or "help <words>"
    Outcome runHelp(const std::vector<std::string>& words)
    {
        Outcome outcome;
        outcome.isHelp = true;
        if(words.size() == 2u && switches::find(words[1]))
        {
            outcome.messages = consoleHelp::getDetails(words[1]);
            return outcome;
        }
        std::string text;
        for(std::size_t i = 1; i < words.size(); i++)
            text += (i > 1 ? " " : "") + words[i];
        if(text.empty())
            outcome.messages = consoleHelp::getCommands();
        const std::vector<Message> keys = consoleHelp::getKeys(text);
        outcome.messages.insert(outcome.messages.end(), keys.begin(), keys.end());
        if(keys.empty())
            outcome.messages.push_back(makeMessage(false, helpers::format(_("No key has %1%"), text)));
        return outcome;
    }

    /// "reset graphics" or "reset <key> ..."
    Outcome runReset(const std::vector<std::string>& words, GraphicsModSettings& settings)
    {
        Outcome outcome;
        if(words.size() == 2u && isOneOf(RESET_TARGETS, words[1]))
        {
            const unsigned numChanged = factorySettings::getNumChanged(settings);
            outcome.asksToRestore = numChanged > 0;
            outcome.messages.push_back(makeMessage(
              true, numChanged > 0 ? helpers::format(_("%1% values of the graphics differ from the factory settings. "
                                                       "Type yes to reset them, anything else cancels."),
                                                     numChanged) :
                                     std::string(_("The graphics have their factory settings already."))));
            return outcome;
        }
        if(words.size() == 1u)
            outcome.messages.push_back(makeMessage(false, _("Expected reset graphics or reset <key>")));
        for(std::size_t i = 1; i < words.size(); i++)
        {
            const switches::Switch* sw = switches::find(words[i]);
            // An unknown key is told as without the command
            const std::string value = sw ? "=" + std::to_string(factorySettings::getValue(sw->regKey)) : "";
            outcome.messages.push_back(runWord(words[i] + value, settings, outcome.settingsChanged));
        }
        return outcome;
    }

    /// Number of letters to change, insert or leave out to make one word from the other (Levenshtein)
    unsigned getDistance(const std::string& a, const std::string& b)
    {
        std::vector<unsigned> row(b.size() + 1);
        std::iota(row.begin(), row.end(), 0u);
        for(const char letter : a)
        {
            unsigned diagonal = row[0]++;
            for(std::size_t j = 0; j < b.size(); j++)
            {
                const unsigned replaced = diagonal + (letter == b[j] ? 0u : 1u);
                diagonal = row[j + 1];
                row[j + 1] = std::min({replaced, diagonal + 1, row[j] + 1});
            }
        }
        return row.back();
    }
} // namespace

std::vector<std::string> splitWords(const std::string& line)
{
    std::vector<std::string> words(1);
    for(std::size_t i = 0; i < line.size(); i++)
    {
        if(!isSeparator(line[i]))
        {
            words.back() += line[i];
            continue;
        }
        // Blanks before or after '=' belong to the word
        std::size_t next = i;
        while(next < line.size() && isSeparator(line[next]) && line[next] != ';' && line[next] != ',')
            ++next;
        const bool aroundEquals = (!words.back().empty() && words.back().back() == '=')
                                  || (next < line.size() && line[next] == '=' && !words.back().empty());
        if(aroundEquals && next > i)
        {
            i = next - 1;
            continue;
        }
        if(!words.back().empty())
            words.emplace_back();
    }
    if(words.back().empty())
        words.pop_back();
    return words;
}

Outcome Session::enter(const std::string& line, GraphicsModSettings& settings)
{
    if(!isAsking_)
    {
        Outcome outcome = run(line, settings);
        isAsking_ = outcome.asksToRestore;
        return outcome;
    }
    isAsking_ = false;
    Outcome outcome;
    const std::vector<std::string> words = splitWords(line);
    if(words.size() == 1u && isOneOf(CONFIRMATIONS, words.front()))
    {
        const unsigned numChanged = factorySettings::getNumChanged(settings);
        factorySettings::restoreGraphics(settings);
        outcome.settingsChanged = true;
        outcome.messages.push_back(
          makeMessage(true, helpers::format(_("%1% values reset to the factory settings."), numChanged)));
    } else
        outcome.messages.push_back(makeMessage(true, _("Cancelled, nothing changed.")));
    return outcome;
}

Outcome run(const std::string& line, GraphicsModSettings& settings)
{
    const std::vector<std::string> words = splitWords(line);
    if(!words.empty() && boost::algorithm::iequals(words.front(), HELP))
        return runHelp(words);
    if(!words.empty() && boost::algorithm::iequals(words.front(), RESET))
        return runReset(words, settings);
    Outcome outcome;
    for(const std::string& word : joinValues(words))
        outcome.messages.push_back(runWord(word, settings, outcome.settingsChanged));
    return outcome;
}

std::vector<std::string> findKeys(const std::string& part)
{
    std::vector<std::string> starting, containing;
    for(const reg::Entry& e : reg::ENTRIES)
    {
        const std::string key = e.key;
        if(boost::algorithm::starts_with(key, part))
            starting.push_back(key);
        else if(key.find(part) != std::string::npos)
            containing.push_back(key);
    }
    starting.insert(starting.end(), containing.begin(), containing.end());
    return starting;
}

std::vector<std::string> findSimilarKeys(const std::string& unknown)
{
    constexpr std::size_t maxKeys = 3;
    // One wrong letter in three is still the same word
    constexpr std::size_t lettersPerMistake = 3;
    std::vector<std::string> similar = findKeys(unknown);
    if(similar.empty())
    {
        std::vector<std::pair<std::size_t, std::string>> byDistance;
        for(const reg::Entry& e : reg::ENTRIES)
        {
            const std::size_t distance = getDistance(unknown, e.key);
            if(distance * lettersPerMistake <= unknown.size())
                byDistance.emplace_back(distance, e.key);
        }
        std::sort(byDistance.begin(), byDistance.end());
        for(const auto& [distance, key] : byDistance)
            similar.push_back(key);
    }
    if(similar.size() > maxKeys)
        similar.resize(maxKeys);
    return similar;
}

Completion complete(const std::string& line, const unsigned n)
{
    const std::size_t start = lastWordStart(line);
    const std::string word = line.substr(start);
    // After "key =" the value follows, no key
    std::size_t before = start;
    while(before > 0 && line[before - 1] == ' ')
        --before;
    if(word.find('=') != std::string::npos || (word.empty() && before > 0 && line[before - 1] == '='))
    {
        Completion unchanged;
        unchanged.line = line;
        return unchanged;
    }
    Completion completion;
    completion.line = line;
    const std::vector<std::string> wordsBefore = splitWords(line.substr(0, start));
    const bool isArgument = !wordsBefore.empty() && isCommand(wordsBefore.front());
    // The words of the commands come before the keys
    std::vector<std::string> commandWords;
    if(wordsBefore.empty())
        commandWords = {HELP, RESET};
    else if(wordsBefore.size() == 1u && boost::algorithm::iequals(wordsBefore.front(), RESET))
        commandWords.assign(RESET_TARGETS.begin(), RESET_TARGETS.end());
    for(const std::string& commandWord : commandWords)
    {
        if(!word.empty() && boost::algorithm::starts_with(commandWord, word))
            completion.matches.push_back(commandWord);
    }
    const std::size_t numCommandWords = completion.matches.size();
    const std::vector<std::string> keys = findKeys(word);
    completion.matches.insert(completion.matches.end(), keys.begin(), keys.end());
    if(!completion.matches.empty())
    {
        const std::size_t match = n % completion.matches.size();
        completion.line = line.substr(0, start) + completion.matches[match];
        if(!isArgument && match >= numCommandWords)
            completion.line += "=";
    }
    return completion;
}

std::string describe(const std::string& key)
{
    const switches::Switch* sw = switches::find(key);
    if(!sw)
        return {};
    const reg::Entry& e = sw->getEntry();
    return helpers::format(_("%1% = %2% (%3%..%4%, factory setting %5%): %6%"), key, getShownValue(sw->regKey),
                           e.minValue, e.maxValue, factorySettings::getValue(sw->regKey), _(e.text));
}

std::string hint(const std::string& line)
{
    const std::size_t start = lastWordStart(line);
    const std::string key = keyOfWord(line.substr(start));
    if(key.empty() || isCommand(key) || isOneOf(RESET_TARGETS, key))
        return _("help lists all commands. Tab: complete, up/down: earlier lines");
    if(switches::find(key))
        return describe(key);
    const std::vector<std::string> matches = findKeys(key);
    if(matches.empty())
        return helpers::format(_("No key contains %1%"), key);
    if(matches.size() == 1u)
        return describe(matches.front());
    constexpr std::size_t maxShown = 8;
    const std::vector<std::string> shown(matches.begin(), matches.begin() + std::min(matches.size(), maxShown));
    return helpers::format(_("%1% keys: %2%"), matches.size(),
                           join(shown) + (matches.size() > maxShown ? ", ..." : ""));
}

History::History(const unsigned maxSize) : maxSize_(maxSize) {}

void History::add(const std::string& line)
{
    if(!line.empty() && (lines_.empty() || lines_.back() != line))
    {
        lines_.push_back(line);
        if(lines_.size() > maxSize_)
            lines_.erase(lines_.begin());
    }
    pos_ = static_cast<unsigned>(lines_.size());
    draft_.clear();
}

std::string History::older(const std::string& current)
{
    if(lines_.empty())
        return current;
    if(pos_ >= lines_.size())
    {
        draft_ = current;
        pos_ = static_cast<unsigned>(lines_.size());
    }
    if(pos_ > 0)
        --pos_;
    return lines_[pos_];
}

std::string History::newer(const std::string& current)
{
    if(pos_ >= lines_.size())
    {
        if(lines_.empty() || !current.empty())
            return current;
        draft_ = current;
        pos_ = static_cast<unsigned>(lines_.size()) - 1;
        return lines_[pos_];
    }
    ++pos_;
    return pos_ == lines_.size() ? draft_ : lines_[pos_];
}

bool History::load(const boost::filesystem::path& file)
{
    boost::nowide::ifstream in(file);
    if(!in)
        return false;
    lines_.clear();
    std::string line;
    while(std::getline(in, line))
    {
        if(!line.empty() && line.back() == '\r')
            line.pop_back();
        if(!line.empty())
            lines_.push_back(line);
    }
    if(lines_.size() > maxSize_)
        lines_.erase(lines_.begin(), lines_.end() - maxSize_);
    pos_ = static_cast<unsigned>(lines_.size());
    draft_.clear();
    return true;
}

bool History::save(const boost::filesystem::path& file) const
{
    boost::nowide::ofstream out(file, std::ios::trunc);
    for(const std::string& line : lines_)
        out << line << '\n';
    return static_cast<bool>(out);
}

} // namespace graphicsMod::switchConsole
