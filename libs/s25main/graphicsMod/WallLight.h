// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Point.h"
#include "graphicsMod/MaskProgram.h"
#include "graphicsMod/TerrainShadow.h"
#include "gameTypes/MapCoordinates.h"
#include <glad/glad.h>
#include <array>
#include <cstdint>

/// Wall light of the HD graphics (graphics mod): the light and shadow side painted into the buildings, made
/// stronger or flatter with one parameter k. The HD package has a light map per building graphic (layer "licht", half
/// the resolution of the image, 8 bit, 128 = neutral): w in stops, w > 0 the sunny side, w < 0 the side in shadow. The
/// image is drawn with rgb_linear * 2^(k * w): k = 0 changes nothing, k > 0 makes the sides stronger, k < 0 flatter.
///
/// How it is drawn: the mask pass of the world look (worldLook::DrawScope) draws the world a second time sprite by
/// sprite. While wall light is on, the body of every sprite writes the light value of its map into the alpha channel
/// of the mask (alpha test as for the layer, so the topmost sprite wins and nothing bleeds out of the silhouette;
/// sprites without a map write "no light"). Before the passes of the look run, the image is multiplied once with
/// 2^(k * w) per pixel (filterImage). The sprites themselves are drawn as always.
///
/// Display only: no game state. Only while the world look with a package is shown (the mask pass belongs to it) and
/// the switch (setting "wall_light") is on; the mask of the capture mode stays as it is. Without it, everything is
/// drawn as in the original, bit for bit.
class GameWorldBase;
namespace graphicsMod::frame {
struct FrameContext;
} // namespace graphicsMod::frame

struct GraphicsModSettings;
namespace graphicsMod::wallLight {

/// Curve of a level: k on the shadow side (w < 0) and on the sunny side (w > 0), and the soft shoulder of the sunny
/// side (0..1). With the shoulder the gain of the brightest channel m (linear) is damped like Reinhard: gain
/// d = m * (2^(k * w) - 1), room h = 1 - m, m' = m + d / (1 + shoulder * d / h). Light then approaches white instead
/// of clipping; all channels are scaled with m' / m (the hue stays).
struct Curve
{
    float dark;
    float bright;
    float shoulder;
};
/// Setting "wall_light": 0 off, 1..3 stronger sides (k 0.35, 0.7, 1), 4 flatter sides (negative k), 5 "level 2.5":
/// shadow side stronger than the sunny side, soft shoulder; 6 and 7 the same weaker and stronger
constexpr unsigned MAX_LEVEL = 7;
constexpr std::array<Curve, MAX_LEVEL + 1> LEVELS = {{{0.f, 0.f, 0.f},
                                                      {0.35f, 0.35f, 0.f},
                                                      {0.7f, 0.7f, 0.f},
                                                      {1.f, 1.f, 0.f},
                                                      {-0.5f, -0.5f, 0.f},
                                                      {1.f, 0.75f, 1.f},
                                                      {0.85f, 0.6f, 1.f},
                                                      {1.2f, 0.9f, 1.f}}};
/// Setting "wall_light_percent": strength of the wall light in percent of the curve of the level (0..100, 100: as it
/// is), set by the graphics set (hdAssets::PackageInfo::wallLightPercent) and changeable in the menu
/// Setting "wall_light_k": k in hundredths instead of that of the level (0: the level), -MAX_K..MAX_K
constexpr int MAX_K = 100;

void setLevel(unsigned level);
unsigned getLevel();
void setK(int hundredths);
/// Strength of the wall light in percent (setting "wall_light_percent"), clamped to 0..100, in the running game and
/// in the settings (saved with them)
void setPercent(GraphicsModSettings& settings, unsigned percent);
unsigned getPercent();
int getK();
/// Curve of a level with an own k in hundredths (0: that of the level; else k on both sides, shoulder of the level);
/// all 0 for level 0
Curve getCurve(unsigned level, int hundredths);
/// k on the shadow side of getCurve
float getK(unsigned level, int hundredths);
/// Far zoom simplification (FrameContext::farZoomKeep, set by the world look per frame): share of the light kept,
/// 1 full, 0 none (the mask pass then needs no light)
void setFarKeep(float keep);
/// Curve and k (shadow side) in effect now
Curve getEffectiveCurve();
float getEffectiveK();
/// Setting "wall_light_slope": buildings on a shaded slope take on the shade of the ground below them (0 off, 1..3
/// stronger). The ground light g in stops (linear light, only g < 0 counts, groundStops) darkens the whole building by
/// strength * g and scales its sunny side with 1 + strength * g (0 at the least): on a steep shaded slope the sun
/// does not reach the walls. Flat ground and sunny slopes change nothing.
constexpr unsigned MAX_SLOPE = 3;
constexpr std::array<float, MAX_SLOPE + 1> SLOPE_STRENGTH = {0.f, 0.35f, 0.6f, 0.85f};
void setSlope(unsigned level);
unsigned getSlope();
/// Setting "wall_light_slope_objects": which sprites take on the shade of a shaded slope (strength: wall_light_slope).
/// 0 only those with a light map (buildings, trees of the package). 1 also all other objects drawn at a node without a
/// map (granite, environment and static objects like rocks, cacti, bushes, skeletons, fields, original graphics), as
/// one uniform darkening of the whole sprite, so that nothing glows in the shade. Figures, fights and flags stay as
/// they are (readability).
constexpr unsigned MAX_SLOPE_OBJECTS = 1;
void setSlopeObjects(unsigned level);
unsigned getSlopeObjects();
/// Setting "wall_light_sun_height": objects in the cast shadow of the terrain (graphicsMod::terrainShadow) are lit per
/// pixel by their height above their foot instead of taking on the slope of their node (wall_light_slope): where the
/// terrain hides the sun from a pixel it gets the full shadow, above it the sun. A building one step below its
/// neighbour is lit at the top, one on a shaded slope that nothing hides stays in the sun. 0 off (the slope as before),
/// 1 a soft ramp, 2 four steps of brightness, 3 three steps. Acts on the bodies with a light map and, with
/// wall_light_slope_objects, on the objects without one; figures and flags stay as they are. The strength of
/// wall_light_slope gives the full shadow (getFullShadowEffect).
constexpr unsigned MAX_SUN_HEIGHT = 3;
/// Width of the ramp between shadow and sun on an object per level (pixels of height, at least the soft edge of the
/// node) and its number of steps of brightness (0: no steps)
constexpr std::array<float, MAX_SUN_HEIGHT + 1> SUN_RAMP = {0.f, 16.f, 24.f, 24.f};
constexpr std::array<unsigned, MAX_SUN_HEIGHT + 1> SUN_STEPS = {0, 0, 4, 3};
void setSunHeight(unsigned level);
unsigned getSunHeight();
/// Width of the ramp of an object on a node with this shadow
float getSunRamp(const terrainShadow::NodeShadow& shadow, unsigned level);
/// Height above the foot at which an object on a node with this shadow is half lit. The top of the ramp lies where the
/// ground is fully lit (shadow height + half the soft edge of the node), a ramp wider than that edge reaches down from
/// there: where the terrain hides nothing of the ground, the foot of an object stays in the full sun.
float getSunCenter(const terrainShadow::NodeShadow& shadow, unsigned level);
/// Share of the sun (0 shadow, 1 sun) at a height h above the foot of an object (world pixels) whose foot node has this
/// shadow, with the steps of the level (the same as the mask shader); 1 for level 0. Pixels below the foot (h < 0, the
/// front of the sprite) count as at the foot.
float getObjectLit(float h, const terrainShadow::NodeShadow& shadow, unsigned level);
/// Light value of a pixel in steps of the mask (d: that of its map) with a share lit of the sun: sunny side times
/// mix(full.sunScale, 1, lit), then plus (1 - lit) * fullSteps, rounded and clamped as in the mask shader. lit = 1
/// leaves d as it is, lit = 0 is the slope with the effect full.
float getSunMaskValue(float d, float lit, float fullSunScale, float fullSteps);
/// Brightness of the ground at a node relative to flat ground, from the shadow of the node (0..128, 64 flat) as the
/// terrain renderer shades it (TerrainRenderer::updateVertexColor)
float groundShade(unsigned shadow);
/// Ground light in stops of linear light from a mean groundShade (the terrain multiplies the sRGB texture), 0 for
/// flat ground and sunny slopes (only the shade counts)
float groundStops(float shade);
/// Effect of the slope on the light values of a sprite: sunny side times sunScale, then all plus offset (stops)
struct SlopeEffect
{
    float sunScale = 1.f;
    float offset = 0.f;
};
SlopeEffect getSlopeEffect(float groundStops, unsigned level);
/// Effect of the full shadow of the terrain on an object (wall_light_sun_height): that of the darkest slope
/// (groundShade(0)) with the strength of wall_light_slope; at strength 0.6 the -1.9 stops of the ground at
/// terrain_shadow level 2
SlopeEffect getFullShadowEffect(unsigned slopeLevel);
/// Setting "wall_light_slope_foot": with wall_light_sun_height an object on a shaded slope that the terrain does not
/// hide takes on the shade of the slope (wall_light_slope) at its foot, fading out up to this height above the foot in
/// world pixels; 0 off (it stays in the sun). Read by its key: without the setting 0.
float getSlopeFootHeight();
/// Foot of an object on a shaded slope (wall_light_slope_foot): the effect of the slope at the foot and the ramp up to
/// the sun as the mask shader takes it for the sun height (getObjectLit with this center and width, level 1)
struct SlopeFoot
{
    SlopeEffect effect;
    float center = 0.f;
    float ramp = 0.f;
};
/// That of an object on ground with this light in stops (groundStops) for a height of the ramp; no effect on flat
/// ground, on sunny slopes and for a height of 0
SlopeFoot getSlopeFoot(float groundStops, unsigned slopeLevel, float height);
/// GameWorldView::drawObject: the node of the object drawn now (mean ground of the node and its neighbours west,
/// north west and north east, where big buildings stand) and its foot. Only stored while the mask pass records the
/// light.
class NodeScope
{
public:
    /// footY: y of the node point in the drawing space of the sprites (the height above the foot of a pixel of the
    /// object is footY - its y, wall_light_sun_height)
    NodeScope(const frame::FrameContext& context, const GameWorldBase& world, MapPoint pt, float footY);
    ~NodeScope();
    NodeScope(const NodeScope&) = delete;
    NodeScope& operator=(const NodeScope&) = delete;

private:
    bool set_;
};

/// Diagnosis (control channel): the image shows the light value of the mask as gray (128 = none) instead
void setView(bool on);
bool getView();

/// Light value w in stops of a value v of a map: (v - 128) / 127 * range, clamped to +-range
float decode(unsigned value, float range);
/// Alpha written into the mask for a map value v (1..255): ALPHA_NEUTRAL + round((v - 128) / 2), 0..126 (one step is
/// 2/127 of the range). Alpha from ALPHA_FIRST_NONE up is no light: the bodies without a map keep their flat body
/// and write the alpha of their texture (above 0.5 by the alpha test), ALPHA_NONE is the cleared mask.
constexpr uint8_t ALPHA_NEUTRAL = 63;
constexpr uint8_t ALPHA_FIRST_NONE = 127;
constexpr uint8_t ALPHA_NONE = 255;
uint8_t maskAlpha(unsigned value);
/// Light value of an alpha of the mask: 0 from ALPHA_FIRST_NONE up
float decodeMaskAlpha(uint8_t alpha, float range);

/// True if the world look has to draw the mask for the wall light: switched on (level > 0 and a k != 0, or the view)
/// and the HD package has light maps (range: hdAssets::getLightRange)
bool isWanted();
/// worldLook::DrawScope around the mask pass. begin returns whether the light is written into the mask (false without
/// GLSL), end whether the image is to be filtered in this frame.
bool beginMask();
void endMask();
/// True while the mask pass writes the light (captureMask::drawSprite)
bool isRecording();

/// spriteHook::draw: the light map of the sprite drawn now (0: none) and the factor of its texture coordinates
/// (texture coordinate of the image * scale = that of the map)
class SpriteScope
{
public:
    SpriteScope(unsigned lightTexture, const PointF& scale);
    ~SpriteScope();
    SpriteScope(const SpriteScope&) = delete;
    SpriteScope& operator=(const SpriteScope&) = delete;

private:
    unsigned prevTexture_;
    PointF prevScale_;
};

/// Mask pass while recording: how the body of the current sprite writes its light (red = layer, green = blue = 0,
/// alpha = light (maskAlpha), only where the alpha of the texture is above minAlpha), drawn by captureMask with the
/// program of the mask pass: the values of maskProgram (mode Light) and the map for texture unit 1. Sprites with a
/// map, and with wall_light_slope_objects objects without one on a shaded slope (a neutral map moved by the slope).
/// With wall_light_sun_height the shadow height of the node replaces the slope (mode Sun, height above the foot per
/// pixel); objects without a map then take the program only where the terrain may hide some of them. False for all
/// other sprites (the caller draws its flat body and writes the alpha of the texture, which means no light) or
/// without GLSL.
bool getMaskBody(uint8_t layer, GLfloat minAlpha, maskProgram::Values& values, GLuint& lightTexture);
/// Whether a sprite of the mask layer (captureMask::Layer) without a light map takes on the shade of the slope with
/// wall_light_slope_objects (not figures and flags)
bool takesSlopeWithoutMap(uint8_t layer);

/// The look (PostChain source filter): draws image * 2^(k * w) into the current framebuffer, image and mask are
/// textures of size width x height. receivedTexture (0: none): the shadow of other objects on the objects in this frame
/// (castShadow::Renderer::getReceivedTexture, green the share of the shadow), the sunny side is taken back by that
/// share. Only call when endMask returned true.
void filterImage(unsigned imageTexture, unsigned maskTexture, unsigned receivedTexture, unsigned width,
                 unsigned height);

/// Statistics of the last frame (control channel)
struct Stats
{
    /// Filtered in the last frame
    bool shown = false;
    /// Sprites with a light map drawn in the last mask pass
    unsigned sprites = 0;
    /// Of these on a shaded slope (wall_light_slope), and the darkest ground light under one in stops
    unsigned slopeSprites = 0;
    float slopeMin = 0.f;
    /// Objects without a map darkened on a shaded slope (wall_light_slope_objects)
    unsigned objectSprites = 0;
    /// Objects drawn with their height above the foot in the shadow of the terrain (wall_light_sun_height)
    unsigned sunSprites = 0;
};
Stats getStats();

} // namespace graphicsMod::wallLight
