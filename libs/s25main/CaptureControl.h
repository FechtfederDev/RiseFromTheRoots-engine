// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

/// Capture mode: a control channel through which an external harness drives the game deterministically
/// (hold/step GFs, set camera and zoom, dump frames). Enabled with --control <socket path>.
///
/// Protocol: newline-delimited JSON over a Unix domain socket, exactly one response line per request.
/// Request:  {"cmd": "step", "n": 8, "id": <optional, echoed>}
/// Response: {"ok": true, "v": PROTOCOL_VERSION, ...} or {"ok": false, "error": "..."}
/// Requests are processed one after another. Commands that need the game to advance (step, frame) answer only
/// when they are done; further requests wait in the socket until then.
///
/// While active, the game does not depend on the wall clock: GFs only advance on request, animations and
/// GetTickCount are derived from the GF and random seeds are fixed.
///
/// Only built with the CMake option RTTR_CAPTURE_MODE (needs zlib and Boost.JSON). Without it
/// CaptureControlDisabled.cpp provides these functions: the mode is never active and start() fails.
namespace capture {

constexpr unsigned PROTOCOL_VERSION = 1;
/// Seed for new games and for rand() in capture mode (savegames bring their own seed)
constexpr unsigned RANDOM_SEED = 0;

bool isActive();
/// Opens the control socket and enables the capture mode. Returns false on error.
bool start(const std::string& socketPath);
void stop();
/// Once per main loop iteration before the game runs: accept connections and execute requests
void poll();
/// True while a step with "draw": false fast-forwards: the main loop then runs the game without drawing
bool skipDraw();
/// After the frame has been drawn completely, before the buffers are swapped
void afterDraw();
/// True if the fog of war is switched off ("fow" command): the local player sees the whole map
bool isAllVisible();

} // namespace capture
