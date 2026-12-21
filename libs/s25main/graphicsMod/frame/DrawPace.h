// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "driver/WindowDriver.h"
#include <chrono>

class Settings;
class VideoDriverWrapper;

/// How often the game is drawn (switch power_saving): no faster than the display and the frame rate limit, slower
/// while nothing is seen of it, while another window is used, without input in a paused game and, if the player wants,
/// also while he only watches. Every frame costs the same power whether it is seen or not, and drawing is most of what
/// the game takes from a battery. Only drawing waits: the game, the network and the input of the player go on at least
/// every MAX_WAIT.
namespace graphicsMod::drawPace {

using Clock = std::chrono::steady_clock;

/// Longest wait before the game goes on without a frame
constexpr std::chrono::milliseconds MAX_WAIT{5};
/// Frames per second of a minimized window: the windows of the game still need their timers
constexpr unsigned HIDDEN_FPS = 5;

/// Frames per second in each state, 0: as without that state
struct Limits
{
    unsigned maxFps = 0;
    unsigned backgroundFps = 0;
    unsigned idleFps = 0;
    std::chrono::milliseconds idleAfter{0};
};

/// Frame rate next to the wanted one that shows each frame equally long on the display (one, two, ... refreshes),
/// the wanted one if none is near. Where every refresh may show a frame, the vertical sync sets the pace and the
/// result leaves it some room: it only takes effect if the sync does not work.
unsigned fitToDisplay(unsigned fps, unsigned refreshRate);
/// Frames per second to draw in this state of the window, 0: no limit
unsigned getTargetFps(const WindowState& window, const Limits& limits);

/// Times of the frames, evenly spaced however late a single one is
class Schedule
{
public:
    // Not defaulted: the default constructor of the time point is not noexcept, the schedule is a static object
    Schedule() noexcept {} // NOLINT(modernize-use-equals-default)
    /// Time until the next frame is due, zero or less: now
    Clock::duration getWait(Clock::time_point now, unsigned fps) const;
    /// A frame is drawn now
    void onFrame(Clock::time_point now, unsigned fps);

private:
    Clock::time_point lastDue_;
};

/// Whether the next frame is due now. If not, it waited up to MAX_WAIT for it. vsync: the player asked for the pace
/// of the display, so the frame rate limit applies (else he chose a frame rate himself).
bool isFrameDue(const WindowState& window, bool vsync);
/// The same for the window of the video driver, with the vertical sync as set by the player
bool isFrameDue(const VideoDriverWrapper& video, const Settings& settings);

} // namespace graphicsMod::drawPace
