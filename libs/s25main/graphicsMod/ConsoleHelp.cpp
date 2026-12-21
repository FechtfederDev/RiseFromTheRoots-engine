// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ConsoleHelp.h"
#include "FactorySettings.h"
#include "GraphicsModMenu.h"
#include "Register.h"
#include "helpers/containerUtils.h"
#include "helpers/format.hpp"
#include <boost/algorithm/string/case_conv.hpp>
#include <array>
#include <mygettext/mygettext.h>
#include <utility>

namespace graphicsMod::consoleHelp {

namespace {
    using switchConsole::Message;
    using switchConsole::Style;

    /// The commands with what they do, the keys and values to fill in in angle brackets
    constexpr std::array COMMANDS{
      gettext_noop("reset graphics: all graphics back to the factory settings, asks first"),
      gettext_noop("help: all commands and keys"),
      gettext_noop("help <word>: the keys with this word in their name or description"),
      gettext_noop("help <key>: what the key does, its range and its factory setting"),
      gettext_noop("<key>=<value>: sets the value at once and saves it, several separated by blanks"),
      gettext_noop("<key>: shows the value"),
      gettext_noop("reset <key>: one value back to its factory setting"),
    };

    Message makeMessage(const Style style, std::string text)
    {
        Message message;
        message.ok = true;
        message.style = style;
        message.text = std::move(text);
        return message;
    }

    /// A key the player can set: not the parameters and the fixed behaviour, which have no setting
    bool isShown(const reg::Entry& e) { return e.art != reg::Art::Internal && e.art != reg::Art::Fixed; }

    std::string translate(const char* text) { return *text ? std::string(_(text)) : std::string(); }

    bool contains(const std::string& text, const std::string& lowerWord)
    {
        return boost::algorithm::to_lower_copy(text).find(lowerWord) != std::string::npos;
    }

    bool matches(const reg::Entry& e, const std::string& lowerWord)
    {
        for(const char* text : {e.key, e.group, e.subgroup, e.menuItem, e.text})
        {
            if(contains(text, lowerWord) || (text != e.key && contains(translate(text), lowerWord)))
                return true;
        }
        return false;
    }

    std::string getHeading(const reg::Entry& e)
    {
        const std::string group = menu::getGroupName(e.group);
        return *e.subgroup ? group + ": " + translate(e.subgroup) : group;
    }

    std::string getLine(const reg::Entry& e)
    {
        const int value = switchConsole::getShownValue(reg::keyOf(e));
        const int factoryValue = factorySettings::getValue(reg::keyOf(e));
        std::string line = helpers::format("%1% = %2% (%3%..%4%)", e.key, value, e.minValue, e.maxValue);
        if(value != factoryValue)
            line += helpers::format(_(", factory setting %1%"), factoryValue);
        return line + "  " + translate(*e.menuItem ? e.menuItem : e.text);
    }
} // namespace

std::vector<Message> getCommands()
{
    std::string lines;
    for(const char* command : COMMANDS)
        lines += (lines.empty() ? "" : "\n") + std::string(_(command));
    return {makeMessage(Style::Heading, _("Commands")), makeMessage(Style::Entry, std::move(lines))};
}

std::vector<Message> getKeys(const std::string& word)
{
    const std::string lowerWord = boost::algorithm::to_lower_copy(word);
    // The groups in the order of the menu, their headings in the order of the register. The lines of a heading are one
    // message: the output wraps its lines anew for every message.
    std::vector<std::pair<std::string, std::string>> blocks;
    for(const std::string& group : menu::getGroups())
    {
        for(const reg::Entry& e : reg::ENTRIES)
        {
            if(group != e.group || !isShown(e) || !matches(e, lowerWord))
                continue;
            const std::string heading = getHeading(e);
            const auto it = helpers::findIf(blocks, [&heading](const auto& block) { return block.first == heading; });
            if(it == blocks.end())
                blocks.emplace_back(heading, getLine(e));
            else
                it->second += "\n" + getLine(e);
        }
    }
    std::vector<Message> messages;
    for(auto& [heading, lines] : blocks)
    {
        messages.push_back(makeMessage(Style::Heading, heading));
        messages.push_back(makeMessage(Style::Entry, std::move(lines)));
    }
    return messages;
}

std::vector<Message> getDetails(const std::string& key)
{
    const reg::Entry& e = *reg::find(key);
    std::vector<Message> messages{makeMessage(Style::Heading, key), makeMessage(Style::Entry, translate(e.text))};
    messages.push_back(
      makeMessage(Style::Entry, helpers::format(_("Value now %1%, range %2%..%3%, factory setting %4%"),
                                                switchConsole::getShownValue(reg::keyOf(e)), e.minValue, e.maxValue,
                                                factorySettings::getValue(reg::keyOf(e)))));
    std::string related;
    for(const reg::Entry& other : reg::ENTRIES)
    {
        if(isShown(other) && std::string(other.key).rfind(key + "_", 0) == 0)
            related += (related.empty() ? "" : ", ") + std::string(other.key);
    }
    if(!related.empty())
        messages.push_back(makeMessage(Style::Entry, helpers::format(_("See also: %1%"), related)));
    return messages;
}

} // namespace graphicsMod::consoleHelp
