// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "GameTime.h"
#include "graphicsMod/core/DevConfig.h"
#include "network/GameClient.h"
#include <algorithm>

namespace graphicsMod::gameTime {

double getSeconds(unsigned gameFrame, double fraction)
{
    return (static_cast<double>(gameFrame) + std::clamp(fraction, 0., 1.)) * GAME_FRAME_S;
}

double getSeconds()
{
    const unsigned gf = GAMECLIENT.getGFNumber();
    if(devConfig::isReproducible())
        return getSeconds(gf, 0.);
    // (the frame time stays where it was while the game is paused, so the image stands still)
    const auto length = GAMECLIENT.getGFLength();
    const double frameTime = static_cast<double>(GAMECLIENT.getFrameTime().count());
    const double fraction = length.count() > 0 ? frameTime / static_cast<double>(length.count()) : 0.;
    return getSeconds(gf, fraction);
}

} // namespace graphicsMod::gameTime
