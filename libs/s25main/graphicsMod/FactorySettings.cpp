// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "FactorySettings.h"
#include "GraphicsModSettings.h"
#include "GraphicsModSwitches.h"
#include "LandscapeChoice.h"
#include "NewLook.h"
#include <boost/algorithm/string/predicate.hpp>
#include <algorithm>
#include <array>

namespace graphicsMod::factorySettings {

namespace {
    using reg::Key;

    /// Families that are no graphics, by the start of their keys
    constexpr std::array OTHER_FAMILIES{"ui_", "far_view", "power_saving"};

    /// The main switch and the parts it shows: the all key and the keys of the parts change them in the running game
    bool isMainSwitch(const Key key) { return key == Key::new_look || key == Key::hd || key == Key::look; }

    /// A value the game or a tool sets while it runs, no setting of the player
    bool isInternal(const reg::Entry& e) { return e.art == reg::Art::Internal || e.art == reg::Art::Fixed; }

    /// A part of the graphics is loaded and the player wants it, but a key hides it
    bool isHidden(const switches::Switch& sw, const GraphicsModSettings& settings)
    {
        return (sw.regKey == Key::hd || sw.regKey == Key::look) && settings.get(Key::new_look) != 0
               && switches::isAvailable(sw) && !landscapeChoice::isHeldBack(settings)
               && switches::getCurrent(sw, settings) == 0;
    }

    bool isChanged(const switches::Switch& sw, const GraphicsModSettings& settings)
    {
        const int value = getValue(sw.regKey);
        if(sw.isSaved() && settings.get(sw.regKey) != value)
            return true;
        return isMainSwitch(sw.regKey) ? isHidden(sw, settings) : !sw.apply && reg::value(sw.regKey) != value;
    }
} // namespace

int getValue(const Key key)
{
    return newLook::hasPackage() ? reg::recommendedValue(key) : reg::entry(key).defaultValue;
}

bool isGraphics(const Key key)
{
    const char* const name = reg::entry(key).key;
    return std::none_of(OTHER_FAMILIES.begin(), OTHER_FAMILIES.end(),
                        [name](const char* family) { return boost::algorithm::starts_with(name, family); });
}

unsigned getNumChanged(const GraphicsModSettings& settings)
{
    const auto& all = switches::getAll();
    return static_cast<unsigned>(std::count_if(all.begin(), all.end(), [&settings](const switches::Switch& sw) {
        return isGraphics(sw.regKey) && !isInternal(sw.getEntry()) && isChanged(sw, settings);
    }));
}

void restoreGraphics(GraphicsModSettings& settings)
{
    for(const switches::Switch& sw : switches::getAll())
    {
        if(!isGraphics(sw.regKey))
            continue;
        const int value = getValue(sw.regKey);
        if(isMainSwitch(sw.regKey))
        {
            if(sw.isSaved())
                settings.set(sw.regKey, value);
        } else if(sw.isSaved())
            switches::set(sw, settings, static_cast<unsigned>(value));
        else
            switches::applyToGame(sw, static_cast<unsigned>(value));
    }
    // The graphics only: the interface and the font are shown or hidden as before
    newLook::choose(settings, getValue(Key::new_look) != 0);
}

} // namespace graphicsMod::factorySettings
