// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "graphicsMod/frame/DrawPace.h"
#include "Settings.h"
#include "drivers/VideoDriverWrapper.h"
#include "graphicsMod/Register.h"
#include "graphicsMod/core/DevConfig.h"
#include "network/GameClient.h"
#include <algorithm>
#include <array>
#include <thread>

namespace graphicsMod::drawPace {

namespace {
    /// A frame rate of the display counts as near the wanted one from this much less to this much more (percent)
    constexpr unsigned NEAR_MIN_PERCENT = 90;
    constexpr unsigned NEAR_MAX_PERCENT = 125;
    /// Fewest frames per second of a limit: below it a game seen looks broken
    constexpr unsigned MIN_FPS = 10;
    /// Frames per second without input in a paused game, where the world stands still (gameTime)
    constexpr unsigned PAUSED_FPS = 15;

    Clock::duration getPeriod(const unsigned fps)
    {
        return fps ? Clock::duration(std::chrono::seconds(1)) / fps : Clock::duration::zero();
    }

    /// Value of a switch that limits the frames per second
    unsigned getFps(const reg::Key key)
    {
        const auto fps = static_cast<unsigned>(reg::value(key));
        return fps ? std::max(fps, MIN_FPS) : 0;
    }

    Limits getLimits(const bool vsync)
    {
        Limits limits;
        if(vsync)
            limits.maxFps = getFps(reg::Key::power_saving_max_fps);
        limits.backgroundFps = getFps(reg::Key::power_saving_background_fps);
        const bool isPaused = GAMECLIENT.getState() == ClientState::Game && GAMECLIENT.isPaused();
        limits.idleFps = isPaused ? PAUSED_FPS : getFps(reg::Key::power_saving_idle_fps);
        limits.idleAfter = std::chrono::seconds(reg::value(reg::Key::power_saving_idle_s));
        return limits;
    }

    Schedule frameSchedule;
} // namespace

unsigned fitToDisplay(const unsigned fps, const unsigned refreshRate)
{
    if(!fps || !refreshRate)
        return fps;
    const unsigned numRefreshes = std::max((refreshRate + fps / 2) / fps, 1u);
    const unsigned fitted = refreshRate / numRefreshes;
    if(numRefreshes == 1)
    {
        if(fitted * 100 <= fps * NEAR_MAX_PERCENT)
            return fitted * NEAR_MAX_PERCENT / 100;
    } else if(fitted * 100 >= fps * NEAR_MIN_PERCENT && fitted * 100 <= fps * NEAR_MAX_PERCENT)
        return fitted;
    return fps;
}

unsigned getTargetFps(const WindowState& window, const Limits& limits)
{
    const bool isIdle = window.timeSinceInput >= limits.idleAfter;
    const std::array wanted = {limits.maxFps, window.isInBackground ? limits.backgroundFps : 0,
                               isIdle ? limits.idleFps : 0, window.isHidden ? HIDDEN_FPS : 0};
    unsigned result = 0;
    for(const unsigned fps : wanted)
    {
        const unsigned fitted = fitToDisplay(fps, window.refreshRate);
        if(fitted && (!result || fitted < result))
            result = fitted;
    }
    return result;
}

Clock::duration Schedule::getWait(const Clock::time_point now, const unsigned fps) const
{
    return lastDue_ + getPeriod(fps) - now;
}

void Schedule::onFrame(const Clock::time_point now, const unsigned fps)
{
    // A late frame does not move the next ones, unless it is a whole frame late
    const auto due = lastDue_ + getPeriod(fps);
    lastDue_ = (now - due < getPeriod(fps)) ? due : now;
}

bool isFrameDue(const WindowState& window, const bool vsync)
{
    if(devConfig::isReproducible() || !reg::value(reg::Key::power_saving))
        return true;
    const unsigned fps = getTargetFps(window, getLimits(vsync));
    const auto now = Clock::now();
    const auto wait = frameSchedule.getWait(now, fps);
    if(wait > Clock::duration::zero())
    {
        std::this_thread::sleep_for(std::min<Clock::duration>(wait, MAX_WAIT));
        return false;
    }
    frameSchedule.onFrame(now, fps);
    return true;
}

bool isFrameDue(const VideoDriverWrapper& video, const Settings& settings)
{
    // Frame rate 0 is the vertical sync of the display
    return isFrameDue(windowDriver::getState(video.getDriver()), settings.video.framerate == 0);
}

} // namespace graphicsMod::drawPace
