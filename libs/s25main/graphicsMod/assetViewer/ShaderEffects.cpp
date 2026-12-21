// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/assetViewer/ShaderEffects.h"
#include "graphicsMod/Fire.h"
#include "graphicsMod/Smoke.h"
#include "s25util/strAlgos.h"
#include <boost/algorithm/string/predicate.hpp>
#include <boost/filesystem/path.hpp>

namespace graphicsMod::assetViewer {

namespace {
    /// The map archive of a landscape: map_<landscape>_z
    bool isMapArchive(const std::string& archive)
    {
        const std::string stem = s25util::toLower(boost::filesystem::path(archive).stem().string());
        return boost::algorithm::starts_with(stem, "map_") && boost::algorithm::ends_with(stem, "_z");
    }

    bool isIn(const unsigned index, const unsigned first, const unsigned count)
    {
        return index >= first && index < first + count;
    }
} // namespace

bool isDrawnByShader(const ImageId& id)
{
    if(!isMapArchive(id.first))
        return false;
    // The frames of the smoke types 1 to NUM_SMOKE_TYPES, those of type 0 are not used by the buildings
    if(smoke::getLevel() > 0
       && isIn(id.second, smoke::SMOKE_SPRITE + smoke::SMOKE_FRAMES, smoke::NUM_SMOKE_TYPES * smoke::SMOKE_FRAMES))
        return true;
    const unsigned fireLevel = fire::getLevel();
    if(fireLevel == 0 || fire::getStyle(fireLevel) == fire::Style::Sprites)
        return false;
    // The small and the big fire
    constexpr unsigned numFireFrames = 2 * fire::MASK_FRAMES;
    return isIn(id.second, fire::FIRE_SPRITE, numFireFrames) || isIn(id.second, fire::FIRE_SMOKE_SPRITE, numFireFrames);
}

} // namespace graphicsMod::assetViewer
