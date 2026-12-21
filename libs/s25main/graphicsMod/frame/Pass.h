// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "graphicsMod/Register.h"
#include "graphicsMod/core/FrameProfile.h"
#include <array>
#include <vector>

/// The passes of a frame of the graphics mod, in the order they run: what each one reads and writes, which switches
/// make it run, what is drawn without it and the sections of the frame profiler it is measured with. The order is
/// fixed here (no render graph sorts it), the adapter calls the passes in this order. The frame profiler sums the
/// times of the sections per pass (setProfileGroups), so the CPU and GPU time of every pass is known.
namespace graphicsMod::frame {

/// What a pass reads or writes (bits)
enum Resource : unsigned
{
    Scene = 1u << 0,     ///< the world drawn now (window or target of the look)
    SceneCopy = 1u << 1, ///< a copy of the world (reflections, passes of the look)
    Mask = 1u << 2,      ///< ids of layers, player colors and shadows (mask pass)
    GBuffer = 1u << 3,   ///< heights and bodies of the objects (mask pass)
    Shadow = 1u << 4,    ///< the ground before the objects and the silhouettes of the cast shadows
};

enum class PassId : unsigned
{
    Begin,          ///< P0 start of the frame: frame context, chain of the look
    MaskGBuffer,    ///< P1 ids into the mask, heights and bodies into the G-buffer (the world a second time)
    Terrain,        ///< P2 ground, transitions, edges, ground decoration, roads, surf, terrain shadow
    ShadowSnapshot, ///< P3 the ground before the objects for the cast shadows
    Objects,        ///< P4 sprites per node
    ShadowBlend,    ///< P5 cast shadows blurred and multiplied
    GBufferLight,   ///< P6 shadows of the objects on each other from the G-buffer
    Reflection,     ///< P7 reflections in the water
    PostChain,      ///< P8 passes of the look package
    Overlays,       ///< P9 names, productivity, construction aids
    Ui              ///< P10 windows, menus, notice of the switches
};
constexpr unsigned NUM_PASSES = 11;

struct Pass
{
    PassId id;
    /// Name of the pass in the frame profile (p_<name>_cpu, p_<name>_gpu)
    const char* name;
    /// Resource bits read and written
    unsigned reads;
    unsigned writes;
    /// The pass runs if one of these switches is on (empty: always)
    std::vector<reg::Key> switches;
    /// What is drawn if the pass does not run
    const char* fallback;
    /// Sections of the frame profiler the pass is measured with (empty: measured with another pass)
    std::vector<frameProfile::Section> sections;
};

/// The passes in the order they run
const std::array<Pass, NUM_PASSES>& getPasses();
const Pass& getPass(PassId id);

/// Reports the time of the frame per pass in the frame profiler (groups of its sections). Called by the adapter.
void setProfileGroups();

} // namespace graphicsMod::frame
