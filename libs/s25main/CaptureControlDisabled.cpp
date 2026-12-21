// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Built instead of CaptureControl.cpp when RTTR_CAPTURE_MODE is off: the capture mode is never active,
// so every hook in the game behaves exactly as without it.

#include "CaptureControl.h"
#include "s25util/Log.h"

namespace capture {

bool isActive()
{
    return false;
}

bool start(const std::string&)
{
    LOG.write("Capture mode (--control) is not available: this build was configured without RTTR_CAPTURE_MODE\n");
    return false;
}

void stop() {}
void poll() {}

bool skipDraw()
{
    return false;
}

void afterDraw() {}

bool isAllVisible()
{
    return false;
}

} // namespace capture
