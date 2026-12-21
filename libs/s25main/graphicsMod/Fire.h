// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "gameTypes/MapCoordinates.h"
#include <array>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace graphicsMod::frame {
struct FrameContext;
} // namespace graphicsMod::frame

class World;

namespace graphicsMod::smoke {
class Renderer;
} // namespace graphicsMod::smoke

/// Rendered fire of burning buildings (graphics mod: scaling up the fire pixels is not the way, real fire shaders would
/// be). A building that burns down leaves a noFire: for the first two thirds of its time the sprites of the original
/// show a burning heap (FIRE_SPRITE + 8 * big + animation) with dark smoke over it (shadow bitmaps FIRE_SMOKE_SPRITE +
/// 8 * big + animation), then the charred rubble (RUBBLE_SPRITE + big). With the switch the rubble is drawn from the
/// start as the charred heap, and a fragment shader puts flames on it: licks rising from a few hot spots, torn by
/// turbulence, yellow near the embers and dark orange and red further up, a few sparks and flickering embers on the
/// heap, under them a faint warm light on the ground (levels 2 and 3), over them a dark plume of the rendered smoke
/// (graphicsMod::smoke::Renderer::drawPlume).
///
/// The phases follow the timer of the original (the progress of the noFire to its end, GAMECLIENT.Interpolate): the
/// fire burns at full height, gets smaller in the second half of the burning time and goes out where the original
/// switches to the rubble, the embers glow on and fade, the smoke thins out. Everything is fixed to the map position
/// of the fire and follows the game time (graphicsMod::gameTime): no flicker while scrolling, a pause stops it, a
/// replay or a capture shows the same image at the same game frame. Nothing comes from the game random numbers,
/// nothing of the game state is changed.
///
/// Level 1 draws these licks. They look prettier than the fire pixels of the original, but not believable: a generic
/// fireplace fire in front of a burnt house, too many and too big flames in other colours than the game. From level 2
/// the flames burn inside the ruin like in the original: where the burning sprite of the original has flame pixels, in
/// its frame and with the colours of its flames (style Ruin, levels 2 and 3), or the burning sprites themselves are
/// drawn, with their HD version if the HD package has one (style Sprites, level 4).
///
/// Style Ruin: a mask texture is built from the burning sprites of the original when first needed (classifyPixel per
/// pixel: heat and coverage of the flame pixels, charred beams; a colour ramp from the flame pixels, heat to colour).
/// The shader draws the flames of the current frame of the original, blended into the next one while it rises a bit,
/// with soft, licking edges from rising noise and the colour of the original flame of that heat. The flames come out
/// of the charred heap (the rubble sprite, HD or original): its dark beams and posts hide them, and they light the
/// heap around them. The plume of the rendered smoke replaces the dark smoke sprites, a faint warm light lies on the
/// ground. In the rubble phase embers glow where the flames were.
///
/// Without the switch (setting "fire_render" 0), without the world look, in the mask pass of the capture mode or when
/// the shader does not build, the sprites of the original are drawn exactly as before.
namespace graphicsMod::fire {

/// Setting "fire_render": 0 the sprites of the original, 1 licks from hot spots, 2 flames in the ruin,
/// 3 flames in the ruin with a stronger light, 4 the burning sprites (HD if packaged) with plume and light
constexpr unsigned DEFAULT_LEVEL = 0;
constexpr unsigned MAX_LEVEL = 4;
/// Level of the F4 toggle when it was switched off before
constexpr unsigned TOGGLE_LEVEL = 2;
void setLevel(unsigned level);
unsigned getLevel();

/// How a level draws the fire
enum class Style
{
    Licks,  ///< level 1: licks from hot spots over the rubble
    Ruin,   ///< levels 2, 3: the flames of the original sprite in the rubble, from the shader
    Sprites ///< level 4: the burning sprites of the original (HD if packaged) with plume and light
};
Style getStyle(unsigned level);

/// True if the fire is rendered now: switched on, the world look applies, not in the mask pass
bool isShown(const frame::FrameContext& context);

/// Sprites of the original (map_0_z): the burning heap (MASK_FRAMES frames of the small fire, then of the big one), its
/// dark smoke in the same order, the rubble of the small and of the big fire
constexpr unsigned FIRE_SPRITE = 2500;
constexpr unsigned FIRE_SMOKE_SPRITE = 2530;
constexpr unsigned RUBBLE_SPRITE = 2524;

/// Strength of the parts of a fire in its course, 0 (gone) to 1 (full), from the timer of the original
struct Phase
{
    bool burning; ///< the original shows the burning sprites (first two thirds), else the rubble
    float flames; ///< height and opacity of the flames: full, smaller in the second half, out at the rubble
    float embers; ///< glow of the embers on the heap, fades in the rubble phase
    float smoke;  ///< opacity of the plume, thins out in the rubble phase
};
/// progress and duration as in noFire::Draw (GAMECLIENT.Interpolate(duration, dead_event))
Phase getPhase(unsigned progress, unsigned duration);

/// Shape of a fire in pixels of the original sprite (x right, h up from the origin of the sprite)
struct Params
{
    float heapX, heapH;   ///< centre of the heap (an ellipse on the ground, as wide as the rubble sprite)
    float heapRx, heapRh; ///< half width and half height of the heap
    float flameHeight;    ///< height of the highest flames above the heap at full fire
    float flameAlpha;     ///< opacity of the flames
    float sparks;         ///< share of the cells of the spark lattice with a spark (0..1)
    float embers;         ///< strength of the glow of the embers
    float glow;           ///< strength of the light on the ground (0 none)
    float smokeHeight;    ///< height of the plume
    float smokeAlpha;     ///< opacity of the plume
};
/// big: fire of a big building (the sprites of the original are 94 instead of 69 pixels wide); level 1..MAX_LEVEL
Params getParams(unsigned level, bool big);

/// Look of the styles Ruin and Sprites (levels 2 to 4)
struct RuinLook
{
    float flameAlpha; ///< opacity of the flames (0: none, style Sprites)
    float hide;       ///< how much the dark parts of the rubble hide the flames behind them (0..1)
    float heapLight;  ///< light of the flames on the heap around them
    float embers;     ///< glow of the embers in the heap where the flames were (rubble phase)
    float glow;       ///< light on the ground
};
RuinLook getRuinLook(unsigned level);

/// Mask of the burning sprites of the original (style Ruin): one texel per pixel of a burning frame
struct MaskTexel
{
    uint8_t heat = 0;    ///< temperature of a flame pixel from its brightness, 0 the darkest orange, 255 white
    uint8_t flame = 0;   ///< 255 for a flame pixel
    uint8_t charred = 0; ///< 255 for a black pixel (charred beams)
    uint8_t alpha = 0;   ///< opacity of the sprite
};
/// Class of a pixel of a burning sprite: flame pixels are bright and orange to yellow (red well above blue) or white
MaskTexel classifyPixel(uint8_t r, uint8_t g, uint8_t b, uint8_t a);
/// Layout of the mask texture: 8 frames side by side, small and big fire in two rows, each in a cell with the origin
/// of the sprite at (MASK_ORIGIN_X, MASK_ORIGIN_Y) from the top left; below them a gap and in the last three rows a
/// ramp heat -> colour of the flames. The ruin shader keeps the same constants (light/Fire.ruin.frag.glsl).
constexpr unsigned MASK_FRAMES = 8;
constexpr unsigned MASK_CELL = 96;
constexpr unsigned MASK_ORIGIN_X = 50;
constexpr unsigned MASK_ORIGIN_Y = 80;
constexpr unsigned MASK_RAMP = 64;
constexpr unsigned MASK_WIDTH = MASK_FRAMES * MASK_CELL;
constexpr unsigned MASK_HEIGHT = 2 * MASK_CELL + 6;
/// Colour of the flames by heat (MASK_RAMP steps) from the flame pixels as (heat, colour): the mean colour of the
/// pixels of each heat, in between interpolated, the ends held. RGB in 0..255; black without flame pixels.
std::vector<std::array<uint8_t, 3>> makeRamp(const std::vector<std::pair<uint8_t, std::array<uint8_t, 3>>>& pixels);

/// Speeds of the fire in pixels per second and the period of the noise lattice (64 cells)
constexpr double FLAME_RISE_PX_S = 46.;
constexpr double SPARK_RISE_PX_S = 24.;
constexpr double NOISE_WRAP = 64.;

/// Values of a fire that the shader gets, from its seed and the time (also used by the tests and the benchmark)
struct Motion
{
    float rise;      ///< offset of the flame noise along the rise in noise cells (0..NOISE_WRAP)
    float flicker;   ///< position in time of the drift of the hot spots (0..NOISE_WRAP)
    float sparkRise; ///< offset of the spark lattice along the rise in pixels (0..10 * NOISE_WRAP)
    float pulse;     ///< phase of the pulse of the embers (0..2 pi)
    float twinkle;   ///< phase of the twinkle of the sparks (0..2 pi)
    float light;     ///< flicker of the light on the ground (0.75..1)
    float seedX;     ///< shift of the noise lattice, different for every fire
    float seedY;
};
Motion getMotion(double seconds, unsigned seed);

/// Seed of a fire from its map position. A hash, not a random number of the game.
unsigned getSeed(unsigned x, unsigned y);

/// Burning neighbours share their smoke: where many fires burn close together (a burning town), only some of them draw
/// a plume, the plumes would merge into one dark cloud anyway. This bounds the cost of a mass fire (about 40 fires at
/// once at 1280x800), the same on every machine. Neighbours are the other fires within CROWD_RADIUS nodes.
constexpr unsigned CROWD_RADIUS = 3;
/// Share of the fires that draw a plume, in sixths, by the number of burning neighbours (6: all)
unsigned getPlumeSixths(unsigned neighbours);
/// Whether the fire with this seed draws a plume among that many burning neighbours (fixed for a fire, a hash)
bool hasPlume(unsigned seed, unsigned neighbours);
/// Number of other fires within CROWD_RADIUS of pt (only read from the world)
unsigned countNeighbours(const World& world, MapPoint pt);

/// Frames of the original between which the style Ruin blends (0..7) and the blend (0..1) for an animation position
struct FrameBlend
{
    unsigned a, b;
    float t;
};
FrameBlend getFrameBlend(float frame);

/// The shaders (GLSL 1.20), for benchmarks
const char* getVertexShader();
const char* getFlameShader();
const char* getRuinShader();

/// Number of fires and plumes and CPU time since the last call (for the status)
struct Stats
{
    unsigned fires = 0;
    unsigned plumes = 0; ///< fires that drew a plume (the others share the smoke of their neighbours)
    double cpuMs = 0.;
};

/// Draws the fires: owns the programs and the mask texture for the current GL context and the fires collected in the
/// batch of the effects (graphicsMod::effectBatch, two kinds: licks and ruins). Its owner releases it with the GL
/// context.
class Renderer
{
public:
    Renderer();
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    /// True if the shaders can be used (GLSL 1.20 in the driver, built without error); builds them on first use and so
    /// needs the GL context
    bool isAvailable();
    /// isShown() and isAvailable(): the object hook of the adapter draws the charred heap instead of the fire sprites
    /// (or the burning sprite without its dark smoke if drawsSprites()) and then calls draw
    bool isActive(const frame::FrameContext& context);
    /// Style Sprites: the burning sprite of the original is drawn as before but not its dark smoke sprite
    bool drawsSprites(const frame::FrameContext& context);
    /// Draws light, plume (with smoke) and flames of a fire whose charred heap was just drawn at origin (the draw point
    /// of the noFire). progress, duration: as for getPhase. frame: animation of the original sprites with fraction
    /// (progress with fraction, the original shows frame frame % 8). neighbours: as for hasPlume. Returns false if
    /// nothing was drawn (not active or the fire is out).
    bool draw(const frame::FrameContext& context, smoke::Renderer& smoke, const Position& origin, bool big,
              unsigned progress, unsigned duration, float frame, unsigned seed, unsigned neighbours = 0);
    /// Number of fires and plumes and CPU time drawn since the last call (for the status)
    Stats takeStats();
    /// Deletes the programs and the mask texture (only forgets them if their context is gone). The next draw creates
    /// them again, missing sprites of the mask are looked up again.
    void release() noexcept;

    /// The programs, the mask texture and the collected fires (defined in the source)
    struct Gl;

private:
    /// (lives as long as the renderer: the batch of the effects refers to its kinds)
    std::unique_ptr<Gl> gl_;
    Stats stats_;
};

} // namespace graphicsMod::fire
