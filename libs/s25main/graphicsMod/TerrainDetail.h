// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "TerrainDetailBase.h"
#include <array>
#include <cstdint>
#include <vector>

/// Fine detail of the ground for the terrain surface shader of the graphics mod: a structure fixed to the world in
/// screen resolution (patches of earth on meadows, steppe, dry land and the beach; none on the mountains for now)
/// that only modulates the brightness of the terrain in the high
/// frequency band. The colors of the original stay: the mean of the modulation is 0 on every scale. Next to the HD
/// buildings (4 texels per world pixel) the original terrain looks coarser; this layer brings the
/// ground towards the same density of detail. Zoomed in (zoom 3) it is finer and more visible, zoomed out (zoom 0.5)
/// calm.
///
/// Display only, part of the terrain surface (terrainSurface::DrawScope draws it, own switch terrain_detail in the
/// graphics mod settings). Game independent: the caller says which kind of ground a terrain is.
///
/// How: one tileable texture (DETAIL_TEXTURE_SIZE texels, R: grain; G, B and A free) with
/// all mipmap levels, created on the CPU from an integer hash (the same on every platform). The shader samples it in
/// three layers fixed to the world (fine, middle, coarse; each on a lattice whose number of repeats over the map is an
/// integer, so it wraps with the map, the middle and coarse ones rotated so no layer lines up with another) and adds
/// the channels with weights by the kind of ground. Mipmaps filter what is smaller than a screen pixel: no aliasing,
/// no flicker when scrolling. The patches of the coarse layer and the lichen are what it shows.
namespace graphicsMod::terrainDetail {

/// Setting "terrain_detail": 0 off, 1 subtle, 2 default, 3 strong (MAX_LEVEL)
constexpr unsigned DEFAULT_LEVEL = 2;
void setLevel(unsigned level);
unsigned getLevel();
/// Far zoom simplification (FrameContext::farZoomKeep, set by the terrain hook per frame): share of the detail kept,
/// 1 full, 0 none (drawn as with the detail off)
void setFarKeep(float keep);
float getFarKeep();
/// Setting "terrain_detail_style": how busy the detail is next to the HD buildings (the realistic
/// grain everywhere makes the picture restless next to the drawn buildings; the ground is calmer than objects)
enum class Style : uint8_t
{
    Fine,    ///< grain in every layer as first introduced
    Calm,    ///< fine grain and micro contrast halved, calm zone around objects on the ground (default)
    Painted, ///< soft painted shapes instead of grain (terrainPaint), the dithering of the original smoothed
    Matte    ///< full grain plus micro shadows and clumps of grass against the plastic sheen (terrainMatte), the
             ///< dithering of the original not softened zoomed in
};
constexpr unsigned DEFAULT_STYLE = 1;
constexpr unsigned MAX_STYLE = 3;
void setStyle(unsigned style);
unsigned getStyle();
/// Setting "terrain_zoom_soft": softening of the dithering of the original texture zoomed in (up to a world pixel per
/// screen pixel), independent of the style; 0 off (as before), 1 subtle, 2 default candidate (wider taps zoomed in), 3
/// strong (the wasteland ground looks pixelated at a GUI scale of 300 % without it)
constexpr unsigned MAX_ZOOM_SOFT = 3;
void setZoomSoft(unsigned level);
unsigned getZoomSoft();
float getZoomSoftStrength(unsigned level);
float getZoomSoftWidening(unsigned level);
/// Factor of the fine terms (lichen) and of the coarse terms (patches) at a style
float getFineGain(unsigned style);
float getCoarseGain(unsigned style);
/// Share of the detail taken away where the calm attribute is 1 (a node with a building, flag or road), 0: no calm zone
float getCalmZone(unsigned style);
/// Calm attribute per vertex: texture coordinate unit (x component) the terrain surface reads it from, 0 (full detail)
/// where no array is bound
constexpr unsigned CALM_UNIT = 6;
/// Calm value of a node from whether the game shows something on it and on how many of its 6 neighbours
float getNodeCalm(bool occupied, unsigned occupiedNeighbours);

/// Factor of the weights at a level (0 at level 0)
float getLevelGain(unsigned level);
/// Share of the smoothly magnified terrain texture at a level (zoomed in; 0 at level 0)
float getSmoothing(unsigned level);
/// True if the detail is drawn with the terrain surface (level > 0; the terrain surface itself decides if it is shown)
bool isOn();

/// Kind of a terrain by its landscape (number in the original game: 0 greenland, 1 wasteland; winter: the winter
/// world) and the number of the terrain in the original game (s2Id). Water, lava, swamp, snow, ice and the whole winter
/// world get None, the pastures of the wasteland Steppe.
Kind getKind(unsigned landscape, bool winter, uint8_t s2Id);

/// Weights of the terms of the detail per kind (relative brightness change at +-1 of a term, before the level gain)
struct Weights
{
    float patches; ///< patches of a few world pixels (coarse grain): earth, lichen
    float lichen;  ///< lighter speckled patches (rock)
};
const Weights& getWeights(Kind kind);

/// Brightness of the detail by the size of a screen pixel in world pixels (footprint): 1 zoomed in, calm zoomed out
/// (zoom 1: 1 world pixel per screen pixel; zoom 3: 1/3; zoom 0.5: 2)
float getZoomGain(float footprint);

/// Size of the texture (texels per side) and its layers
constexpr unsigned DETAIL_TEXTURE_SIZE = 256;
constexpr unsigned NUM_LAYERS = 3;
const std::array<Layer, NUM_LAYERS>& getLayers();
/// Texture coordinates of a layer as a 2x2 matrix (row major) applied to the ground position: repeats of the texture
/// over the map are integers (periodPx: size of the map in ground pixels), so the layer wraps with the map
std::array<float, 4> getUvMatrix(const Layer& layer, const std::array<float, 2>& periodPx);

/// Texture with all mipmap levels, level 0 first (RGBA, size >> level per side)
std::vector<std::vector<uint8_t>> makeTexture(unsigned size = DETAIL_TEXTURE_SIZE);
/// Mean of each channel of a level (0..1), subtracted by the shader so the mean of the detail is 0
std::array<float, 4> getChannelMeans(const std::vector<uint8_t>& level);

/// GLSL 1.20: uniforms and the functions float terrainDetail(vec2 ground, float footprint), the relative change of the
/// brightness (with the style Painted from float terrainPaint(vec2 g)), vec3 terrainSmooth(...), the smoothly magnified
/// texture, vec3 terrainSoft(...), the texture with the dithering of the original softened (style Painted), and vec3
/// terrainMatte(vec3 color, vec2 ground, float footprint), the color with micro shadows, clumps and their tone (style
/// Matte, uniform uMatteOn); placed in the fragment shader of the terrain surface before main
const char* getGlsl();

/// While drawing terrain: the calm attribute per vertex (one float per vertex, parallel to the vertex arrays drawn) on
/// CALM_UNIT; nothing if data is nullptr
class CalmScope
{
public:
    explicit CalmScope(const float* data);
    ~CalmScope();
    CalmScope(const CalmScope&) = delete;
    CalmScope& operator=(const CalmScope&) = delete;

private:
    bool active_;
};

/// Texture units of the detail texture and of the painted texture (style Painted) or the matte texture (style Matte,
/// never both) while terrain is drawn
constexpr unsigned TEXTURE_UNIT = 6;
constexpr unsigned PAINT_TEXTURE_UNIT = 7;

/// For terrainSurface::DrawScope: sets the uniforms of the detail of a kind in the current program (locations by
/// name) and binds the texture on TEXTURE_UNIT. Returns false (uniform uDetailOn = 0) if off or kind None.
/// textureExtent: largest texture coordinates of the terrain in the texture bound on unit 0 (its region in it); with
/// it the texture is magnified smoothly zoomed in (terrainSmooth in the GLSL), {0, 0}: not (e.g. edge textures)
bool apply(unsigned program, Kind kind, const std::array<float, 2>& periodPx,
           const std::array<float, 2>& textureExtent = {{0.f, 0.f}});

} // namespace graphicsMod::terrainDetail
