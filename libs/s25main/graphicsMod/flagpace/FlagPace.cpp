// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/flagpace/FlagPace.h"
#include "Loader.h"
#include "RTTR_Assert.h"
#include "graphicsMod/Register.h"
#include "hd/HdAssets.h"
#include "network/GameClient.h"
#include "ogl/glSmartBitmap.h"
#include "s25util/colors.h"
#include <cstddef>
#include <functional>
#include <tuple>

namespace graphicsMod::flagPace {

namespace {
    /// Pace of the originals as noFlag::Draw gives it: the frames in 2 units of the global animations
    constexpr unsigned char ORIGINAL_PACE_NUMERATOR = 2;
    constexpr unsigned char ORIGINAL_PACE_DENOMINATOR = 1;
    /// Pace of the HD flags: in 35/24 units, about 37 % faster (a cycle of 918 instead of 1260 ms)
    constexpr unsigned char HD_PACE_NUMERATOR = 35;
    constexpr unsigned char HD_PACE_DENOMINATOR = 24;
} // namespace

unsigned getStep(const unsigned originalStep, const unsigned originalBase, const unsigned fasterBase)
{
    RTTR_Assert(originalStep < NUM_STEPS && originalBase < NUM_STEPS && fasterBase < NUM_STEPS);
    const unsigned offset = (originalStep + NUM_STEPS - originalBase) % NUM_STEPS;
    return (fasterBase + offset) % NUM_STEPS;
}

glSmartBitmap& getFrame(glSmartBitmap& bmp, const unsigned color)
{
    if(reg::value(reg::Key::flag_pace) == 0 || !hdAssets::isActive() || color != COLOR_WHITE)
        return bmp;
    // The frames of all road flags lie in one block, NUM_STEPS for each nation and type of flag
    glSmartBitmap* const first = LOADER.flag_cache.data()->data()->data();
    const glSmartBitmap* const end = first + sizeof(LOADER.flag_cache) / sizeof(glSmartBitmap);
    const std::less<const glSmartBitmap*> isBefore;
    if(isBefore(&bmp, first) || !isBefore(&bmp, end) || !hdAssets::getTexture(bmp))
        return bmp;
    const std::ptrdiff_t index = &bmp - first;
    static_assert(std::tuple_size<Loader::AnimationSprites>::value == NUM_STEPS, "A flag has NUM_STEPS frames");
    const auto originalStep = static_cast<unsigned>(index % NUM_STEPS);
    const unsigned originalBase =
      GAMECLIENT.getGlobalAnimation(NUM_STEPS, ORIGINAL_PACE_NUMERATOR, ORIGINAL_PACE_DENOMINATOR, 0);
    const unsigned fasterBase = GAMECLIENT.getGlobalAnimation(NUM_STEPS, HD_PACE_NUMERATOR, HD_PACE_DENOMINATOR, 0);
    return (&bmp - originalStep)[getStep(originalStep, originalBase, fasterBase)];
}

} // namespace graphicsMod::flagPace
