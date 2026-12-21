// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "SwitchConsole.h"
#include "GraphicsModMenu.h"
#include "GraphicsModSettings.h"
#include "GraphicsModSwitches.h"
#include "helpers/containerUtils.h"
#include "helpers/format.hpp"
#include <boost/algorithm/string/predicate.hpp>
#include <boost/nowide/fstream.hpp>
#include <charconv>
#include <mygettext/mygettext.h>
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
        const int clamped = e.clamp(value);
        const unsigned before = switches::getCurrent(sw, settings);
        const int savedBefore = settings.get(sw.regKey);
        switches::set(sw, settings, static_cast<unsigned>(clamped));
        settingsChanged = settingsChanged || (sw.isSaved() && settings.get(sw.regKey) != savedBefore);

        std::string text = before == switches::getCurrent(sw, settings) ?
                             helpers::format(_("%1% = %2% (unchanged)"), sw.key, clamped) :
                             helpers::format(_("%1% = %2% (was %3%)"), sw.key, clamped, before);
        std::vector<std::string> notes = getNotes(sw, settings);
        if(clamped != value)
        {
            notes.insert(notes.begin(), helpers::format(_("%1% is out of %2%..%3%"), value, e.minValue, e.maxValue));
        }
        for(const std::string& note : notes)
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
            const std::vector<std::string> matches = findKeys(key);
            if(matches.empty())
                return makeMessage(false, helpers::format(_("Unknown key %1%"), key));
            return makeMessage(false, helpers::format(_("Unknown key %1%, meant %2%?"), key, matches.front()));
        }
        if(equals == std::string::npos)
            return makeMessage(true, describe(key));
        return setSwitch(*sw, word.substr(equals + 1), settings, settingsChanged);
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

Outcome run(const std::string& line, GraphicsModSettings& settings)
{
    Outcome outcome;
    for(const std::string& word : splitWords(line))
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
    completion.matches = findKeys(word);
    if(!completion.matches.empty())
        completion.line = line.substr(0, start) + completion.matches[n % completion.matches.size()] + "=";
    return completion;
}

std::string describe(const std::string& key)
{
    const switches::Switch* sw = switches::find(key);
    if(!sw)
        return {};
    const reg::Entry& e = sw->getEntry();
    return helpers::format(_("%1% = %2% (%3%..%4%, default %5%): %6%"), key,
                           static_cast<int>(switches::getByKey(key).value_or(0)), e.minValue, e.maxValue,
                           e.defaultValue, _(e.text));
}

std::string hint(const std::string& line)
{
    const std::size_t start = lastWordStart(line);
    if(start == line.size())
        return _("key=value, several separated by blanks. Tab: complete, up/down: earlier lines");
    const std::string key = keyOfWord(line.substr(start));
    if(switches::find(key))
        return describe(key);
    const std::vector<std::string> matches = findKeys(key);
    if(matches.empty())
        return helpers::format(_("No key contains %1%"), key);
    if(matches.size() == 1u)
        return describe(matches.front());
    constexpr std::size_t maxShown = 8;
    std::string shown;
    for(std::size_t i = 0; i < matches.size() && i < maxShown; i++)
        shown += (i ? ", " : "") + matches[i];
    if(matches.size() > maxShown)
        shown += ", ...";
    return helpers::format(_("%1% keys: %2%"), matches.size(), shown);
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
