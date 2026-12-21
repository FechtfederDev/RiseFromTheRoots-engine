// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

/// Settings of the development tools of the graphics mod: the frame profiler, the diagnosis fallbacks of single
/// optimizations and the reproducible mode of a driver of the game. The first two come from the environment, so that
/// none of them ends up in a CONFIG.INI, and this is the only place that reads it. Each variable is read once, at the
/// first use of any of them (only RTTR_GLSL_DIR at every call). Without the variables every setting has its default and
/// the game behaves as without the tools.
///
/// Variables (names after ENV_PREFIX):
///   FRAMEPROFILE=<file>    Frame profiler on: one line per interval appended to this file (and a header at the start)
///   PROFILE_GPU=0|1        1 (default): GPU time per section from GL timer queries (exclusive: a nested section takes
///                          its time from the outer one). The queries of a frame wait in a ring and are read as soon
///                          as the GPU has finished them (at the earliest three frames later, at the latest 600 frames
///                          later, else the frame has no GPU time). 0: CPU times only.
///   PROFILE_INTERVAL=<s>   Length of an interval (default 3)
///   PROFILE_SKIP=<s>       Time from the first world frame that is not recorded (default 5)
///   PROFILE_SECONDS=<s>    Quit the game after this many seconds of recording (default 0: never)
///   PROFILE_PAN=<x>[,<y>]  Scroll the map with this speed in screen pixels per second (whatever the zoom), the
///                          direction reverses every 3 s, to measure scrolling
///   PROFILE_ZOOM=<v>       Zoom level 0..6 (ZOOM_FACTORS) held from the first world frame, a list of levels ("0,2,6":
///                          each held PROFILE_HOLD seconds of the recording, default 8, the first one also before), or
///                          "sweep" (every 4 s the next level, up and down, smooth like the mouse wheel)
///   PROFILE_ALL_KEY=<s>    Press the all key of the mod every this many seconds from the first world frame, to measure
///                          its fade (graphicsMod::lookFade)
///   PROFILE_CAMERA=<x>,<y> Move the world view to this offset in pixels of the world at the first world frame
///   PROFILE_INPUT=<list>   Input from 1 s after the first world frame, one item every 0.3 s, ";" between them:
///                          "<x>,<y>" a left click at this point of the screen (pixels of the window, as without a
///                          GUI scale),
///                          "esc" the escape key, "space" the space key, one other character that key; to measure a
///                          state that needs input, such as the building sites shown or a chosen building
///   PROFILE_SHOT=<file>    The frame drawn 0.5 s after the last input (or 1 s after the first world frame) as a PNG,
///                          to see what was measured
///   PROFILE_FRAMES=<file>  One CSV line per recorded frame (frame, CPU and GPU time, CPU and GPU time of every
///                          section, zoom level and time since the last zoom change), for percentiles and spikes
///   PROFILE_GLCOUNT=<file> GL calls per section and zoom level (core/GlCallCount), written at the end of the recording
///                          as the mean per frame of the frames settled 1.5 s after a zoom change; PROFILE_GLTIME=1
///                          also the CPU time inside the calls (two clock reads per call)
///   PROFILE_MASK_SPRITES=1 Timing per draw in the mask pass (frameProfile::MaskScope, a clock read per draw)
///   PROFILE_LAYERS=1       The terrain hook times its layers (tl_* sections)
///   GLSTATE=0|check        0: no shadow of the GL state (core/GlState), every query goes to the driver; check: every
///                          answer of the shadow is compared with the driver (differences on stderr)
///   STREAM_ARRAYS=0        Vertices drawn from client arrays instead of a stream buffer (core/StreamArrays)
///   NODE_CACHE=0|check     0: the terrain layers build their vertices in every frame (terrain/NodeCache); check:
///                          every prepare also builds them again and reports each difference on stderr
///   CLUMP_CACHE=0|check    0: the tall grass fits its clumps at the objects (terrain/ClumpScales) and bends them in
///                          the wind clump by clump in every frame; check: also fits the kept ones again and reports
///                          each difference on stderr
///   ROAD_CACHE=0|check     0: the soft roads build their quads and send them to the driver in every frame
///                          (graphicsMod/SoftRoads); check: also builds them again and reports a difference on stderr
///   MUD_NOISE=0            The streaks of the mud hash their noise for every tap instead of the baked texture
/// and without the prefix:
///   RTTR_GLSL_DIR=<folder> Source folder of the .glsl files that glsl_reload reads (default: the one of the build)
namespace graphicsMod::devConfig {

/// Start of the names of the variables (set by development tools)
constexpr const char* ENV_PREFIX = "S2RTT_";

/// Off, on, or on with a comparison against the way without the optimization
enum class Mode
{
    Off,
    On,
    Check
};

/// Settings of the frame profiler (core/FrameProfile), times in seconds as given
struct Profile
{
    std::string file; ///< empty: profiler off
    bool gpu = true;
    double intervalS = 3., skipS = 5., recordS = 0., holdS = 8.;
    double panX = 0., panY = 0.;               ///< screen pixels per second
    double allKeyS = 0.;                       ///< seconds between presses of the all key, 0: none
    std::optional<std::pair<int, int>> camera; ///< offset of the world view at the first world frame
    /// Input after the first world frame: a left click at a point of the screen, the escape key or the key of a
    /// character
    struct Input
    {
        enum class Kind
        {
            Click,
            Escape,
            Key
        };
        Kind kind = Kind::Click;
        char32_t key = 0;
        int x = 0, y = 0;
    };
    std::vector<Input> input;
    std::string shotFile;
    bool zoomSweep = false;
    std::vector<int> zoomLevels; ///< indices into ZOOM_FACTORS (clamped to 0..6), empty: the zoom is not held
    std::string framesFile, glCountFile;
    bool glTime = false, maskSprites = false, layers = false;
};

struct Config
{
    Profile profile;
    Mode glState = Mode::On;
    bool streamArrays = true;
    Mode nodeCache = Mode::On;
    Mode clumpCache = Mode::On;
    Mode roadCache = Mode::On;
    bool mudNoise = true;
};

/// Reads every setting through the function (full name of the variable, nullptr if it is not set)
Config read(const std::function<const char*(const std::string&)>& getVariable);
/// The settings of this process (read from the environment at the first call)
const Config& get();
/// RTTR_GLSL_DIR, read at every call (a test or the developer may point it elsewhere while the game runs)
std::optional<std::string> getGlslFolder();

/// Frames that depend only on the game frame, not on the wall clock or on the frames drawn before: set by a driver
/// that steps the game frame by frame (the capture mode). Off by default.
void setReproducible(bool reproducible);
bool isReproducible();

} // namespace graphicsMod::devConfig
