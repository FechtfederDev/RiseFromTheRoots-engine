// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ModKeys.h"
#include "GraphicsModSettings.h"
#include "GraphicsModSwitches.h"
#include "LandscapeChoice.h"
#include "NewLook.h"
#include "SwitchNotice.h"
#include "WithoutGraphics.h"
#include "driver/KeyEvent.h"
#include "mygettext/mygettext.h"
#include "s25util/Log.h"
#include <array>
#include <optional>
#include <utility>

namespace graphicsMod { namespace modKeys {

    namespace {
        /// What a feature needs to be visible: the shaders (the look), the HD graphics or nothing (the overlay font)
        enum class Part
        {
            Shaders,
            Hd,
            Font
        };

        /// A feature of the feature key is a switch of the register: off is offValue, on its value before it went off
        /// or else its value when on (Entry::onValue)
        struct FeatureRow
        {
            Feature feature;
            /// Name in the settings (feature_key_target)
            const char* name;
            /// Key of the switch in the register
            const char* key;
            unsigned offValue;
            Part part;
            /// Name in the notice, in English (shown through the translation, _())
            const char* label;
        };

        constexpr unsigned NUM_FEATURES = 17;
        constexpr std::array<FeatureRow, NUM_FEATURES> FEATURES = {{
          {Feature::Terrain, "terrain", "terrain", 0, Part::Shaders, gettext_noop("Terrain shader")},
          {Feature::Water, "water", "water", 0, Part::Shaders, gettext_noop("Water shader")},
          {Feature::Blend, "blend", "terrain_blend", 0, Part::Shaders, gettext_noop("Soft transitions")},
          // Coast off keeps the soft transitions (terrain_blend 1)
          {Feature::Shore, "shore", "terrain_blend", 1, Part::Shaders, gettext_noop("Coast")},
          {Feature::LookNet, "look_net", "look_passes", 0, Part::Shaders, gettext_noop("Light and color")},
          {Feature::HdWorld, "hd_world", "hd_world", 0, Part::Hd, gettext_noop("HD textures world")},
          {Feature::HdUi, "hd_ui", "hd_ui", 0, Part::Hd, gettext_noop("HD textures interface")},
          {Feature::Lava, "lava", "lava", 0, Part::Shaders, gettext_noop("Lava shader")},
          {Feature::Swamp, "swamp", "water_swamp", 0, Part::Shaders, gettext_noop("Swamp as water")},
          {Feature::Toxic, "toxic", "water_toxic", 0, Part::Shaders, gettext_noop("Toxic mud")},
          {Feature::Deco, "deco", "deco", 0, Part::Shaders, gettext_noop("Ground details")},
          {Feature::Roads, "roads", "roads", 0, Part::Shaders, gettext_noop("Soft roads")},
          {Feature::Detail, "detail", "terrain_detail", 0, Part::Shaders, gettext_noop("Ground structure")},
          {Feature::Snow, "snow", "snow", 0, Part::Shaders, gettext_noop("Snow look")},
          {Feature::Smoke, "smoke", "smoke_render", 0, Part::Shaders, gettext_noop("Rendered smoke")},
          {Feature::Fire, "fire", "fire_render", 0, Part::Shaders, gettext_noop("Rendered fire")},
          {Feature::OverlayFont, "overlay_font", "overlay_font_shown", 0, Part::Font, gettext_noop("Overlay font")},
        }};

        const switches::Switch& getSwitch(const char* key) { return *switches::find(key); }

        bool isShown(const switches::Switch& sw) { return switches::getCurrent(sw, GraphicsModSettings()) != 0; }

        /// True if there is something to switch: something loaded for the switch and, for a feature of the shaders, the
        /// shaders (also without look package, see the switch look)
        bool isFeatureAvailable(const FeatureRow& row)
        {
            if(row.part == Part::Shaders && !switches::isAvailable(getSwitch("look")))
                return false;
            return switches::isAvailable(getSwitch(row.key));
        }

        /// Value of the feature before the key switched it off, 0: none yet (then its value when on)
        unsigned& beforeOff(const FeatureRow& row)
        {
            static std::array<unsigned, NUM_FEATURES> values{};
            return values[static_cast<unsigned>(&row - FEATURES.data())];
        }

        /// Switch the feature, returns the new state (true: on)
        bool toggleFeature(const FeatureRow& row)
        {
            const switches::Switch& sw = getSwitch(row.key);
            const unsigned current = switches::getCurrent(sw, GraphicsModSettings());
            const unsigned remembered = beforeOff(row);
            const unsigned onValue =
              remembered > row.offValue ? remembered : static_cast<unsigned>(sw.getEntry().onValue);
            if(current > row.offValue)
                beforeOff(row) = current;
            return switches::toggle(sw, row.offValue, onValue).value_or(false);
        }

        const FeatureRow* findFeature(const std::string& name)
        {
            for(const FeatureRow& row : FEATURES)
            {
                if(name == row.name)
                    return &row;
            }
            return nullptr;
        }

        /// All key while the new look is held back: the pack and the theme of the interface go off and on together,
        /// so the key is always the jump to the original. Nothing if neither is there.
        std::optional<bool> toggleHeldBack(const GraphicsModSettings& settings)
        {
            const newLook::PartHooks& ui = newLook::getInterfaceHooks();
            std::optional<bool> on;
            if(landscapeChoice::isPackChosen(settings))
                on = landscapeChoice::togglePack(settings);
            else if(ui.isChosen())
                on = !ui.isShown();
            if(on)
                ui.setShown(*on);
            return on;
        }

        unsigned& numLookChanges()
        {
            static unsigned count = 0;
            return count;
        }

        std::string perform(Action action, const GraphicsModSettings& settings)
        {
            // A texture pack or the original files hold the new look back, its parts have nothing to switch
            if(landscapeChoice::isHeldBack(settings))
            {
                if(action != Action::All)
                    return {};
                const std::optional<bool> on = toggleHeldBack(settings);
                return on ? switchNotice::allText(*on, "") : std::string();
            }
            const switches::Switch& look = getSwitch("look");
            const bool lookLoaded = switches::isAvailable(look);
            switch(action)
            {
                case Action::None:
                case Action::Hd: // opens a window (getWindowOfHdKey)
                    break;
                case Action::All:
                {
                    const switches::Switch& newLook = getSwitch("new_look");
                    if(!switches::isAvailable(newLook))
                        break;
                    const bool on = !isShown(newLook);
                    switches::applyToGame(newLook, on ? 1u : 0u);
                    return switchNotice::allText(on, lookLoaded ? switches::getProblem(look) : "");
                }
                case Action::Shaders:
                {
                    const auto shown = switches::toggle(look, 0u, 1u);
                    if(!shown)
                        break;
                    return switchNotice::lookText(*shown, switches::getProblem(look));
                }
                case Action::Feature:
                {
                    const FeatureRow* row = findFeature(settings.featureKeyTarget);
                    if(!row || !isFeatureAvailable(*row))
                        break;
                    std::string text = switchNotice::switchText(_(row->label), toggleFeature(*row));
                    // Tell why a feature switched on is not visible
                    if(row->part == Part::Hd && !isShown(getSwitch("hd")))
                        text += " (" + switchNotice::hdText(false) + ")";
                    else if(row->part == Part::Shaders && !isShown(look))
                        text += " (" + switchNotice::lookText(false, "") + ")";
                    return text;
                }
            }
            return "";
        }
    } // namespace

    const char* getFeatureName(Feature feature)
    {
        for(const FeatureRow& row : FEATURES)
        {
            if(row.feature == feature)
                return row.name;
        }
        return "";
    }

    std::optional<Feature> parseFeatureName(const std::string& name)
    {
        if(const FeatureRow* row = findFeature(name))
            return row->feature;
        return std::nullopt;
    }

    Action getAction(const KeyEvent& ke, const GraphicsModSettings& settings)
    {
        // With Ctrl or Shift the keys stay with the game (Ctrl+Shift+F1-F9 in the cheat mode). Alt is not checked: SDL
        // reports it for every key on some X servers (e.g. Xvfb), and Alt+F7 of the cheat mode is a cheat key like F7.
        if(ke.kt == KeyType::Invalid || ke.ctrl || ke.shift)
            return Action::None;
        if(ke.kt == settings.allKey)
            return Action::All;
        if(ke.kt == settings.hdKey)
            return Action::Hd;
        // The shader and feature keys switch single parts of the new look, which is for development only. Players get
        // the all key, so without the developer menu these keys stay with the game.
        if(!settings.devMenu)
            return Action::None;
        if(ke.kt == settings.shaderKey)
            return Action::Shaders;
        if(ke.kt == settings.featureKey)
            return Action::Feature;
        return Action::None;
    }

    KeyWindow getWindowOfHdKey(const KeyEvent& ke, const GraphicsModSettings& settings, bool available)
    {
        if(!available || getAction(ke, settings) != Action::Hd)
            return KeyWindow::None;
        return settings.devMenu ? KeyWindow::DeveloperMenu : KeyWindow::Console;
    }

    std::string onKey(const KeyEvent& ke, const GraphicsModSettings& settings)
    {
        if(withoutGraphics::isOn())
            return {};
        const Action action = getAction(ke, settings);
        const std::string notice = perform(action, settings);
        if(action == Action::All && !notice.empty())
            numLookChanges()++;
        if(!notice.empty())
            LOG.write("Graphics mod key %1%: %2%\n") % GraphicsModSettings::getKeyName(ke.kt) % notice;
        return notice;
    }

    bool turnsInterfaceOn(const KeyEvent& ke, GraphicsModSettings& settings)
    {
        const newLook::PartHooks& ui = newLook::getInterfaceHooks();
        if(withoutGraphics::isOn() || getAction(ke, settings) != Action::All || ui.isChosen())
            return false;
        switches::set(getSwitch(reg::entry(reg::Key::ui_theme).key), settings, 1u);
        ui.setShown(true);
        numLookChanges()++;
        return true;
    }

    unsigned getNumLookChanges() { return numLookChanges(); }

}} // namespace graphicsMod::modKeys
