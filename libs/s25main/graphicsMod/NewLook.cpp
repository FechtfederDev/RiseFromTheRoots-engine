// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "NewLook.h"
#include "GraphicsModSettings.h"
#include "GraphicsModSwitches.h"
#include "WithoutGraphics.h"
#include "core/DevConfig.h"

namespace graphicsMod { namespace newLook {

    namespace {
        /// The parts of the new look: HD graphics, the look with its shaders, the overlay font (switches of the
        /// register with their functions, so the main switch knows no feature)
        const switches::Switch& hd()
        {
            static const switches::Switch& sw = *switches::find("hd");
            return sw;
        }
        const switches::Switch& look()
        {
            static const switches::Switch& sw = *switches::find("look");
            return sw;
        }
        const switches::Switch& font()
        {
            static const switches::Switch& sw = *switches::find("overlay_font_shown");
            return sw;
        }
        bool isShown(const switches::Switch& sw) { return switches::getCurrent(sw, GraphicsModSettings()) != 0; }
        const PartHooks& ui() { return getInterfaceHooks(); }
    } // namespace

    bool hasPackage() { return hasGraphics() || switches::isAvailable(font()); }

    bool isAvailable() { return !withoutGraphics::isOn() && (hasPackage() || ui().isChosen()); }

    bool isOn()
    {
        // The target of the all key is "off" if any loaded part is shown
        return !getAllTarget(switches::isAvailable(hd()), isShown(hd()), switches::isAvailable(look()), isShown(look()),
                             getFontHooks().isChosen(), getFontHooks().isShown(), ui().isChosen(), ui().isShown())
               && isAvailable();
    }

    void setOn(bool on)
    {
        ui().setShown(on);
        getFontHooks().setShown(on);
        setGraphicsOn(on);
    }

    bool hasGraphics() { return switches::isAvailable(hd()) || switches::isAvailable(look()); }

    bool areGraphicsOn()
    {
        return (switches::isAvailable(hd()) && isShown(hd())) || (switches::isAvailable(look()) && isShown(look()));
    }

    void setGraphicsOn(bool on)
    {
        if(switches::isAvailable(hd()))
            switches::applyToGame(hd(), on ? 1u : 0u);
        // The look sets its shaders up when switched on (switches::toggle)
        if(!switches::isAvailable(look()))
            return;
        if(isShown(look()) != on)
            switches::toggle(look(), 0u, 1u);
        else if(!on)
            switches::applyToGame(look(), 0u); // Shown as off while held back, the switch itself can still be on
    }

    void choose(GraphicsModSettings& settings, bool on)
    {
        settings.set(reg::Key::new_look, on ? 1 : 0);
        setGraphicsOn(on);
    }

    bool getAllTarget(bool hdLoaded, bool hdShown, bool lookLoaded, bool lookShown, bool fontLoaded, bool fontShown,
                      bool uiChosen, bool uiShown)
    {
        return !((hdLoaded && hdShown) || (lookLoaded && lookShown) || (fontLoaded && fontShown)
                 || (uiChosen && uiShown));
    }

    void restoreDefaults(GraphicsModSettings& settings)
    {
        // The shaders without a look package are off by default: after this only a loaded look package counts
        switches::restoreDefaults(settings);
        if(hasPackage())
            switches::applyRecommended(settings);
    }

    void applyAtStart(GraphicsModSettings& settings)
    {
        const bool isFirstStart = !settings.hasSavedSwitches();
        if(!hasPackage())
            settings.isRecommendedLookDue |= isFirstStart;
        else
        {
            if(isFirstStart)
                switches::applyRecommended(settings);
            else if(settings.isRecommendedLookDue)
                switches::applyRecommendedToUnchanged(settings);
            settings.isRecommendedLookDue = false;
        }
        // (a driver of the game shows the colour world its scene wants)
        if(hasPackage() && !settings.devMenu && !devConfig::isReproducible())
        {
            const reg::Key mood = reg::Key::look_mood;
            switches::set(*switches::find(reg::entry(mood).key), settings,
                          static_cast<unsigned>(reg::recommendedValue(mood)));
        }
        if(settings.get(graphicsMod::reg::Key::new_look))
            return;
        // Before the first frame: the look is set up on first use, so only the flags are set
        switches::applyToGame(hd(), 0u);
        switches::applyToGame(look(), 0u);
    }

}} // namespace graphicsMod::newLook
