// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GraphicsModSwitches.h"
#include "NewLook.h"
#include "OverlayFont.h"
#include "RiverFlow.h"
#include "WaterSurface.h"
#include "WorldLook.h"
#include "graphicsMod/core/GlContext.h"
#include "graphicsMod/core/Glsl.h"
#include "hd/HdAssets.h"

// The functions of the switches that act on more than their value in the register (graphicsMod::switches::Hooks).
// Part of the adapter: it knows the features, so the register, the menu and the keys of the mod need not.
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
          // Only with a look package that has moods (sub folders mood1..n). 0 to 2 are the colour world of the
          // options menu (graphicsMod::colourWorld), 3 only here
          {K::look_mood, worldLook::setMood, worldLook::getMood, [] { return worldLook::getNumMoods() > 0; }, nullptr,
           nullptr},
          {K::overlay_font_shown, applyFlag<overlayFont::setEnabled>, currentFlag<overlayFont::isEnabled>,
           overlayFont::isLoaded, nullptr, nullptr},
        };
        return hooks;
    }

}} // namespace graphicsMod::switches
