// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "NewLook.h"
#include "GraphicsModSettings.h"
#include "GraphicsModSwitches.h"
#include <mygettext/mygettext.h>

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
        const InterfaceHooks& ui() { return getInterfaceHooks(); }
        /// A package of the mod is loaded: HD graphics, a look (or its shaders) or an overlay font
        bool hasPackage()
        {
            return switches::isAvailable(hd()) || switches::isAvailable(look()) || switches::isAvailable(font());
        }
    } // namespace

    bool isAvailable() { return hasPackage() || ui().isChosen(); }

    bool isOn()
    {
        // The target of the all key is "off" if any loaded part is shown
        return !getAllTarget(switches::isAvailable(hd()), isShown(hd()), switches::isAvailable(look()), isShown(look()),
                             switches::isAvailable(font()), isShown(font()), ui().isChosen(), ui().isShown())
               && isAvailable();
    }

    void setOn(bool on)
    {
        ui().setShown(on);
        for(const switches::Switch* sw : {&font(), &hd()})
        {
            if(switches::isAvailable(*sw))
                switches::applyToGame(*sw, on ? 1u : 0u);
        }
        // The look sets its shaders up when switched on (switches::toggle)
        if(!switches::isAvailable(look()))
            return;
        if(isShown(look()) != on)
            switches::toggle(look(), 0u, 1u);
        else if(!on)
            switches::applyToGame(look(), 0u); // Shown as off while held back, the switch itself can still be on
    }

    bool getAllTarget(bool hdLoaded, bool hdShown, bool lookLoaded, bool lookShown, bool fontLoaded, bool fontShown,
                      bool uiChosen, bool uiShown)
    {
        return !((hdLoaded && hdShown) || (lookLoaded && lookShown) || (fontLoaded && fontShown)
                 || (uiChosen && uiShown));
    }

    std::string getTitle(bool colon)
    {
        std::string title = _("New look");
        return colon ? title + ":" : title;
    }

    std::string getTooltip(bool available)
    {
        if(!available)
            return _("Needs the HD package");
        return _("Switch between the new and the original look (also on the F5 key)");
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
        if(!settings.hasSavedSwitches() && hasPackage())
            switches::applyRecommended(settings);
        if(settings.get(graphicsMod::reg::Key::new_look))
            return;
        // Before the first frame: the look is set up on first use, so only the flags are set
        ui().setShown(false);
        if(switches::isAvailable(font()))
            switches::applyToGame(font(), 0u);
        switches::applyToGame(hd(), 0u);
        switches::applyToGame(look(), 0u);
    }

}} // namespace graphicsMod::newLook
