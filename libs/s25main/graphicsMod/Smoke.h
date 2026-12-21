// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include <array>
#include <memory>

namespace graphicsMod::frame {
struct FrameContext;
} // namespace graphicsMod::frame

/// Rendered smoke of the working buildings (graphics mod: the buildings steam while they work, the smoke of the
/// original is speckled: sprites of 12 to 20 pixels with hard edges, drawn four times larger). Instead of the smoke
/// sprite (SMOKE_SPRITE, drawn by nobUsual::Draw and noCharburnerPile::Draw at the smoke offset of
/// BUILDING_SMOKE_CONSTS, replaced by the object hook of the adapter) a soft plume is drawn on a quad at the same
/// place: a fragment shader builds it from domain warped noise, widening and fading out as it rises, leaning and
/// swaying in the wind, darker at the root, lit from the upper left.
///
/// The picture is fixed to the building (the noise lives in coordinates of the plume, not of the screen) and follows
/// the game time (graphicsMod::gameTime): no flicker while scrolling, a pause stops it, a replay or a capture shows the
/// same image at the same game frame. Everything comes from the position of the source and the game time, nothing from
/// the game random numbers. Display only: the state of the building (is_working) is only read.
///
/// Without the switch (setting "smoke_render" 0), without the world look, in the mask pass of the capture mode or when
/// the shader does not build, the original sprite is drawn exactly as before.
namespace graphicsMod::smoke {

/// Setting "smoke_render": 0 the sprites of the original, 1 subtle, 2 standard, 3 full and dense
constexpr unsigned DEFAULT_LEVEL = 0;
constexpr unsigned MAX_LEVEL = 3;
/// Level of the F4 toggle when it was switched off before
constexpr unsigned TOGGLE_LEVEL = 2;
void setLevel(unsigned level);
unsigned getLevel();

/// True if the plume is drawn now: switched on, the world look applies, not in the mask pass
bool isShown(const frame::FrameContext& context);

/// Shape of a plume in pixels of the original sprite (the unit of the game world, 1 pixel per sprite pixel at zoom 1)
struct Params
{
    float height;  ///< height above the source where the plume has faded out
    float radius0; ///< half width at the source
    float radius1; ///< half width at the top
    float lean;    ///< sideways lean of the axis per pixel of height (wind from the left)
    float sway;    ///< amplitude of the swaying of the axis
    float alpha;   ///< opacity of the densest places
    float soot;    ///< darkness at the source (0 light grey, 1 dark)
    float pitch;   ///< height between two puffs; one puff rises per animation period of the original
    float speed;   ///< rising speed in pixels per second (pitch / period)
};
/// Smoke types of the original (1 to 4: 12 x 21 up to 18 x 45 pixel sprites, BUILDING_SMOKE_CONSTS) at a level (1..3)
Params getParams(unsigned level, unsigned type);

/// Period of the smoke animation of the original in seconds (8 frames of 197 ms)
constexpr double PERIOD_S = 1.575;
/// Period of the noise in pixels along the rise: the scroll of the noise wraps there without a visible jump
constexpr double SCROLL_WRAP_PX = 400.;
constexpr double WARP_WRAP_PX = 640.;

/// Values of a source that the shader gets, from its seed and the time (also used by the tests)
struct Motion
{
    float scroll;     ///< offset of the noise along the rise (0..SCROLL_WRAP_PX)
    float warpScroll; ///< the same for the warp noise (slower, 0..WARP_WRAP_PX)
    float pulse;      ///< phase of the puffs (0..1)
    float swayPhase;  ///< phase of the sway in radians (0..2 pi)
    float seedX;      ///< shift of the noise lattice (whole cells plus a share), different for every source
    float seedY;
};
Motion getMotion(double seconds, unsigned seed, const Params& params);

/// Smoke sprites of the original (map_0_z): SMOKE_FRAMES frames of each smoke type 1..NUM_SMOKE_TYPES, those of type t
/// from SMOKE_SPRITE + SMOKE_FRAMES * t
constexpr unsigned SMOKE_SPRITE = 692;
constexpr unsigned SMOKE_FRAMES = 8;
constexpr unsigned NUM_SMOKE_TYPES = 4;

/// Seed of a source from the map position of the building and the number of the plume at it. A hash, not a random
/// number of the game.
unsigned getSeed(unsigned x, unsigned y, unsigned number = 0);

/// The fragment shader (GLSL 1.20) and the vertex shader, for benchmarks
const char* getVertexShader();
const char* getFragmentShader();

/// Number of plumes and CPU time of the last frame (for the status)
struct Stats
{
    unsigned plumes = 0;
    double cpuMs = 0.;
};

/// Draws the plumes: owns the program for the current GL context and the plumes collected in the batch of the effects
/// (graphicsMod::effectBatch, of which it is a kind). Its owner releases it with the GL context.
class Renderer
{
public:
    Renderer();
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    /// True if the shader can be used (GLSL 1.20 in the driver, built without error); builds it on first use and so
    /// needs the GL context
    bool isAvailable();
    /// Draws the plume of a source: origin is the point where the smoke sprite of the original has its origin (drawPt
    /// plus the smoke offset), type its smoke type 1..NUM_SMOKE_TYPES, seed see getSeed. Returns false if nothing was
    /// drawn, then the original sprite is drawn.
    bool draw(const frame::FrameContext& context, const Position& origin, unsigned type, unsigned seed);
    /// Draws a plume of the given shape at origin, whatever the level of smoke_render (the rendered fire,
    /// graphicsMod::fire, puts its own plume over the flames). dark 0 is the smoke of the working buildings, 1 the
    /// darkest soot. Not counted in takeStats. Returns false if the shader is not available. In the objects of the
    /// image the plume is drawn with the batch of the effects, else at once.
    bool drawPlume(const Position& origin, const Params& params, unsigned seed, float dark);
    /// Number of plumes and CPU time drawn since the last call (for the status)
    Stats takeStats();
    /// Number of plumes draw() has drawn so far (not reset): an object whose drawing changes it drew a plume instead of
    /// its smoke sprite (the object list of the mask pass draws it again there)
    unsigned getDrawCount() const { return drawCount_; }
    /// Deletes the program (only forgets it if its context is gone). The next draw creates it again.
    void release() noexcept;

    /// The program and the collected plumes (defined in the source)
    struct Plumes;

private:
    /// (lives as long as the renderer: the batch of the effects refers to it)
    std::unique_ptr<Plumes> plumes_;
    Stats stats_;
    unsigned drawCount_ = 0;
};

} // namespace graphicsMod::smoke
