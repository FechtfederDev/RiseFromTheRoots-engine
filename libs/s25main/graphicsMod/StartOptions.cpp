// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "StartOptions.h"
#include "GraphicsModSettings.h"
#include "GraphicsModSwitches.h"
#include "NewLook.h"
#include "OverlayFont.h"
#include "Register.h"
#include "WallLight.h"
#include "WorldLook.h"
#include "graphicsMod/ui/UiMissingGraphics.h"
#include "hd/HdAssets.h"
#include "hd/HdPackages.h"
#include "s25util/Log.h"

namespace graphicsMod::startOptions {

namespace {
    bool loadGraphics(const std::string& folder, const GraphicsModSettings& settings, const bool isTexturePackNeeded)
    {
        return hdAssets::loadPackages(folder, settings.hdPackageId, settings.hdGroundPackageId, isTexturePackNeeded);
    }
} // namespace

bool apply(const Options& options, GraphicsModSettings& settings)
{
    // HD graphics: --hd or the package folder from the settings of the graphics mod, with the packages chosen in the
    // settings for the graphics and the ground. Only an explicit --hd takes any package, also the crafted one alone,
    // and is an error if it cannot be loaded; --look-needs-hd makes it behave as the settings do, whose folder is the
    // next to try then. The soft player color is part of the textures made from it.
    const std::string hdPackage = options.hd.value_or(settings.hdPackage);
    hdAssets::setPlayerSmooth(static_cast<unsigned>(settings.get(reg::Key::hd_player_smooth)));
    bool lookNeedsHd = options.lookNeedsHd;
    const bool isHdRequired = options.hd && !lookNeedsHd;
    bool isHdMissing = !hdPackage.empty() && !loadGraphics(hdPackage, settings, !isHdRequired);
    if(isHdMissing && isHdRequired)
        return false;
    if(isHdMissing && !settings.hdPackage.empty() && settings.hdPackage != hdPackage)
        isHdMissing = !loadGraphics(settings.hdPackage, settings, true);
    if(isHdMissing)
    {
        LOG.write("HD assets: nothing usable in %1%, starting with the original graphics\n") % hdPackage;
        lookNeedsHd = true;
    }
    uiMissingGraphics::setFolder(isHdMissing ? hdPackage : "");
    // Light and shaders made for the HD graphics do not suit the original ones
    if(lookNeedsHd)
        worldLook::setNeeded(hdAssets::isLoaded);

    // Font of the texts over the buildings: --overlay-font or the folder from the settings; without a usable folder
    // the original font stays (only an explicit option that cannot be loaded is an error)
    if(options.overlayFont)
    {
        if(!overlayFont::load(*options.overlayFont))
            return false;
    } else if(!settings.overlayFont.empty())
        overlayFont::load(settings.overlayFont);

    // World look: --look or the package from the settings of the graphics mod. Without a usable package the world is
    // drawn as before; only an explicit --look that cannot be loaded is an error.
    if(options.look)
    {
        if(!worldLook::load(*options.look))
            return false;
    } else if(!settings.lookPackage.empty())
        worldLook::load(settings.lookPackage);

    // Every switch of the graphics mod from the settings, each with the function of its line in the table
    // (graphicsMod::switches), then the main switch of the new look. --shaders: the shaders of the world also without
    // a look package.
    switches::applyAtStart(settings);
    newLook::applyAtStart(settings);
    if(options.shaders)
        worldLook::setShadersWithoutPackage(true);
    wallLight::setK(settings.wallLightK);
    return true;
}

} // namespace graphicsMod::startOptions
