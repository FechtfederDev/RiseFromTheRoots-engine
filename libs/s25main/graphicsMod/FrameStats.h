// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <vector>

/// Frame times of the game in the log, so that a player can tell how it runs on his computer: after every
/// REPORT_SECONDS of frames with the world drawn, when the new look is switched, and when the world is no longer drawn,
/// one line with the frames per second, median, 95th percentile and maximum of the frame time, the time drawing the
/// world takes (on the CPU, waiting for the driver included; the rest of a frame is the game and waiting for the
/// screen), the zoom and whether the new look is shown. Before the first frame of the world in a GL context the vendor,
/// GPU and version of its driver. Reads clocks and the driver strings only, changes nothing that is drawn.
namespace graphicsMod::frameStats {

/// Seconds of frames per line in the log
constexpr double REPORT_SECONDS = 30.;
/// Fewest seconds of frames for a line when the world is no longer drawn (leaving the game, the end of the program)
constexpr double MIN_REPORT_SECONDS = 5.;

/// A view of the world starts drawing (not the second draw of the mask pass), at this zoom factor, with the new look
/// shown or not
void beginWorld(float zoom, bool newLook);
/// That view is drawn
void endWorld();
/// The frame is on the screen (after the buffers were swapped; the frame listener of frameProfile from the first view
/// of the world on)
void endFrame();

/// The frames of one line
struct Report
{
    double seconds = 0.;
    float zoomMin = 0.f, zoomMax = 0.f;
    bool newLook = false;
    /// Time from the end of a frame to the end of the next one, time drawing the world in it (ms)
    std::vector<float> frameMs, worldMs;
};
/// The line written for these frames
std::string formatReport(Report report);

} // namespace graphicsMod::frameStats
