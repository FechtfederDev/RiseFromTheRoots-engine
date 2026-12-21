// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "VideoInterface.h"
#include <boost/config.hpp>
#include <chrono>

/// What a video driver knows about the window, its display and the player, so that no more frames are drawn than seen.
/// A driver that does not know one of it leaves the default: the frames are drawn as always.
struct WindowState
{
    /// Nothing of the window is seen (minimized)
    bool isHidden = false;
    /// The player uses another window
    bool isInBackground = false;
    /// Refresh rate of the display in Hz, 0 if unknown
    unsigned refreshRate = 0;
    /// Time since the last input of the player
    std::chrono::milliseconds timeSinceInput{0};
};

/// Optional interface of a video driver besides IVideoDriver: vertical sync and the state of the window
class BOOST_SYMBOL_VISIBLE IWindowDriver
{
public:
    virtual ~IWindowDriver() = default;

    /// Let swapBuffers wait for the vertical sync of the display. False if the driver cannot set that
    virtual bool setVSync(bool enabled) = 0;
    virtual WindowState getWindowState() const = 0;
};

namespace windowDriver {
/// State of the window of the driver, the default for a driver without IWindowDriver
inline WindowState getState(const IVideoDriver* driver)
{
    const auto* windowDriver = dynamic_cast<const IWindowDriver*>(driver);
    return windowDriver ? windowDriver->getWindowState() : WindowState();
}

/// Vertical sync set by the driver itself. The extensions of OpenGL for it do not reach every window system, e.g. none
/// on Wayland. False if the driver cannot set it (or has no IWindowDriver)
inline bool setVSync(IVideoDriver* driver, bool enabled)
{
    auto* windowDriver = dynamic_cast<IWindowDriver*>(driver);
    return windowDriver && windowDriver->setVSync(enabled);
}
} // namespace windowDriver
