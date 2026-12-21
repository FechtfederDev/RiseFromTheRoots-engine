// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GraphicsModSwitches.h"
#include "LandscapeChoice.h"
#include "NewLook.h"
#include "OverlayFont.h"
#include "RiverFlow.h"
#include "WaterSurface.h"
#include "WorldLook.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/Glsl.h"
#include "graphicsMod/frame/FrameContext.h"
#include "graphicsMod/ui/UiTheme.h"
#include "hd/HdAssets.h"
#include "helpers/format.hpp"
#include "helpers/toString.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <mygettext/mygettext.h>

// The functions of the switches that act on more than their value in the register (graphicsMod::switches::Hooks), of
// the theme of the interface as a part of the new look (graphicsMod::newLook::PartHooks) and of the parts of the
// new look the choice of the graphics set holds back (graphicsMod::landscapeChoice::LookHooks). Part of the adapter:
// it knows the features, so the register, the menu and the keys of the mod need not.
namespace graphicsMod { namespace switches {

    namespace {
        template<void (*F)(bool)>
        void applyFlag(unsigned value)
        {
            F(value != 0);
        }
        template<bool (*F)()>
        unsigned currentFlag()
        {
            return F() ? 1u : 0u;
        }

        /// Development: the GLSL files from the source folder (on) or the embedded ones (off), all shaders built anew
        void applyGlslFromFiles(unsigned value)
        {
            if((value != 0) == glsl::isFromFiles())
                return;
            glsl::setFromFiles(value != 0);
            glContext::rebuild();
        }

        std::string getLookProblem()
        {
            const worldLook::Info info = worldLook::getInfo();
            return info.failed ? info.error : "";
        }

        std::string toPercent(const float zoom) { return helpers::toString(std::lround(zoom * 100.f)) + " %"; }

        /// Zooms where the map look starts and is full on this screen with the settings of now, the one of key at
        /// value
        frame::FarViewRange getRangeOnScreen(const reg::Key key, const unsigned value)
        {
            const auto stageOf = [key, value](const reg::Key of) {
                return of == key ? static_cast<int>(value) : reg::value(of);
            };
            // (the world view of the game fills the window: its size in pixels, as the world look measures it)
            const Extent size = VIDEODRIVER.getRenderSize();
            return frame::getFarViewRange(VIDEODRIVER.getDpiScale(),
                                          static_cast<float>(size.x) * static_cast<float>(size.y),
                                          frame::getFarViewExponent(stageOf(reg::Key::map_look_exponent)),
                                          frame::getFarViewOnset(stageOf(reg::Key::map_look_onset)));
        }

        /// Stage of the onset of the map look from its middle: -2 much later to +2 much earlier, in the tooltip in
        /// words with the zooms of this screen
        std::string getFarViewOnsetName(const unsigned value, const bool inLong)
        {
            const int step = static_cast<int>(value) - frame::FAR_VIEW_MIDDLE_ONSET_STAGE;
            if(!inLong)
                return step > 0 ? "+" + helpers::toString(step) : helpers::toString(step);
            static const std::array<const char*, 5> names = {gettext_noop("much later"), gettext_noop("later"),
                                                             gettext_noop("normal"), gettext_noop("earlier"),
                                                             gettext_noop("much earlier")};
            const std::string name = _(names[std::min<size_t>(value, names.size() - 1u)]);
            const frame::FarViewRange range = getRangeOnScreen(reg::Key::map_look_onset, value);
            return helpers::format(_("%1%: starts at zoom %2% and is full at %3% on this screen"), name,
                                   toPercent(range.start), toPercent(range.full));
        }

        /// Stage of the exponent of the screen area in hundredths, in the tooltip where the map look starts on this
        /// screen
        std::string getFarViewExponentName(const unsigned value, const bool inLong)
        {
            const float exponent = frame::getFarViewExponent(static_cast<int>(value));
            if(!inLong)
                return helpers::toString(std::lround(exponent * 100.f));
            const frame::FarViewRange range = getRangeOnScreen(reg::Key::map_look_exponent, value);
            return helpers::format(_("Exponent %1%: starts at zoom %2% on this screen"),
                                   helpers::format("%1$.2f", exponent), toPercent(range.start));
        }

        /// A switch that only names its stages in the menu
        Hooks withStageName(const reg::Key key, std::string (*stageName)(unsigned value, bool inLong))
        {
            Hooks hooks{};
            hooks.key = key;
            hooks.stageName = stageName;
            return hooks;
        }
    } // namespace

    const std::vector<Hooks>& getHooks()
    {
        using K = reg::Key;
        static const std::vector<Hooks> hooks = {
          {K::hd, applyFlag<hdAssets::setShown>, currentFlag<hdAssets::isShown>, hdAssets::isLoaded, nullptr, nullptr},
          // Switched by a key the look sets its shaders up at once (needs the GL context), so the notice tells whether
          // it is available
          {K::look, applyFlag<worldLook::setShown>, currentFlag<worldLook::isShown>, worldLook::isAvailable,
           worldLook::toggle, getLookProblem},
          // Passes of the look package (color and light), for comparing in game (feature key "look_net")
          {K::look_passes, applyFlag<worldLook::setPassesEnabled>, currentFlag<worldLook::arePassesEnabled>,
           worldLook::isLoaded, nullptr, nullptr},
          // Development: switching it on reads the GLSL files of the source again (also the command glsl_reload)
          {K::glsl_reload, applyGlslFromFiles, currentFlag<glsl::isFromFiles>, glsl::hasFolder, nullptr, nullptr},
          {K::new_look, applyFlag<newLook::setOn>, currentFlag<newLook::isOn>, newLook::isAvailable, nullptr, nullptr},
          {K::hd_world, [](unsigned v) { hdAssets::setAreaEnabled(hdAssets::Area::World, v != 0); },
           [] { return hdAssets::isAreaEnabled(hdAssets::Area::World) ? 1u : 0u; }, hdAssets::isLoaded, nullptr,
           nullptr},
          {K::hd_ui, [](unsigned v) { hdAssets::setAreaEnabled(hdAssets::Area::Ui, v != 0); },
           [] { return hdAssets::isAreaEnabled(hdAssets::Area::Ui) ? 1u : 0u; }, hdAssets::isLoaded, nullptr, nullptr},
          {K::hd_player_smooth, hdAssets::setPlayerSmooth, hdAssets::getPlayerSmooth, nullptr, nullptr, nullptr},
          {K::water_river_view, applyFlag<riverFlow::setView>, currentFlag<riverFlow::isViewOn>,
           waterSurface::isAvailable, nullptr, nullptr},
          // Only with a look package that has moods (sub folders mood1..n)
          {K::look_mood, worldLook::setMood, worldLook::getMood, [] { return worldLook::getNumMoods() > 0; }, nullptr,
           nullptr},
          {K::overlay_font_shown, applyFlag<overlayFont::setEnabled>, currentFlag<overlayFont::isEnabled>,
           overlayFont::isLoaded, nullptr, nullptr},
          withStageName(K::map_look_onset, getFarViewOnsetName),
          withStageName(K::map_look_exponent, getFarViewExponentName),
        };
        return hooks;
    }

}} // namespace graphicsMod::switches

namespace graphicsMod::newLook {

const PartHooks& getInterfaceHooks()
{
    static const PartHooks hooks{uiTheme::isEnabled, uiTheme::isShown, uiTheme::setShown};
    return hooks;
}

const PartHooks& getFontHooks()
{
    static const PartHooks hooks{[] { return overlayFont::isLoaded() && overlayFont::isEnabled(); },
                                 overlayFont::isShown, overlayFont::setShown};
    return hooks;
}

} // namespace graphicsMod::newLook

namespace graphicsMod::landscapeChoice {

namespace {
    void setLookHeldBack(const bool heldBack)
    {
        hdAssets::setHeldBack(heldBack);
        worldLook::setHeldBack(heldBack);
        overlayFont::setHeldBack(heldBack);
    }
} // namespace

const LookHooks& getLookHooks()
{
    static const LookHooks hooks{setLookHeldBack};
    return hooks;
}

} // namespace graphicsMod::landscapeChoice
