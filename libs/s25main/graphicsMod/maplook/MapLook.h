// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "DrawPoint.h"
#include <array>
#include <cstddef>
#include <optional>
#include <vector>

namespace graphicsMod::frame {
struct FrameContext;
struct SpriteArrays;
} // namespace graphicsMod::frame

/// Map look of the far view (setting map_look): the further out the view, the more the world is drawn like a map.
/// The features too small to be seen there fade out (frame::FrameContext::farViewKeep), the colours of the ground and
/// of the nature on it grow paler towards a warm grey with a little more contrast, strongly coloured pixels (player
/// colours) keep more of their colour. The buildings, flags and figures keep their colours, the roads most of theirs
/// and a faint warm light, so the networks the roads span stand out. The boundary stones and flags glow softly in the
/// colour of their player, the glows of the stones of a border join to a band of light. Stages: 1 only the features
/// fade out, 2 a subtle map, 3 a strong map. Its share follows the zoom of the view (frame::FrameContext::farViewShare)
/// between the zooms where it starts and is full (farViewRange), the glow sets in further in (farViewGlowShare).
///
/// Display only: nothing here goes into game state, savegames, replays or network. Shown only with the new look.
namespace graphicsMod::mapLook {

/// Highest stage of the setting map_look
constexpr unsigned MAX_STAGE = 3;
/// Stage from which the world is drawn as a map (colours and glow), below only the features fade out
constexpr unsigned FIRST_MAP_STAGE = 2;

/// Highest stage of the setting map_look_roads (light of the roads)
constexpr unsigned MAX_ROAD_STAGE = 4;

/// Style of the map the world turns into (setting map_look_style)
enum class Style
{
    /// The ground and the nature grow paler towards a warm grey with a little more contrast (not chosen by the setting)
    PalerWorld,
    /// The landscape drawn in ink on parchment, the water light and hatched (MapLook.sepia.glsl, only in the shader)
    SepiaPlan,
    /// The colours of the world stay as they are, only the glow and the light of the roads are added
    GlowOnly,
    /// The blueprint view of the far view: the map in slate blue, the objects toned (MapLook.blueprint.glsl, chosen by
    /// the view, not by the setting)
    Blueprint
};
/// Style chosen now: the sepia plan or only the glow
Style getStyle();

/// Look of a stage at the full far view
struct Params
{
    /// Share of the colour (chroma) the world keeps: 1 as before, 0 grey
    float colour;
    /// Contrast of the brightness around the middle grey: 1 as before
    float contrast;
    /// Share of their colour the pixels in the colour of a player keep at least
    float colourKept;
    /// Opacity of the glow of the boundary stones and flags at their centre (added light)
    float glow;
    /// Share of their colour the roads keep at least
    float roadKept;
    /// Warm light added onto the middle of the roads
    float roadGlow;
};
/// Light of the roads at a stage of the setting map_look_roads: from none (0) to strong (MAX_ROAD_STAGE)
struct RoadLight
{
    /// Light added onto the middle of the roads at the strong map stage
    float strength;
    /// Radius of the light at least on the screen in pixels: far out it would shrink to a line as narrow as the road
    float screenRadius;
};
RoadLight getRoadLight(unsigned roadStage);
/// Parameters of a stage with the light of the roads of roadStage (no change for the stages below FIRST_MAP_STAGE)
Params getParams(unsigned stage, unsigned roadStage);
/// Parameters of a stage at a share of the far view (colours and roads) and a share of its glow: from no change
/// (shares 0) to those of the stage (shares 1)
Params getParams(unsigned stage, unsigned roadStage, float share, float glowShare);

/// Saturation of an sRGB colour (channels 0..1): (max - min) / max, 0 for black
float getSaturation(const std::array<float, 3>& rgb);
/// sRGB colours (channels 0..1)
using Colours = std::vector<std::array<float, 3>>;
/// Most player colours the colour pass keeps (the players of a game)
constexpr unsigned MAX_PLAYER_COLOURS = 8;
/// Share of the way from the colour of the map to its own colour a pixel keeps for the closest of the player colours:
/// 1 in the hue of a player colour and saturated, 0 far from all of them (the grass) or grey. Grey, white and black
/// player colours are left out, they have no hue to tell them apart.
float getPlayerShare(const std::array<float, 3>& rgb, const Colours& playerColours);
/// What covers a pixel (the masks of the colour pass): shares of a building, flag or figure, of the body of a road and
/// of the light of a road, and the light of the glow added (channels 0..1)
struct Cover
{
    float object = 0.f;
    float road = 0.f;
    float roadLight = 0.f;
    std::array<float, 3> glow = {0.f, 0.f, 0.f};
};
/// The colour of an sRGB pixel with the map look of params in the style PalerWorld (the shader of the colour pass does
/// the same per pixel). In the style GlowOnly the colour stays and only the light is added.
std::array<float, 3> applyColour(const std::array<float, 3>& rgb, const Params& params, const Colours& playerColours,
                                 const Cover& cover = {}, Style style = Style::PalerWorld);

/// One light of the glow: a line from (x - dx, y - dy) to (x + dx, y + dy) in world pixels of the view (as drawn), a
/// point for dx = dy = 0, its light falling off within radius world pixels of it, its share of the opacity of the
/// glow and the colour of its player (0xAARRGGBB, alpha ignored). Where lights overlap the brightest one counts.
struct Light
{
    float x, y, dx, dy, radius, strength;
    unsigned color;
    /// A boundary stone: part of the band of a border
    bool isBorder = false;
};

/// Radius of the glow of a boundary stone in world pixels. The stones of a border stand half a node apart (28 pixels),
/// the glow of a stone between two nodes reaches from node to node: the glows join to a band of twice this width.
constexpr float STONE_RADIUS = 15.f;
/// Share of the opacity of the glow of a boundary stone (the full glow)
constexpr float STONE_GLOW = 1.f;
/// Radius of the glow of a flag in world pixels
constexpr float FLAG_RADIUS = 12.f;
/// Centre of the banner of a flag from its foot in world pixels: the cloth waves right of the pole near its top. The
/// player coloured pixels of the flags of every nation, type and animation step lie within 1.5 pixels of it.
constexpr float FLAG_BANNER_X = 6.f;
constexpr float FLAG_BANNER_Y = -24.f;
/// Share of the opacity of the glow of a flag against that of a stone
constexpr float FLAG_GLOW = 0.7f;
/// Radius of the light of the roads in world pixels (their bodies reach 3 to 4 pixels from their lines), at least
/// RoadLight::screenRadius on the screen
constexpr float ROAD_LIGHT_RADIUS = 8.f;

/// The world view starts the objects of a frame: the lights and the objects of the frame before are gone. The terrain
/// is drawn at the pixels of the map, the objects mapOffset before them (the offset of the view).
void beginObjects(const frame::FrameContext& context, const DrawPoint& mapOffset);
/// The world view ends the objects of a frame: no sprite drawn after is collected until the next beginObjects (the
/// sprites of windows and menus would else pile up, after the game for good)
void endObjects();
/// The glow of the far view is shown in this frame: the lights of the stones and flags drawn are collected
bool isGlowing(const frame::FrameContext& context);
/// The colours of the far view are shown in this frame: the roads and the objects that keep their colours are
/// collected
bool isColouring(const frame::FrameContext& context);
/// The far view is shown in this frame and keeps the colours of the world (below the stages of the map): its neutral
/// ground in the mask of the look keeps the layers of the terrain (water, lava, ways), so the look treats them as near
bool keepsGroundLayers(const frame::FrameContext& context);
/// How the glow of a border runs: a solid band, or dashes, one in the middle of each step between two nodes
enum class BorderLine
{
    Solid,
    Dashed
};
/// A boundary stone with its foot at (x, y) of a player with color is drawn (only on visible nodes). A stone between
/// two nodes glows along the border from one to the other: (dx, dy) from its foot to one of them, 0 on a node.
void addStone(const frame::FrameContext& context, float x, float y, float dx, float dy, unsigned color,
              BorderLine line = BorderLine::Solid);
/// A flag with its foot at (x, y) of a player with color is drawn
void addFlag(const frame::FrameContext& context, float x, float y, unsigned color);
/// Lights collected in this frame
const std::vector<Light>& getLights();

/// The terrain of the image starts its roads: those of the frame before are gone. True if they are collected.
bool beginRoads(const frame::FrameContext& context);
/// What a piece of road lies on: a waterway has no body on the water, only its light
enum class RoadBed
{
    Ground,
    Water
};
/// A piece of road from (x1, y1) to (x2, y2) in pixels of the map as the terrain draws it, after beginRoads returned
/// true, with the share of the light of the roads it gets (1: the light of the stage of map_look_roads; at most
/// roadTraffic::getLightScale of the stage of map_look_traffic) and the share of the width of that light (1: the
/// width of the frame, above 0)
void addRoad(float x1, float y1, float x2, float y2, float lightShare, float widthShare = 1.f,
             RoadBed bed = RoadBed::Ground);
/// Number of pieces of road collected in this frame
size_t getNumRoads();
/// Radius of the light of the roads of roadStage in world pixels at screenPerWorld screen pixels per world pixel (zoom
/// times the screen pixels per pixel of the view): ROAD_LIGHT_RADIUS, at least its screenRadius on the screen
float getRoadLightRadius(float screenPerWorld, unsigned roadStage);
/// A sprite of the objects of the image is drawn from these arrays (numVertices vertices, 2 floats each; nullptr: the
/// vertex arrays set in GL) with texture, its alpha test at minAlpha. Kept for the colour pass if what is drawn now
/// keeps its colour (buildings, flags, figures) and the far view is shown. fadeShare: the share of a frame of a
/// blended sway in its crossfade (treePace::getDrawnFadeShare), empty for a sprite drawn alone.
void addSprite(unsigned texture, int numVertices, float minAlpha, const frame::SpriteArrays* arrays,
               std::optional<float> fadeShare = std::nullopt);
/// The plan look gives a highlighted object its own colours by its cover: none up to KEPT_FROM, all of them
/// 1 / KEPT_GAIN above it
constexpr float KEPT_FROM = 0.35f;
constexpr float KEPT_GAIN = 3.f;
/// The cover of a frame with this share in the crossfade of two: the covers of both add up to 1, and alone its colours
/// come in evenly with the share (but for the first and the last tenth), not only in the third of the way the gain of
/// the plan look spans
float getFadeCover(float fadeShare);
/// What is drawn from now on (until it is called again with false) is highlighted: in the blueprint view it keeps its
/// colour while the other objects are toned. pulseLevel: the level of its pulse from 0 to 1 (a workshop of the
/// workshops view, workshops::getPulseLevel), into the blue of the cover where it is drawn. share: how much it is
/// highlighted, above 0 to 1 (1 all of its colours and the full shimmer round it), into the red of the cover
void setHighlight(bool isHighlighted, float pulseLevel = 0.f, float share = 1.f);
/// Number of sprites kept in this frame
size_t getNumSprites();
/// The far view makes the mask of the look neutral ground: draws the buildings, flags and figures kept in this frame
/// with their layers into the red channel of the mask bound now (in the matrices of the objects), so the look keeps
/// treating them as such. Does nothing while no far view is shown.
void drawObjectLayers();

/// After the world look: draws the colours of the map onto the world drawn into the bound framebuffer (the viewport,
/// at the origin) with the glow of the lights collected (in the matrices of the objects). Does nothing below the first
/// map stage, without the new look or without the GL functions it needs, and in the mask pass of the look (what the
/// image collected stays for the world look after it).
void apply(const frame::FrameContext& context);

/// What the colour pass of apply asks of the views of the far view (graphicsMod::farView) beyond their overlay. Defined
/// by the adapter (FarViewHooks.cpp), which knows the views, so the map look knows none of them.
struct PlanHooks
{
    /// Sets the uniforms of the views in the colour program (bound) for the style drawn, every frame
    void (*upload)(unsigned program, Style style);
    /// Unbinds what upload bound, after the colour pass drew
    void (*unbind)();
};
const PlanHooks& getPlanHooks();

} // namespace graphicsMod::mapLook
