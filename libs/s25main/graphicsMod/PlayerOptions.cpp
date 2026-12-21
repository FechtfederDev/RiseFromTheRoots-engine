// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PlayerOptions.h"
#include "GraphicsModSettings.h"
#include "GraphicsModSwitches.h"
#include "NewLook.h"
#include <mygettext/mygettext.h>

namespace graphicsMod::playerOptions {

namespace {
    using reg::Key;

    constexpr std::array<Option, NUM_OPTIONS> OPTIONS{{
      {Key::new_look, Section::Graphics, gettext_noop("Assets & shaders"),
       gettext_noop("The new graphics of the mod with light, shadows and water, and maps as pictures. Off: the "
                    "original graphics")},
      {Key::ui_theme, Section::Interface, gettext_noop("New GUI"),
       gettext_noop("The new design of the menus and windows. Off: the original design")},
      {Key::far_view, Section::Interface, gettext_noop("Additional views"),
       gettext_noop("Military and economy view of the map. Needs the new GUI")},
      {Key::ui_post_cards,
       Section::Interface,
       gettext_noop("Improved mailbox & notifications"),
       gettext_noop("New messages show as small cards at the edge of the screen, the mailbox lists all messages with "
                    "the one chosen on parchment. Off: the post office of the original. Needs the new GUI"),
       {Key::ui_post_window}},
      {Key::victory_review, Section::Interface, gettext_noop("Extensive victory screen"),
       gettext_noop("End of the game: the growth of the realms on the map and the statistics of all players. Off: the "
                    "window with the winner, as in the original. Needs the new GUI")},
      {Key::construction_aid_hd, Section::Interface, gettext_noop("Upscaled building site symbols"),
       gettext_noop("The symbols of the construction aid in high resolution. Off: the original symbols")},
      {Key::overlay_font_shown, Section::Interface, gettext_noop("Alternative font"),
       gettext_noop("A sharper font for the names and productivity over the buildings. Off: the original font")},
      {Key::power_saving, Section::Play, gettext_noop("Power saving"),
       gettext_noop("Draws at most 60 frames per second by default, fewer in a paused game and in the background: "
                    "less power and heat, the game runs just as fast")},
    }};

    const switches::Switch& getSwitch(const Key key) { return *switches::find(reg::entry(key).key); }
    bool isSwitchOn(const Key key) { return reg::value(key) != 0; }
} // namespace

const std::array<Option, NUM_OPTIONS>& getOptions()
{
    return OPTIONS;
}

bool isOn(const Option& option)
{
    switch(option.key)
    {
        case Key::new_look: return newLook::areGraphicsOn();
        case Key::ui_theme: return newLook::getInterfaceHooks().isChosen() && newLook::getInterfaceHooks().isShown();
        case Key::overlay_font_shown: return newLook::getFontHooks().isChosen() && newLook::getFontHooks().isShown();
        default: return isSwitchOn(option.key) || (option.partner && isSwitchOn(*option.partner));
    }
}

bool isAvailable(const Option& option)
{
    return option.key == Key::new_look ? newLook::hasGraphics() : switches::isAvailable(getSwitch(option.key));
}

void set(const Option& option, GraphicsModSettings& settings, const bool isOn)
{
    if(option.key == Key::new_look)
    {
        newLook::choose(settings, isOn);
        return;
    }
    const unsigned value = isOn ? 1u : 0u;
    switches::set(getSwitch(option.key), settings, value);
    if(option.partner)
        switches::set(getSwitch(*option.partner), settings, value);
    if(option.key == Key::ui_theme && isOn)
        newLook::getInterfaceHooks().setShown(true);
}

std::string getName(const Option& option)
{
    return _(option.name);
}

std::string getTooltip(const Option& option)
{
    const std::string tooltip = _(option.tooltip);
    return isAvailable(option) ? tooltip : tooltip + "\n" + _("Nothing is installed it acts on");
}

std::string getSectionName(const Section section)
{
    switch(section)
    {
        case Section::Graphics: return _("Graphics");
        case Section::Interface: return _("Interface");
        case Section::Play: break;
    }
    return _("Play");
}

} // namespace graphicsMod::playerOptions
