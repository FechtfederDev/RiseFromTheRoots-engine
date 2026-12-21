// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace graphicsMod::frame {
struct FrameContext;
}

/// Water surface of the graphics mod: water terrain is drawn with a GLSL shader (waves from noise in world
/// coordinates, sun glints, shallow water and foam at the shore) instead of the palette-animated texture.
///
/// Display only: nothing in game state, savegames, replays or network changes. The water belongs to the world look
/// and is shown only while the world look is shown (the look key switches both, FrameContext::isLookActive), and
/// while its own switch (water in the graphics mod settings) is on. Without it, when the OpenGL driver lacks
/// shaders or when built without the CMake option RTTR_WATER_SHADER, water is drawn as before.
///
/// Game independent: the terrain renderer provides the triangles (2 per map node as in TerrainRenderer), which of
/// them are water, and binds its own vertex arrays. The shader reads the vertex position (world pixels), the vertex
/// color (shading, fog of war) and, on texture unit 1, the distance to the shore.
namespace graphicsMod::riverFlow {
class Field;
}

namespace graphicsMod::waterSurface {

/// Switch of the graphics mod (setting "water"), default on
void setEnabled(bool enabled);
bool isEnabled();
/// The defaults of the settings below come from the register (graphicsMod/water/switches.inc), they have no constant
/// of their own here.
/// Style (setting "water_style"): 0 first version (bright), 1 somewhat darker, 2 clearly darker and muted, 3 as 2 with
/// a more natural sea in the greenland (SEA_STYLE): the depth fades smoothly and varies slowly over large areas instead
/// of bands along the shore, the sand shows through the shallow water in front of beaches with a slow net of light on
/// it (caustics). Winter and wasteland keep stage 2.
constexpr unsigned MAX_STYLE = 3;
/// Stage of the natural sea (see MAX_STYLE)
constexpr unsigned SEA_STYLE = 3;
void setStyle(unsigned style);
unsigned getStyle();
/// Wave trains (setting "water_waves"): 0 none, 1 rare trains of stronger waves, 2 more and stronger trains with foam
/// on the crests. Placed by slowly drifting noise in world coordinates, so they come and go. 3 (prototype) swell of the
/// open sea instead of the trains: a few long, slow, irregular waves, whitecaps only on the steepest crests.
constexpr unsigned MAX_WAVES = 3;
/// Stage of the swell of the open sea (see MAX_WAVES)
constexpr unsigned SWELL_WAVES = 3;
void setWaves(unsigned waves);
unsigned getWaves();
/// Depth (setting "water_depth"): 1 open water darker only as far as dark figures on it keep their contrast (content
/// prefilter), 2 dark further out and in small lakes, the deep sea much darker (default)
constexpr unsigned MIN_DEPTH = 1;
constexpr unsigned MAX_DEPTH = 2;
void setDepth(unsigned depth);
unsigned getDepth();
/// Swamp (setting "water_swamp"): the swamp of the greenland (land that cannot be walked on, shown as
/// green-blue water in the original) is drawn as water, brown, standing, shallow and very slow, and joins open water
/// next to it as one surface (only the color changes). 0: the original swamp, 1..MAX_SWAMP styles (SWAMP_STYLES).
/// Only with the coast (terrain_blend 2), the caller decides (TerrainHook).
constexpr unsigned MAX_SWAMP = 3;
void setSwamp(unsigned swamp);
unsigned getSwamp();
/// Ice floes (setting "water_floes", on by default): 1 draws a few single floes of the ice of the ground where the
/// share of floes of the corners says (a shore distance built with the floes as its share, ShoreDistance::isFloeShare),
/// instead of the floes of the texture; they keep their place and only sway a little. Only with the coast
/// (terrain_blend 2), the caller decides (TerrainHook).
unsigned getFloes();
/// Drift ice (setting "water_floes_pack", on by default, only with water_floes): loose floes of many sizes scattered
/// over the fields of ice floes with open water between them, few and small ones at the edge of a field, larger ones
/// reaching over the nodes deep in large fields, and calm water there. from: share of floes around (the share of the
/// corners, "water_floes_pack_from" in percent) from which large floes form; largestPx: size of the largest floes in
/// world pixels ("water_floes_pack_px"); cover: share of the water covered where the field is full
/// ("water_floes_pack_cover" in percent). Off: on = false, the rest 0
struct FloePack
{
    bool on;
    float from;
    float largestPx;
    float cover;
};
FloePack getFloePack();
/// The ice the floes are made of: the HD ground of the ice terrain (texture 0: none, the floes take the mean color)
struct FloeIce
{
    unsigned texture = 0;
    /// Ground position (world pixels, y on the ground plane) -> uv of the texture (row major 2 x 2, hdGround::Lattice)
    std::array<float, 4> uv = {};
    /// Factor on the color of the texture (the tint of the HD ground) and the mean color of the ice with it
    std::array<float, 3> tint = {{1.f, 1.f, 1.f}};
    std::array<float, 3> mean = {{0.24f, 0.5f, 0.72f}};
};
/// Width of the wet band on the land at the coast (setting "water_wet"): 0 narrow, 1 to 3 wider (COAST_WET_STAGES), at
/// stage 3 the grass shore as wide as the narrow beach and the beach about twice as wide; WET_NARROW_BEACH the grass
/// shore as at 3 and the beach as narrow as at 0. A key of the settings file without a menu item (default 3).
constexpr unsigned MAX_WET = 4;
constexpr unsigned WET_NARROW_BEACH = 4;
void setWet(unsigned wet);
unsigned getWet();
/// Coast profile of the mud shore of the wasteland (CoastProfile::wet, wetDark). The mud shader draws no wet band.
constexpr float MUD_WET_WIDTH = 0.1f;
constexpr float MUD_WET_DARK = 0.3f;
/// Where the mud meets the sand (setting "water_mud_shore"): without it a light stripe lies right at the contact
/// edge; with it the water flows a little into the beach and is transparent there. Cause of the stripe: the olive
/// brown "wet rim" the mud shader mixed into the water colour wherever the shore distance is under 0.06 (all of the
/// water layer on the land triangles), lighter than the mud and the dark wet band beside it. 0 as before (bit
/// identical), 1 without that rim, 2 and 3 also a soft, translucent edge: the water line fades over `soft` more of
/// the share of the layer (on the land side, so the water flows into the beach) and is only `clear` transparent at
/// the front, opaque again beyond SHORE_CLEAR_SPAN times the width (the dark wet band shows through, the sand
/// behind it). The surge of the coast moves the line as before, nothing new in the time.
constexpr unsigned MAX_MUD_SHORE = 3;
// BEGIN MUD SHORE STAGES (parsed by external benchmarks)
struct MudShoreStage
{
    float rimOff; ///< 1: no light rim at the shore
    float soft;   ///< extra width of the soft edge (share of the water layer)
    float clear;  ///< transparency at the front of the water (0 opaque)
};
constexpr std::array<MudShoreStage, MAX_MUD_SHORE + 1> MUD_SHORE_STAGES = {
  {{0.f, 0.f, 0.f}, {1.f, 0.f, 0.f}, {1.f, 0.07f, 0.4f}, {1.f, 0.13f, 0.6f}}};
// END MUD SHORE STAGES
void setMudShore(unsigned stage);
unsigned getMudShore();
/// Sunken mud of the wasteland (setting "water_mud_bank"): the mud lies below the land. Its line follows the smooth
/// surf distance (ShoreDistance::getSurfTexture) instead of the shares of the layer, so it has no corners at the edges
/// of the triangles. Above it a narrow bank, wide where it faces the viewer, narrow where it faces away, darker towards
/// the mud and lit by the sun, with a light lip at its top and thin lines of former levels; the mud at its foot is
/// shaded. widthPx: width of the bank facing the viewer in world pixels ("water_mud_bank_width_px"); shade: shading
/// ("water_mud_bank_shade_percent" as a share); rings: number of lines ("water_mud_bank_rings"); ringSpacingPx: their
/// spacing in world pixels ("water_mud_bank_ring_spacing_px"); lipShare: share of the dry lip toned over the ground
/// ("water_mud_bank_lip_percent", 0 = no lip); softPx: softness of the transition from the bank to the ground in world
/// pixels ("water_mud_bank_soft_px"); vary: variation of width, shading and lip along the shore as a share
/// ("water_mud_bank_vary_percent"). Off: on = false, the rest 0
struct MudBank
{
    bool on;
    float widthPx;
    float shade;
    float rings;
    float ringSpacingPx;
    float lipShare;
    float softPx;
    float vary;
};
MudBank getMudBank();
/// Natural coast (setting "water_natural" with its parts "water_natural_shallows", "water_natural_sea",
/// "water_natural_surf"): shallows: the ground shows through the shallow water at every kind of shore (sand, rock,
/// grass, swamp, the gravel of the winter), how far out and how clearly by the openness of the water (the sea fully,
/// lakes and rivers less, ponds keep their water color); sea: a fine ripple with glitter and whitecaps as narrow
/// streaks along the crests instead of patches; surf: the foam of the surf torn along the water line instead of even
/// lines of equal shore distance; calm ("water_natural_calm"): the waves, whitecaps and the surf grow with the fetch
/// of the wind (ShoreDistance::getNodeFetch), rivers and small lakes get a fine ripple, the open sea stays as it is;
/// stones ("water_natural_stones"): the waves respect the stones at the water (ShoreDistance::setStones), they end at
/// their foot with a seam of white water, run through the gaps and are calmer behind them; level
/// ("water_natural_level"): the water lies level, the light and dark the heights of the nodes under it give the terrain
/// (World::recalcShadow) leave the water inside, its rim keeps the shade of the land (ShoreDistance::setLevelShade);
/// rim ("water_natural_rim_percent"): what is left at least of the waves at the rim of ponds and calm water (share of
/// the open coast, 0..1), so a calm shore still laps a little; lake ("water_natural_lake_percent"): how open a large
/// lake is for the wind (share of the open sea, 0..1; ShoreDistance::getNodeBodyArea), the larger the lake the more of
/// it. The bounds of the calm in nodes: the fetch of the wind up to which the water is calm and from which it is open
/// ("water_natural_calm_fetch_nodes", "water_natural_open_fetch_nodes"), the sizes of a water from which it is a lake
/// and from which a large one ("water_natural_lake_from_nodes", "water_natural_lake_full_nodes"), the nodes over which
/// the waves of a lake fade out behind a strait ("water_natural_lake_fade_nodes"; ShoreDistance::setLakeReach); the
/// seconds a cycle of the surge takes at calm inland water ("water_natural_rim_period_s", the sea FLOW_PERIOD_S,
/// getNaturalCalmPace). The mud of the wasteland stays opaque. Off: all false, rim, lake, bounds and period 0
struct NaturalCoast
{
    bool shallows;
    bool sea;
    bool surf;
    bool calm;
    bool stones;
    bool level;
    float rim;
    float lake;
    float calmFetchNodes;
    float openFetchNodes;
    float lakeFromNodes;
    float lakeFullNodes;
    float lakeFadeNodes;
    float rimPeriodS;
};
NaturalCoast getNaturalCoast();
/// Toxic look of the mud of the wasteland (setting "water_toxic"): now and then a bubble bursts on the surface or a
/// small fountain of gas appears, rare, random, fixed to the world, no noise in a still image, no effect on the game.
/// 0 as before (bit identical), 1 subtle, 2 clear, 3 strong. Events: the ground is divided into cells
/// of TOXIC_CELL_PX ground pixels, a share of them (TOXIC_STAGES.share) hosts an event in a cycle of
/// TOXIC_PERIOD_S seconds (random per cell and cycle: spot, kind, size), which lasts TOXIC_BUBBLE_S or TOXIC_JET_S
/// seconds. Only mud, not at the shore (faded in between TOXIC_SHORE_NODES and TOXIC_SHORE_NODES +
/// TOXIC_SHORE_FADE_NODES, small lakes included), drawn under figures and waterways.
constexpr unsigned MAX_TOXIC = 3;
struct ToxicStage
{
    float share;    ///< share of the cells that host events
    float strength; ///< opacity factor of the effects
    float fountain; ///< share of the events that are fountains (the others are bubbles)
    float size;     ///< size factor
};
// BEGIN TOXIC STAGES (parsed by external benchmarks)
constexpr std::array<ToxicStage, MAX_TOXIC + 1> TOXIC_STAGES = {
  {{0.f, 0.f, 0.f, 1.f}, {0.14f, 0.8f, 0.25f, 1.f}, {0.3f, 1.f, 0.35f, 1.25f}, {0.55f, 1.f, 0.45f, 1.5f}}};
constexpr float TOXIC_CELL_PX = 160.f;
constexpr float TOXIC_PERIOD_MIN_S = 9.f;
constexpr float TOXIC_PERIOD_MAX_S = 17.f;
constexpr float TOXIC_BUBBLE_S = 0.8f;
constexpr float TOXIC_JET_S = 1.1f;
constexpr float TOXIC_SHORE_NODES = 0.4f;
constexpr float TOXIC_SHORE_FADE_NODES = 0.6f;
// END TOXIC STAGES
/// Living mud (prototype): stages 4 and 5 of "water_toxic" keep the events of
/// stage 3 and add MUD_LIFE_STAGES[stage - MAX_TOXIC]. 4: the mud flows viscously in slow swirls, marbled in poison
/// green, brown and black (flow map advection along the curl of a coarse noise), matte broad highlights. 5: also
/// drifting yellow green crusts and mats of algae that gather in bays and at the shore and slowly break up and grow
/// together, and groups of small bubbles whose viscous rings die out fast, with pauses between the groups.
constexpr unsigned MAX_TOXIC_LEVEL = 5;
struct MudLifeStage
{
    float flow;  ///< strength of the marbling and the matte highlights (0 off)
    float crust; ///< strength of the drifting crusts and mats (0 off)
    float rings; ///< strength of the bubbles with rings (0 off)
};
constexpr std::array<MudLifeStage, MAX_TOXIC_LEVEL - MAX_TOXIC + 1> MUD_LIFE_STAGES = {
  {{0.f, 0.f, 0.f}, {1.f, 0.f, 0.f}, {1.f, 1.f, 1.f}}};
void setToxic(unsigned stage);
unsigned getToxic();
/// Opacity of the white dashed line of the waterways (setting "water_route_alpha", so it is less prominent): 0 as
/// before, 1 half as opaque (default). A factor on the opacity of the zoom
/// (getWaterwayOpacity), shape, position and dashes stay.
constexpr unsigned MAX_ROUTE_ALPHA = 1;
constexpr std::array<float, MAX_ROUTE_ALPHA + 1> ROUTE_ALPHA_STAGES = {{1.f, 0.5f}};
void setRouteAlpha(unsigned stage);
unsigned getRouteAlpha();
/// Surf and open sea of the greenland (setting "water_surf"; breaking waves with white crests rolling onto the beach,
/// spray, an open sea with fine waves and glints): 0 as before (bit identical), 1..3 stronger (SURF_STAGES). Breaking
/// waves run in lines parallel to the shore towards it (lines of equal shore distance, ShoreDistance), in step with the
/// surge of the water line, break at SURF_BREAK_NODES and run out as foam; only at shores with open water in front of
/// them (ShoreDistance::getNodeSurf: no surf in ponds and narrow channels), weaker at grass shores than at beaches;
/// nothing far out (motion only close to the shore). The open water gets fine ripples with glints, from stage 2 also
/// lighter turquoise shallows and a bluer deep sea. The wasteland keeps its water (no surf there), winter only with
/// water_surf_winter. Stage SURF_LACE_STAGE (prototype: a foam with a grain, not a comic pattern) is stage 3 with its
/// foam as a lace (SURF_LACE_CELL_PX).
constexpr unsigned MAX_SURF = 4;
struct SurfStage
{
    float surf;   ///< height of the breaking waves and strength of their foam
    float spray;  ///< spray and white crests where the waves break
    float ripple; ///< fine ripples, sky reflections and glints on the open water
    float color;  ///< 0 colors as before, 1 turquoise shallows and a blue deep sea (towards the target image)
};
// BEGIN SURF STAGES (parsed by external benchmarks)
constexpr std::array<SurfStage, MAX_SURF + 1> SURF_STAGES = {{{0.f, 0.f, 0.f, 0.f},
                                                              {0.7f, 0.6f, 0.6f, 0.f},
                                                              {1.f, 1.f, 1.f, 0.6f},
                                                              {1.3f, 1.3f, 1.3f, 1.f},
                                                              {1.3f, 1.3f, 1.3f, 1.f}}};
/// Shore distance in nodes between two crests of the surf, crests per cycle of the surge (FLOW_PERIOD_S, a whole
/// number: the phase wraps without a jump; one crest per cycle reaches the water line when it runs up), distance
/// where they break, distance where the swell starts to show
constexpr float SURF_WAVE_NODES = 0.42f;
constexpr float SURF_PER_CYCLE = 1.f;
constexpr float SURF_BREAK_NODES = 0.5f;
constexpr float SURF_FROM_NODES = 1.7f;
/// Strength of the surf at a grass shore (a beach: 1)
constexpr float SURF_GRASS = 0.45f;
// END SURF STAGES
/// Swash (instead of breaking hard at the beach, the waves run up onto it a little): after a crest
/// of the surf reached the water line a thin, clear sheet of water with foam at its front runs up the sand and back,
/// the sand it leaves stays dark and wet and dries slowly. The water line itself stays (the logical shore stays
/// readable), the sheet is translucent. It runs a little further up the beach and further back
/// into the sea, above all at the corners (where the water would keep to the corner of the tile; no shifts at the
/// triangle edges): heights in nodes from the smooth surf distance (ShoreDistance::getSurfTexture) instead of
/// the share of the water layer, and the backwash runs below the mean line, where the water drains to a thin sheet over
/// wet sand. Close to land on all sides (a notch of the water at a corner) it drains first and furthest. Farthest run
/// past the mean water line in nodes at surf 1, how far the backwash drains below it in nodes at surf 1, largest factor
/// of the lobes of its front, share of the cycle of the surge it runs up, share at which it is back down, cycles the
/// wet sand takes to dry, extra width of the clear water at the front of the water line (CoastProfile::film), share of
/// the water layer per node (where its mean line lies in nodes), how much of the water drains
constexpr float SWASH_RUN = 0.36f;
constexpr float SWASH_DOWN = 0.2f;
constexpr float SWASH_LOBES = 1.45f;
constexpr float SWASH_UP = 0.3f;
constexpr float SWASH_BACK = 0.85f;
constexpr float SWASH_DRY = 1.2f;
constexpr float SWASH_FILM = 0.07f;
constexpr float SWASH_SHARE_PER_NODE = 0.55f;
constexpr float SWASH_DRAIN = 0.45f;
/// The sheet, its foam and the wet sand fade out by the smooth surf distance from SWASH_LAND - SWASH_LAND_FADE to
/// SWASH_LAND nodes into the land, before the water layer ends: it reaches at least the inradius of the hexagon around
/// a node (sqrt(3)/2 node spacings) beyond the border of the water triangles. No fade over the share of the layer: its
/// lines run along the triangle edges, the sheet would end there in a straight, hard line while the wave runs on; only
/// a guard over the last SWASH_LAYER_GUARD of the share. The foam of the water line runs on with the sheet.
constexpr float SWASH_LAYER_GUARD = 0.02f;
constexpr float SWASH_LAND = 0.75f;
constexpr float SWASH_LAND_FADE = 0.35f;
/// Bulges of the front of the swash in ground pixels (against a straight edge across a flat spit of sand at zoom 3:
/// where the height above the line hardly rises the front follows the line of equal phase of the surge,
/// straight over a hundred pixels). The lines of equal phase move across by up to this, fixed to the world, by the rate
/// of the phase per ground pixel: the same bulges on every beach, steady in time.
constexpr float SWASH_FRONT_BULGE_PX = 16.f;
/// The swash runs up beaches and grass shores, never up the rock of the mountains: share of rock of the land under it
/// (ShoreDistance::getSurfRockTexture, on land the share of rock around the nearest node) from which it thins out and
/// where it is gone. The surf at rocky shores (water_surf_rock) breaks in the water and bursts up at the water line.
constexpr float SWASH_ROCK_FROM = 0.2f;
constexpr float SWASH_ROCK_TO = 0.5f;
/// Foam of the surf (grainy and hard rather than soft): grain
/// of bubbles in ground pixels (fades out where it gets finer than a few screen pixels), half width of the edge of the
/// foam in units of its cover (before: 0.25), cover where it turns white (before: 0.5 with the soft edge), strength of
/// the grain at the edge (the same amount of foam as before, with holes and bubbles at its edge)
constexpr float SURF_GRAIN_PX = 3.f;
constexpr float SURF_FOAM_EDGE = 0.08f;
constexpr float SURF_FOAM_FROM = 0.44f;
constexpr float SURF_FOAM_GRAIN = 0.16f;
/// Lace of the foam (water_surf SURF_LACE_STAGE, prototype): instead of patches of a smooth noise cut at a threshold
/// the foam is a web of threads around holes, on cells of two sizes in ground pixels (fixed to the water carried by the
/// surge, a whole number across the map), dense and closed at the crest, threads with holes behind it that get thinner
/// with its age; the same for the foam carried by the swash, at its front and along the water line. Antialiased, its
/// mean cover where the cells get smaller than a few screen pixels.
constexpr unsigned SURF_LACE_STAGE = 4;
constexpr float SURF_LACE_CELL_PX = 9.f;
constexpr float SURF_LACE_FINE_PX = 4.f;
/// Share of the foam density that makes the lace: the cells and threads stay, only less of the surf is white
constexpr float SURF_LACE_DENS = 0.88f;
/// Single waves instead of rings (at small islands and lakes the surf does not fill the ring): reach of
/// the surf in nodes (SURF_FROM_NODES in the other stages), from which openness of the water it shows at all (ponds and
/// small lakes none, SURF_OPEN_FROM/TO map it), and the width of the step with which a wave breaks on a stretch of the
/// shore
constexpr float SURF_LACE_FROM_NODES = 1.25f;
constexpr float SURF_LACE_OPEN_FROM = 0.25f;
constexpr float SURF_LACE_GATE = 0.1f;
/// Number of distinct waves before their stretches of the shore repeat (the index of a wave modulo this)
constexpr unsigned SURF_LACE_WAVES = 16;
/// Body of the swash (setting "water_swash"; a clear sheet weakens the effect of a wave): 0 as before (bit
/// identical), 1..MAX_SWASH a bluer sheet that covers more, thick behind its front and thin at it, so it reads as a
/// wave of water and not as a film (no carpet of foam: the white stays small). Only with the surf (water_surf). Per
/// stage: how much more the sheet covers (its cover times 1 + cover * (0.5 + depth), at most SWASH_MAX_COVER), how far
/// its color goes from the light, clear film to the blue of the sea (in the shader SWASH_BLUE_THIN at its front,
/// SWASH_BLUE_THICK behind it), how much less the water at the front of the beach and the drained backwash clear up
/// while the swash runs.
constexpr unsigned MAX_SWASH = 3;
struct SwashStage
{
    float cover; ///< more cover of the sheet (0: as before)
    float blue;  ///< 0 the light, clear film as before, 1 the blue of the sea
    float keep;  ///< 0 as before, 1 the front of the water and the backwash stay as dense as the water
};
// BEGIN SWASH STAGES (parsed by external benchmarks)
constexpr std::array<SwashStage, MAX_SWASH + 1> SWASH_STAGES = {
  {{0.f, 0.f, 0.f}, {0.5f, 0.5f, 0.3f}, {1.f, 0.8f, 0.5f}, {1.5f, 1.f, 0.7f}}};
// END SWASH STAGES
constexpr float SWASH_MAX_COVER = 0.8f;
void setSwash(unsigned stage);
unsigned getSwash();
/// Surf at rocky shores (setting "water_surf_rock": where the water meets rock, the waves hit the land harder): 0 as
/// before (bit identical), 1..MAX_SURF_ROCK stronger. Where the
/// nearest shore is rock (mountain terrain, not the mountain meadow; ShoreDistance::getNodeRock) the surf is as strong
/// as at a beach or stronger, the water churns white along the rock, and once per cycle, when a crest reaches the water
/// line, a burst of white water shoots up the screen from the line over the water behind a rock that faces away and
/// falls back; on the land it stays at the foot of the rock (ROCK_FOOT), which stays wet until it dries. The swash
/// never runs up the rock (SWASH_ROCK_FROM). Fixed to the world and the cycle of the surge
/// (no flicker). Beaches and grass shores stay as they are. Only with the surf (water_surf). Per stage: strength of the
/// surf at rock (instead of SURF_GRASS), white water of the breakers, height of the burst in nodes, spray over it.
/// The burst starts ROCK_LEAD of the cycle before the crest reaches the line, has risen at ROCK_RISE and fallen back
/// at ROCK_FALL.
constexpr unsigned MAX_SURF_ROCK = 3;
struct RockSurfStage
{
    float surf;   ///< strength of the surf at rock (0: as before, rock counts as a grass shore)
    float burst;  ///< white water of the breakers along the rock and in their burst
    float height; ///< height of the burst in nodes
    float spray;  ///< spray over the burst
};
// BEGIN ROCK SURF STAGES (parsed by external benchmarks)
constexpr std::array<RockSurfStage, MAX_SURF_ROCK + 1> ROCK_SURF_STAGES = {
  {{0.f, 0.f, 0.f, 0.f}, {0.9f, 0.7f, 0.5f, 0.5f}, {1.2f, 1.f, 0.8f, 0.8f}, {1.5f, 1.3f, 1.1f, 1.f}}};
// END ROCK SURF STAGES
constexpr float ROCK_LEAD = 0.04f;
constexpr float ROCK_RISE = 0.08f;
constexpr float ROCK_FALL = 0.5f;
/// Rocks break the waves even in a sheltered bay: the strength of the surf at rock is at least ROCK_OPEN
constexpr float ROCK_OPEN = 0.7f;
/// The white water of a breaker and the wet rock it leaves stay at the foot of the rock: height above the mean line of
/// the swash in nodes up to which they reach on the land (the burst up the screen shows over the water only)
constexpr float ROCK_FOOT = 0.1f;
void setSurfRock(unsigned stage);
unsigned getSurfRock();
/// Water line under the swash (setting "water_swash_edge", against a visible edge under the water). The water layer of
/// the coast keeps lonely triangles and the middle of edges on their side, so its lines of equal value run along the
/// triangle edges and bend there; where the value is steep the meander of the line hardly moves it. Through the thin
/// sheet of the swash that showed as a straight, hard edge along the triangles (a V at a spit of sand). Where the swash
/// runs the line follows the smooth surf distance instead, like the swash itself (same mean line, same meander). 0 as
/// before (bit identical), 1 halfway, 2 the smooth line. Per stage: share of the smooth line, times the strength of the
/// swash. Only with the surf (water_surf).
constexpr unsigned MAX_SWASH_EDGE = 2;
constexpr std::array<float, MAX_SWASH_EDGE + 1> SWASH_EDGE_STAGES = {{0.f, 0.6f, 1.f}};
void setSwashEdge(unsigned stage);
unsigned getSwashEdge();
/// Flowing water of the rivers (setting "water_river" 2 and 3, graphicsMod::riverFlow; a river from the mountains
/// is more than a flat sheet of water). Where the field of the rivers has a flow, the waves run down the
/// river (a flowmap: two samples of the wave layers carried along the direction of the flow, half a cycle apart, each
/// faded out while its phase wraps) instead of surging towards the banks; whitewater where it runs steep (its wildness)
/// and streaks of foam along the banks, broken by a lace carried with the water. Per level: waves flow (0/1),
/// whitewater, foam along the banks. Levels 0 and 1 as before (1: no surf in the river).
struct RiverStage
{
    float flow, white, bank;
};
constexpr std::array<RiverStage, 4> RIVER_STAGES = {
  {{0.f, 0.f, 0.f}, {0.f, 0.f, 0.f}, {1.f, 0.75f, 0.6f}, {1.f, 1.f, 0.9f}}};
/// One cycle of the flow takes this many seconds (the water moves RIVER_SHIFT_PX ground pixels per cycle at full
/// strength, see the shader: about one node spacing per second)
constexpr double RIVER_PERIOD_S = 1.4;
/// Phase of the flow of the rivers at the given time, kept within [0, 1) with double precision
float getRiverPhase(double seconds);
/// Typical run of the swash past the mean water line in nodes (largest stage, without lobes)
constexpr float getSwashReach()
{
    return SWASH_RUN * SURF_STAGES[MAX_SURF].surf;
}
/// Open water in front of a shore: largest step distance within SURF_OPEN_ROUNDS nodes, no surf up to SURF_OPEN_FROM
/// nodes (ponds, narrow channels), full from SURF_OPEN_TO nodes
constexpr unsigned SURF_OPEN_ROUNDS = 8;
constexpr float SURF_OPEN_FROM = 2.f;
constexpr float SURF_OPEN_TO = 6.f;
void setSurf(unsigned stage);
unsigned getSurf();
/// True if built with RTTR_WATER_SHADER
bool isAvailable();
/// True if water drawn now uses the shader: available, switched on, the world look applies (see above) and the
/// shader did not fail so far.
bool isShown(const graphicsMod::frame::FrameContext& context);
/// The textures of the terrain were created anew (a new map): forget the colors read from the old ones (the new
/// textures may get the same GL names)
void forgetTextureColors();

/// A stone at the water (water_natural stones): its node and the ground it stands on, an ellipse around the node in
/// ground pixels (x as drawn, y unfolded: rows times frame::GROUND_Y_SCALE) with a semi-axis per side (front: towards
/// the viewer)
struct StoneFoot
{
    unsigned node = 0;
    float left = 0.f, right = 0.f, front = 0.f, back = 0.f;
};
/// True for the objects that count as stones for the waves (water_natural stones): granite, and of the decorations the
/// stones of the map (file 0xFFFF: pebbles 502, rock 504, rock formation 511, heaps of stones 551 to 555); never cacti,
/// bushes, grass or other decorations
bool isStoneDecoration(unsigned file, unsigned id);
/// The foot of a stone from the extent of its sprite around the node in world pixels (to the left, to the right,
/// above and below it): a little narrower than the sprite to the sides, in front at most to the bottom of the sprite,
/// behind as deep as the sprite is high (a flat pebble reaches not far back), never deeper than wide; at least minPx
/// to each side
StoneFoot getStoneFoot(unsigned node, float leftPx, float rightPx, float abovePx, float belowPx, float minPx);

/// Distance of each water triangle corner to the shore, as vertex attribute for the shader.
/// Map nodes are laid out as in RttR: rows of width nodes, odd rows shifted half a node to the right.
/// Triangle 2*i of node i has the corners (node, south west, south east), triangle 2*i+1 (node, south east, east).
class ShoreDistance
{
public:
    /// Nodes counted as shore distance 1 (shallow water and the coast colors of the shader lie within it)
    static constexpr unsigned UNIT_DISTANCE = 8;
    /// Distance counted up to this many nodes (open water further out gets darker up to about there)
    static constexpr unsigned MAX_DISTANCE = 24;
    /// Rounds of smoothing the distance over the neighbours (the corners of the hexagonal distance do not show)
    static constexpr unsigned SMOOTHING = 6;
    /// Largest drop of the smoothed distance below the steps (keeps the depth of small lakes)
    static constexpr float SMOOTHING_DROP = 0.75f;

    /// isWater[t]: triangle t is water. Size must be 2 * width * height.
    /// isIce (optional, same size): land triangle t is ice. Water under ice goes on, so an ice shore counts for the
    /// distance (flow and foam) but not for the lighter shallow water, which only land and beach shores get
    /// (getSmoothLandDistance).
    /// isSwamp (optional, same size): water triangle t is swamp (see setSwamp). Each node gets the share of swamp among
    /// the water triangles around it, blended over the neighbouring water nodes (SWAMP_BLEND_ROUNDS; nodes without
    /// water take the mean of their neighbours), the shader mixes the colors and the motion of water and swamp by it.
    /// nodeSand (optional, one per node): share of sand among the land triangles around the node, for the surf
    /// (getNodeSurf)
    /// nodeRock (optional, one per node): share of rock among the land triangles around the node, for the surf at
    /// rocky shores (getNodeRock, getSurfRockTexture)
    void build(unsigned width, unsigned height, const std::vector<bool>& isWater,
               const std::vector<bool>& isIce = std::vector<bool>(),
               const std::vector<bool>& isSwamp = std::vector<bool>(),
               const std::vector<float>& nodeSand = std::vector<float>(),
               const std::vector<float>& nodeRock = std::vector<float>());
    /// Surf at a node (water_surf): share of sand of the nearest shore (1 a beach, 0 grass; without nodeSand 0) and how
    /// open the water in front of it is (0 a pond or narrow channel, 1 open sea, see SURF_OPEN_FROM)
    std::array<float, 2> getNodeSurf(unsigned x, unsigned y) const
    {
        return {{surfNodes_[(y * width_ + x) * 2], surfNodes_[(y * width_ + x) * 2 + 1]}};
    }
    /// Surf distance (water_surf; a distance per triangle shifts the waves at its edges): signed Euclidean distance on
    /// the ground plane to the border between water and land triangles in node spacings (positive in water), within
    /// SURF_DISTANCE_RADIUS, as a texture of SURF_TEXELS texels per node spacing (rows: per row of nodes) over the
    /// whole map, repeating with it. The shader filters it with a cubic B-spline over 4 x 4 texels read exactly (RGBA8,
    /// the 16 bit on red and green; no filtering by the hardware, which keeps only 8 bits of a channel on some
    /// drivers): smooth everywhere, independent of the triangles (the step distance per corner, interpolated linearly
    /// per triangle, bent the crests at every edge), the corners of the triangles rounded off a little.
    static constexpr unsigned SURF_DISTANCE_RADIUS = 3;
    static constexpr unsigned SURF_TEXELS = 2;
    /// Row spacing of the nodes on the ground plane in node spacings
    static constexpr float SURF_ROW = 0.8660254f;
    /// Texture of the surf distance: 16 bit, 0.5 + 0.5 * distance / SURF_DISTANCE_RADIUS, rows from the top
    const std::vector<uint16_t>& getSurfTexture() const { return surfTexture_; }
    std::array<unsigned, 2> getSurfTextureSize() const { return surfTextureSize_; }
    /// Changes with every build (the shader uploads the texture again)
    unsigned getSurfSerial() const { return surfSerial_; }
    /// Rock of the nearest shore at a node (water_surf_rock): share of rock among the land triangles around the nearest
    /// shore node, spread over the water like the sand (getNodeSurf); 0 without nodeRock
    float getNodeRock(unsigned x, unsigned y) const { return rockNodes_[y * width_ + x]; }
    /// The same per texel of the surf distance (getSurfTextureSize, interpolated between the nodes), 0..255: the
    /// shader reads it from the blue channel of that texture
    const std::vector<uint8_t>& getSurfRockTexture() const { return surfRock_; }
    /// Fetch of the wind at a node (water_natural calm) in steps: the radius of the largest disc of water around it (a
    /// river about half its width, a lake about half its size, the open sea MAX_DISTANCE), smoothed over the water
    float getNodeFetch(unsigned x, unsigned y) const { return fetchNodes_[y * width_ + x]; }
    /// Rounds of smoothing the fetch over the water nodes (each spreads it by about 0.7 node spacings)
    static constexpr unsigned FETCH_SMOOTHING = 6;
    /// The fetch per texel of the surf distance as getSurfRockTexture, 0..255 for 0..MAX_DISTANCE: the shader reads
    /// it from the alpha channel of that texture
    const std::vector<uint8_t>& getSurfFetchTexture() const { return surfFetch_; }
    /// Fetch of the wind of the whole water a node belongs to (water_natural calm): the largest fetch of its connected
    /// water nodes (a pond small, a bay of the sea MAX_DISTANCE like the sea), a land node that of the water nearest
    /// to it. Water nodes are those off the shore (step distance 1 and more): a strait of a single row of
    /// triangles parts two waters
    float getNodeBodyFetch(unsigned x, unsigned y) const { return bodyFetchNodes_[y * width_ + x]; }
    /// Size of the whole water a node belongs to (water_natural lake): the number of its connected water nodes (not
    /// through straits, a lake and the sea behind a strait stay apart), a land node that of the water nearest to it
    float getNodeBodyArea(unsigned x, unsigned y) const { return bodyAreaNodes_[y * width_ + x]; }
    /// Base 2 logarithm of the size of a water in nodes that is 1 in the texture (getBodyFetchTexture)
    static constexpr float BODY_AREA_LOG2_MAX = 16.f;
    /// The same per node as an RGBA texture (getBodyFetchTextureSize), red 0..255 for 0..MAX_DISTANCE, green 0..255
    /// for the base 2 logarithm of the size 0..BODY_AREA_LOG2_MAX, blue 0..255 for the lake share (setLakeReach, 0
    /// before it); built with the surf, the blue channel again with each new reach (getBodyFetchSerial)
    const std::vector<uint8_t>& getBodyFetchTexture() const { return bodyFetch_; }
    std::array<unsigned, 2> getBodyFetchTextureSize() const { return {{width_, height_}}; }
    unsigned getBodyFetchSerial() const { return bodyFetchSerial_; }
    /// Large lakes (water_natural lake): sizes of a water in nodes from which it counts as a lake and from which
    /// fully, and the nodes over which the share of a lake fades out into the water behind a strait (a bay that is a
    /// water of its own, a pond at the end of a brook); 0 keeps every water apart
    struct LakeReach
    {
        float fromNodes;
        float fullNodes;
        float fadeNodes;
        bool operator==(const LakeReach& other) const
        {
            return fromNodes == other.fromNodes && fullNodes == other.fullNodes && fadeNodes == other.fadeNodes;
        }
        bool operator!=(const LakeReach& other) const { return !(*this == other); }
    };
    /// Sets the lake share per node: how much of a large lake its water is (0..1 by the size, getNodeBodyArea,
    /// logarithmic between the sizes of the reach), the largest along the water less 1 per fadeNodes edges, so the
    /// share falls off gradually behind a strait instead of ending there. Does nothing if the reach is the same
    void setLakeReach(const LakeReach& reach);
    float getNodeLakeShare(unsigned x, unsigned y) const
    {
        return lakeShareNodes_.empty() ? 0.f : lakeShareNodes_[y * width_ + x];
    }
    /// True if a node is water or a neighbour of a node with water (a stone there can stand at the water)
    bool isNearWater(unsigned x, unsigned y) const { return nearWater_[y * width_ + x] != 0; }
    /// The stones at the water (water_natural stones) as a field the shader reads, STONE_TEXELS per node spacing and
    /// per row, RGBA: signed distance to the nearest foot (0.5 on its border, STONE_RANGE_PX ground pixels to 0 and 1),
    /// how calm the water is in the lee of the stones (behind them, seen from the open water), how much the nearest
    /// foot faces the open water. Empty without stones; built anew only when the set changes
    void setStones(const std::vector<StoneFoot>& stones);
    const std::vector<StoneFoot>& getStones() const { return stones_; }
    const std::vector<uint8_t>& getStoneTexture() const { return stoneTexture_; }
    std::array<unsigned, 2> getStoneTextureSize() const { return {{width_ * STONE_TEXELS, height_ * STONE_TEXELS}}; }
    /// Changes with every new set of stones (the shader uploads the field again)
    unsigned getStoneSerial() const { return stoneSerial_; }
    /// Texels of the stone field per node spacing; ground pixels of its signed distance to each side of a foot; length
    /// of the lee behind a stone in ground pixels
    static constexpr unsigned STONE_TEXELS = 4;
    static constexpr float STONE_RANGE_PX = 40.f;
    static constexpr float STONE_LEE_PX = 90.f;
    /// Exact signed distance at a point of the ground plane (node spacings, x across, y down from node (0, 0))
    float getSurfDistanceAt(const std::vector<bool>& isWater, float px, float py) const;
    /// The distance as the shader samples it from the texture at a point of the ground plane
    float sampleSurfDistance(float px, float py) const;
    /// Floats per corner in getCornerSurf: sand, open water (getNodeSurf), position of the corner on the ground plane
    /// in node spacings (for the texture of the surf distance; the corners of a triangle are not wrapped apart)
    static constexpr unsigned SURF_FLOATS = 4;
    /// The same per triangle corner (SURF_FLOATS per corner, as getCornerValues), followed by the appended triangles
    const std::vector<float>& getCornerSurf() const { return surfCorners_; }
    /// True if any triangle is swamp
    bool hasSwamp() const { return !swampCorners_.empty(); }
    /// The share of swamp is a share of ice floes (built with the floes as "swamp", water_floes): drawn as floes
    void setFloeShare(bool floes) { floeShare_ = floes; }
    bool isFloeShare() const { return floeShare_; }
    /// Rounds of blending the share of swamp over the neighbouring water nodes: the swamp fades into open water over
    /// several nodes (a long, soft change from blue to brown)
    static constexpr unsigned SWAMP_BLEND_ROUNDS = 6;
    /// Share of swamp at a node (0 without swamp)
    float getNodeSwamp(unsigned x, unsigned y) const { return swampNodes_.empty() ? 0.f : swampNodes_[y * width_ + x]; }
    /// Share of swamp per triangle corner (as getCornerValues, 1 float per corner), empty without swamp
    const std::vector<float>& getCornerSwamp() const { return swampCorners_; }
    /// Level water (water_natural level): from the heights of the nodes (world pixels, as TerrainHook::getNodeHeights)
    /// per triangle corner the shade the terrain gives its node relative to level ground (getRelativeShade of
    /// getShadowOf) and how level the water lies there: 1 at the nodes with water all around, 0 at the shore, so the
    /// rim keeps the shade of the land; LEVEL_FLOATS per corner as getCornerValues, the appended triangles (1, 0).
    /// Taken at the build: a node levelled later (a building site at the shore) keeps it
    void setLevelShade(const std::vector<float>& heights);
    static constexpr unsigned LEVEL_FLOATS = 2;
    const std::vector<float>& getCornerLevel() const { return levelCorners_; }
    /// World pixels of height per step of altitude (HEIGHT_FACTOR of the game)
    static constexpr float ALTITUDE_PX = 5.f;
    /// The shadow the terrain gives a node from the heights around it (World::recalcShadow: 0..128, 64 level), heights
    /// in world pixels
    static unsigned getShadowOf(const std::vector<float>& heights, unsigned width, unsigned height, unsigned node);
    /// Shade of a node with this shadow relative to level ground (TerrainRenderer::updateVertexColor)
    static float getRelativeShade(unsigned shadow);
    /// Distance of a node to the nearest node touching a non-water triangle in steps, 0..MAX_DISTANCE
    unsigned getNodeDistance(unsigned x, unsigned y) const { return nodeDistance_[y * width_ + x]; }
    /// Smoothed distance in nodes (0 at the shore, at most MAX_DISTANCE), what the corners get
    float getSmoothDistance(unsigned x, unsigned y) const { return smoothDistance_[y * width_ + x]; }
    /// The same, but only land and beach shores count (not ice): the colors of shallow and deep water follow it.
    /// Without ice equal to getSmoothDistance.
    float getSmoothLandDistance(unsigned x, unsigned y) const { return smoothLandDistance_[y * width_ + x]; }
    /// Further triangles drawn after those of the nodes (e.g. edges between terrains), 3 values per triangle:
    /// 0 at the shore, negative: not drawn by the shader (e.g. an edge between two water terrains). landValues: the
    /// distance to land for the colors per corner in UNIT_DISTANCE (e.g. over ice), empty: the same as cornerValues.
    /// swampValues: share of swamp per corner (only used if built with swamp), empty: 0
    /// surfValues: SURF_FLOATS per corner as getCornerSurf, empty: 0
    void appendTriangles(const std::vector<float>& cornerValues,
                         const std::vector<float>& landValues = std::vector<float>(),
                         const std::vector<float>& swampValues = std::vector<float>(),
                         const std::vector<float>& surfValues = std::vector<float>());
    /// Smoothed distance in UNIT_DISTANCE (0..MAX_DISTANCE / UNIT_DISTANCE) per triangle corner, 3 floats per
    /// triangle, 2 triangles per node, followed by the appended triangles
    const std::vector<float>& getCornerValues() const { return corners_; }
    /// Direction to the nearest shore at a node on the ground plane (x, y * frame::GROUND_Y_SCALE): minus the gradient
    /// of the smoothed distance (nodes per node spacing), of length MAX_FLOW where the gradient reaches
    /// FULL_FLOW_GRADIENT, shorter where the distance hardly changes (middle of a channel, open water). Foam near the
    /// shore runs along it.
    std::array<float, 2> getNodeFlow(unsigned x, unsigned y) const
    {
        return {{flow_[(y * width_ + x) * 2], flow_[(y * width_ + x) * 2 + 1]}};
    }
    static constexpr float MAX_FLOW = 1.f;
    static constexpr float FULL_FLOW_GRADIENT = 0.3f;
    /// What the shader gets per triangle corner: smoothed distance as in getCornerValues, the direction to the shore
    /// (getNodeFlow) and the smoothed distance to land (getSmoothLandDistance, in UNIT_DISTANCE), 4 floats per corner,
    /// the appended triangles with (value, 0, 0, value)
    const std::vector<float>& getCornerAttributes() const { return attributes_; }
    /// Changes with every build and every appendTriangles (the arrays per corner are uploaded again)
    unsigned getSerial() const { return serial_; }
    unsigned getWidth() const { return width_; }
    unsigned getHeight() const { return height_; }
    /// Flow of the rivers on this water (graphicsMod::riverFlow, built by the caller when wanted; not owned): the
    /// shader stops the surf where the water flows (water_river) and shows the field in its data view
    void setRiver(const graphicsMod::riverFlow::Field* river) { river_ = river; }
    const graphicsMod::riverFlow::Field* getRiver() const { return river_; }

private:
    /// A new serial for a build of a shore distance, unique among all of them
    static unsigned nextSerial();

    unsigned width_ = 0, height_ = 0;
    const graphicsMod::riverFlow::Field* river_ = nullptr;
    std::vector<unsigned char> nodeDistance_;
    std::vector<float> smoothDistance_;
    std::vector<float> smoothLandDistance_;
    std::vector<float> flow_;
    std::vector<float> corners_;
    std::vector<float> attributes_;
    std::vector<float> swampNodes_;
    std::vector<float> swampCorners_;
    std::vector<float> levelCorners_;
    bool floeShare_ = false;
    std::vector<float> surfNodes_;
    std::vector<float> surfCorners_;
    std::vector<uint16_t> surfTexture_;
    std::vector<float> rockNodes_;
    std::vector<uint8_t> surfRock_;
    std::vector<float> fetchNodes_;
    std::vector<uint8_t> surfFetch_;
    std::vector<float> bodyFetchNodes_;
    std::vector<float> bodyAreaNodes_;
    std::vector<uint8_t> bodyFetch_;
    unsigned bodyFetchSerial_ = 0;
    /// Per node the directions (bit d for neighbour d) whose edge has water at it
    std::vector<uint8_t> waterEdges_;
    std::vector<float> lakeShareNodes_;
    LakeReach lakeReach_ = {0.f, 0.f, -1.f};
    std::vector<uint8_t> nearWater_;
    std::vector<StoneFoot> stones_;
    std::vector<uint8_t> stoneTexture_;
    unsigned stoneSerial_ = 0;
    std::array<unsigned, 2> surfTextureSize_ = {{0, 0}};
    unsigned surfSerial_ = 0;
    unsigned serial_ = 0;
    void buildSurfDistance(const std::vector<bool>& isWater);
};

/// Soft edge of the water at the shore (coast): instead of the hard triangle edge and the edge textures between water
/// and land, the water is one layer of the soft transitions of the terrain (terrainSurface::Transitions, the top
/// layer): the caller draws land on the water triangles next to the shore and the water again on top with its coverage,
/// on the land triangles next to the shore likewise. The water line meanders with noise fixed to the world and runs up
/// and back with the surge. How the water meets the land depends on the kind of shore (CoastProfile): a sandy beach
/// flat and scattered (bays, spits, thin water over the sand, a wide wet band with wet flecks, surge running far up),
/// grass steep and short (little run-up, a narrow wet band, a darker bank above the water), ice with a lip (a bright
/// rim on the ice, a narrow dark shadow in the water, a hard edge without steps, no surge). The coverage only depends
/// on the nodes and the world position, so neighbouring triangles fit and the edge is seamless. The water stays
/// readable as not buildable: its line lies at most SHORE_EDGE_MAX_REACH of a node spacing off the triangle edge.
constexpr float SHORE_EDGE_MAX_REACH = 0.46f;
/// Kind of shore: chosen per node by the terrain of the land around (share of sand and ice among the land triangles)
enum class ShoreKind
{
    Sand,
    Land,
    Ice
};
constexpr unsigned NUM_SHORE_KINDS = 3;
/// How the water meets a kind of shore, in units of the share of water among the soft triangles around (0.5 at a
/// straight shore, 0.5 share is one node spacing)
struct CoastProfile
{
    float line;    ///< water line when the surge is back
    float run;     ///< how far the surge runs up
    float amp;     ///< amplitude of the meander of the line (noise in [-1, 1])
    float soft;    ///< half width of the soft border of the water (at least what a screen pixel covers)
    float wet;     ///< width of the wet band on the ground above the highest line
    float wetDark; ///< how much darker the wet band gets
    float film;    ///< width of the thin, clear water at the front (flat beach: the ground shows through), 0 none
    float scatter; ///< 0: smooth meander, 1: scattered on several scales (bays, spits, wet flecks on the ground)
    float bank;    ///< strength of the darker bank just above the water (a steep shore)
    float lip;     ///< strength of the lip of ice: bright rim on the ice, dark shadow in the water
    float foam;    ///< breaking foam at the front (times the foam of the water profile)
    float broken;  ///< 1: the line follows the triangle edges and breaks like ice (edge of ice, below), 0: shares
};
/// Edge of ice (a smooth line of the shares looks like splines, rounds the corners of the ice and lets a fisher on an
/// ice node stand on water): the line follows the border of the water triangles (the logical border,
/// getShoreSignedDistance) and always lies on its water side, so everything logically ice shows as ice; the nodes on
/// the border keep a small area of ice around them (figures stand there). It breaks into angular pieces on several
/// scales like the rim of a floe: cells fixed to the world (the nearest of a random point per cell), each with a random
/// offset of the line and a random tilt, so within a cell the line runs straight at an angle and steps at the borders
/// of the cells. All in node spacings.
constexpr float ICE_EDGE_BIAS = 0.005f;
/// Radius of the area of ice kept around a node on the border
constexpr float ICE_NODE_RADIUS = 0.06f;
/// Scales of the breaks: cell size in ground pixels, largest offset of the line
struct IceBreak
{
    float cellPx;
    float amp;
};
constexpr unsigned NUM_ICE_BREAKS = 3;
// BEGIN ICE BREAKS (parsed by external benchmarks)
constexpr std::array<IceBreak, NUM_ICE_BREAKS> ICE_BREAKS = {{{28.f, 0.09f}, {12.f, 0.055f}, {5.f, 0.03f}}};
// END ICE BREAKS
/// Farthest the edge of ice gets off the border of the water triangles into the water, in node spacings (bias, all
/// breaks and the area around the nodes)
float getIceEdgeReach();
/// Farthest the line of a profile gets off the triangle edge in node spacings: (run + amp + soft + |line - 0.5|) * 2,
/// for a broken profile at least getIceEdgeReach() + 2 soft
float getShoreReach(const CoastProfile& profile);
/// Signed distance of a point of a triangle to the border of the water in node spacings (positive in water), as the
/// shader computes it (triangleBorder::getSignedDistance, rays per corner from triangleBorder::getRays of the water
/// triangles). Corners on the border keep ice within ICE_NODE_RADIUS.
float getShoreSignedDistance(bool secondTriangle, bool water, const std::array<unsigned, 3>& rays,
                             const std::array<float, 3>& bary);
/// Vertex of the water layer of the coast (interleaved client array): position in world pixels; ice (share of ice of
/// the land around the node), the packed edges (packShoreEdges), sand (share of sand of the land around) and swamp
/// (share of swamp of the water, ShoreDistance::getNodeSwamp) on texture unit 0; vertex color (shading) with keep as
/// alpha (-1..1 as 0..1: how strongly the water is kept in or out of the middle of the triangle), the attributes of
/// ShoreDistance on unit 1 (as getCornerAttributes), the layer on unit 2 (weight of the water, sum of the weights of
/// the layers up to it, two barycentric coordinates) and the geometry of the border on unit 3 (triangleBorder::getRays
/// of the three corners; cell: 1 for the second triangle of a node, plus 2 if water)
struct ShoreEdgeVertex
{
    float x, y;
    float ice, edges, sand, swamp;
    float r, g, b, keep;
    float shore, flowX, flowY, land;
    float value, below, bary0, bary1;
    float rays0, rays1, rays2, cell;
    /// Surf (ShoreDistance::getCornerSurf) on texture unit 4: sand of the nearest shore, open water in front, position
    /// on the ground plane in node spacings
    float surfSand, surfOpen, surfX, surfY;
};
/// Layer of the water on a triangle: per corner weight and sum up to it (see terrainSurface::Transitions), keep, ice,
/// sand, and per edge (the edge opposite corner i) whether it lies between two water triangles (+1), two land triangles
/// (-1) or water and land (0): the middle of an edge between two water triangles stays water, one between two land
/// triangles stays land (narrow channels and spits keep their connection), only the shore meanders.
struct ShoreEdgeLayer
{
    std::array<float, 3> value, below, ice, sand;
    float keep;
    std::array<int, 3> edges;
    /// Border of the water at each corner (triangleBorder::getRays) and whether the triangle is water: the edge of ice
    std::array<unsigned, 3> rays{};
    bool water = false;
};
/// The edges of a layer packed into one float as the shader reads them: (e0 + 1) + 3 (e1 + 1) + 9 (e2 + 1)
float packShoreEdges(const std::array<int, 3>& edges);
/// Append the 3 vertices of the water layer on triangle t (positions in world pixels and vertex colors per corner)
void appendShoreEdge(std::vector<ShoreEdgeVertex>& out, const ShoreDistance& shore, unsigned triangle,
                     const ShoreEdgeLayer& layer, const std::array<std::array<float, 2>, 3>& pos,
                     const std::array<float, 3>& shade);

/// Parameters of the wave layers (in world pixels of the ground plane), exposed for tests
struct WaveLayer
{
    float cellSize;                ///< size of a noise cell in ground pixels (wave length)
    std::array<float, 2> motion;   ///< drift in ground pixels per second
    std::array<float, 2> rotation; ///< rotation (p, q) of the noise lattice, whole numbers (see worldNoise)
};
constexpr unsigned NUM_WAVE_LAYERS = 6;
const std::array<WaveLayer, NUM_WAVE_LAYERS>& getWaveLayers();
/// Base units of the rotated noise lattice of a layer across one map period (worldNoise::getBase: whole numbers, a
/// multiple of p^2 + q^2), so the waves wrap with the map
std::array<float, 2> getCells(const WaveLayer& layer, const std::array<float, 2>& periodPx);
/// Offset of a layer in base units at the given time in seconds, kept within [0, cells) with double precision
std::array<float, 2> getShift(const WaveLayer& layer, const std::array<float, 2>& cells,
                              const std::array<float, 2>& periodPx, double seconds);
/// Noise layers placing the wave trains (they drift slowly, so trains come and go)
constexpr unsigned NUM_TRAIN_LAYERS = 2;
const std::array<WaveLayer, NUM_TRAIN_LAYERS>& getTrainLayers();
/// Noise layers of the natural sea (water_style SEA_STYLE): two still layers of large cells for the slow variation of
/// the depth, two slowly drifting ones for the caustics on the shallow ground (the net of light moves and changes)
constexpr unsigned NUM_SEA_LAYERS = 4;
const std::array<WaveLayer, NUM_SEA_LAYERS>& getSeaLayers();
/// Wave vector of the crests of the wave trains in radians per ground pixel: a whole number of waves across the map
/// in both directions (seamless where the map wraps around), close to the wave length and direction of the trains
std::array<float, 2> getTrainK(const std::array<float, 2>& periodPx);
/// Phase of the crests at the given time in radians, kept within [0, 2 pi) with double precision
float getTrainPhase(const std::array<float, 2>& trainK, double seconds);
/// Swell of the open sea (water_waves SWELL_WAVES, prototype): a few long waves around the direction of the trains,
/// each with a whole number of waves across the map (seamless where it wraps), running at the speed of deep water
constexpr unsigned NUM_SWELL_WAVES = 4;
/// Wave vectors (x, y per wave) in radians per ground pixel
std::array<float, 2 * NUM_SWELL_WAVES> getSwellK(const std::array<float, 2>& periodPx);
/// Phases of the crests at the given time in radians, each kept within [0, 2 pi) with double precision
std::array<float, NUM_SWELL_WAVES> getSwellPhases(const std::array<float, 2 * NUM_SWELL_WAVES>& swellK, double seconds);
/// Offset in ground pixels the whitecaps are carried by at the given time (with the longest wave), kept within the map
std::array<float, 2> getSwellDrift(const std::array<float, 2>& periodPx, double seconds);
/// Whitecaps: their streaks are squeezed this much across the crest (the shader stretches the ground position along the
/// mean direction of the swell); the stretched position does not wrap with the map
constexpr float SWELL_CAP_STRETCH = 2.6f;
/// Offset of the stretched position of the whitecaps (within the map), so they move on steadily where getSwellDrift
/// wraps around the map: the stretch of the whole maps the drift was wrapped by, given back; 0 in the first round of
/// the drift across the map (after the very start)
std::array<float, 2> getSwellCapShift(const std::array<float, 2 * NUM_SWELL_WAVES>& swellK,
                                      const std::array<float, 2>& periodPx, double seconds);
/// Coast: close to the shore (up to about COAST_NODES) waves and foam surge towards the nearest shore
/// (ShoreDistance::getNodeFlow) and wash back, one cycle takes this many seconds (at the speed of the profile, times
/// WaterProfile::flow). The phase varies along the shore (noise fixed to the world), so the map does not pulse as one.
constexpr double FLOW_PERIOD_S = 4.0;
/// Reach of the surge in nodes from the shore: full up to COAST_FULL_NODES, gone at COAST_NODES
constexpr float COAST_FULL_NODES = 0.25f;
constexpr float COAST_NODES = 0.9f;
/// Surge: ground pixels waves and foam move towards the shore and back (amplitude at full flow)
constexpr float SURGE_PX = 9.f;
/// Ice shore (winter): waves and foam keep off the ice by a calm strip of this many nodes (about 30 to 50 cm next to
/// a settler, about 5 px at zoom 1), the waves come back fully ICE_CALM_FADE_NODES further out. The nearest shore
/// counts as ice where the distance to land and beach exceeds the distance to any shore by 0.15 to 0.5 nodes.
constexpr float ICE_CALM_NODES = 0.05f;
constexpr float ICE_CALM_FADE_NODES = 0.08f;
/// Mud (wasteland): brightness factor on the whole mud (pattern unchanged), a third of the way to the original
constexpr float MUD_BRIGHTNESS = 1.12f;
/// Phase of the flow at the given time, kept within [0, 1) with double precision
float getFlowPhase(double seconds);
/// Whole cycles of the flow at the given time modulo SURF_LACE_WAVES: with getFlowPhase the index of a wave of the surf
/// that does not jump when the phase wraps (water_surf SURF_LACE_STAGE)
float getFlowCycle(double seconds);
/// Phase and whole cycles (as getFlowPhase, getFlowCycle) of the slower surge of calm inland water (water_natural rim)
/// at the given time of the flow, one cycle taking periodS seconds instead of FLOW_PERIOD_S
std::array<float, 2> getNaturalCalmPace(double seconds, float periodS);
/// Landscape of a water terrain: each has its own water profile (the caller decides by the landscape data of the game)
enum class Landscape
{
    Greenland,
    Winter,
    Wasteland
};
/// Look of the water of a landscape: greenland with the base look and its motion 20 % slower, winter calmer (lower
/// and slower waves, fewer wave trains, less foam, same colors, a calm strip along ice), wasteland mud (dark dirty
/// green from the original texture, slow thick bulges drifting slowly but visibly, no surge, wave trains or foam)
struct WaterProfile
{
    float waveHeight; ///< height of the wave layers (greenland 1)
    float trains;     ///< factor of the wave trains setting (water_waves)
    float foam;       ///< strength and width of the foam at the coast
    double speed;     ///< speed of all motion: drift, wave trains, surge at the shore
    bool mud;         ///< mud instead of water
    double flow;      ///< speed of the surge at the shore on top of speed
};
// BEGIN WATER PROFILES (parsed by external benchmarks)
constexpr WaterProfile PROFILE_GREENLAND = {1.f, 1.f, 1.f, 0.8, false, 1.};
constexpr WaterProfile PROFILE_WINTER = {0.8f, 0.5f, 0.6f, 0.8, false, 0.6};
constexpr WaterProfile PROFILE_WASTELAND = {1.f, 0.f, 0.f, 0.5, true, 0.}; // (mud: its own half high bulges)
// END WATER PROFILES
const WaterProfile& getProfile(Landscape landscape);
/// Colors of the open sea of a landscape (SurfStage::color; RGB 0..1): at the shore, far out, the shallows in front of
/// a beach. The winter (water_surf_winter 2 and up) keeps the deep, saturated blue of the original winter water
/// texture (about L* 23, C* 41, hue 284) out to the deep sea instead of the dark petrol of the greenland, a little
/// lighter at the shore; the waves and light of the shader vary it around that
constexpr unsigned NUM_SEA_COLORS = 3;
using SeaColors = std::array<std::array<float, 3>, NUM_SEA_COLORS>;
constexpr SeaColors SEA_COLORS_GREENLAND = {{{{0.08f, 0.3f, 0.37f}}, {{0.03f, 0.19f, 0.27f}}, {{0.17f, 0.42f, 0.42f}}}};
constexpr SeaColors SEA_COLORS_WINTER = {{{{0.025f, 0.24f, 0.5f}}, {{0.01f, 0.215f, 0.47f}}, {{0.07f, 0.31f, 0.54f}}}};
const SeaColors& getSeaColors(Landscape landscape);
/// Look of the swamp per style (setting water_swamp 1..MAX_SWAMP; standing, shallow water, very slow,
/// brown-green like a moor): colors of the water at its shore (shallow) and in its middle (deep) as texture
/// colors 0..1, height of its ripples (water 1) and speed of all its motion (as WaterProfile::speed, the greenland
/// water has 0.8). No surge, wave trains or foam lines on the swamp. Style 1 is the middle, 2 browner, 3 greener.
struct SwampStyle
{
    std::array<float, 3> shallow, deep;
    float waveHeight;
    double speed;
};
// BEGIN SWAMP STYLES (parsed by external benchmarks)
constexpr std::array<SwampStyle, MAX_SWAMP> SWAMP_STYLES = {{
  {{{0.23f, 0.215f, 0.1f}}, {{0.115f, 0.11f, 0.045f}}, 0.35f, 0.15},   // 1: brown-green moor water
  {{{0.26f, 0.195f, 0.095f}}, {{0.13f, 0.095f, 0.042f}}, 0.35f, 0.15}, // 2: browner
  {{{0.2f, 0.225f, 0.105f}}, {{0.095f, 0.115f, 0.048f}}, 0.35f, 0.15}, // 3: greener
}};
// END SWAMP STYLES
const SwampStyle& getSwampStyle(unsigned swamp);
/// How the water meets the shore per landscape and kind of shore : greenland beaches flat and
/// scattered, grass steep and short; winter keeps the base shores of land and gets the lip of ice;
/// wasteland keeps its mud shore
// BEGIN COAST PROFILES (parsed by external benchmarks)
constexpr CoastProfile COAST_RELEASED = {0.54f, 0.08f, 0.08f, 0.03f, 0.1f, 0.3f, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f};
constexpr CoastProfile COAST_SAND = {0.52f, 0.05f, 0.13f, 0.025f, 0.13f, 0.3f, 0.08f, 1.f, 0.f, 0.f, 1.f, 0.f};
constexpr CoastProfile COAST_GRASS = {0.52f, 0.025f, 0.07f, 0.012f, 0.2f, 0.3f, 0.f, 0.6f, 1.f, 0.f, 0.5f, 0.f};
constexpr CoastProfile COAST_ICE = {0.5f, 0.f, 0.08f, 0.006f, 0.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f, 1.f};
// Swamp shore (mixed in by the share of swamp of the water): standing water without surge and foam, a soft, irregular
// muddy edge with thin water over the ground, a wide wet band with wet patches; flat (no bank, no stones or tufts)
constexpr CoastProfile COAST_SWAMP = {0.52f, 0.f, 0.09f, 0.03f, 0.26f, 0.35f, 0.05f, 0.8f, 0.f, 0.f, 0.f, 0.f};
// Snow shore (the land shores of the winter at SNOW_SHORE_STAGE, mixed in where the shore is not rock): a wide,
// irregular band of wet snow with wet patches above it, the surge running up a little, foam at the front and a faint
// rim of ice at the water line
constexpr CoastProfile COAST_SNOW = {0.52f, 0.07f, 0.1f, 0.03f, 0.26f, 0.45f, 0.f, 0.6f, 0.f, 0.35f, 1.4f, 0.f};
// END COAST PROFILES
const CoastProfile& getCoastProfile(Landscape landscape, ShoreKind kind);
/// Snow shores (water_surf_winter): from this stage on the land shores of the winter that are not rock
/// (tundra, taiga, snow) get the surf and the swash of a beach (SNOW_SURF instead of SURF_GRASS) and the coast profile
/// COAST_SNOW, the band of wet snow tinted as slush (SNOW_SLUSH). The rocky shores of the mountains keep their surf.
constexpr unsigned SNOW_SHORE_STAGE = 3;
/// Strength of the surf at a snow shore (a beach: 1, grass: SURF_GRASS): flat shores of snow and frozen ground, the
/// waves roll in as onto a beach and the swash runs as far up
constexpr float SNOW_SURF = 1.f;
/// How much the band of wet snow takes the grey blue of slush instead of only getting darker (0 only darker)
constexpr float SNOW_SLUSH = 0.8f;
/// Width of the wet band (CoastProfile::wet) of the greenland shores per stage of water_wet: grass, sand. Stage 0 is
/// the narrow band; winter and wasteland keep theirs.
struct WetStage
{
    float grass, sand;
};
/// Stage WET_NARROW_BEACH: the wet grass of stage 3, the beach as narrow as at stage 0
constexpr WetStage narrowBeachStage()
{
    WetStage stage{};
    stage.grass = 0.34f;
    stage.sand = 0.13f;
    return stage;
}
// BEGIN WET STAGES (parsed by external benchmarks)
constexpr std::array<WetStage, MAX_WET + 1> COAST_WET_STAGES = {
  {{0.2f, 0.13f}, {0.24f, 0.22f}, {0.28f, 0.28f}, {0.34f, 0.35f}, narrowBeachStage()}};
// END WET STAGES
/// The coast profile as drawn with the current stage of water_wet
CoastProfile getDrawnCoastProfile(Landscape landscape, ShoreKind kind);
/// Time of the water animation in seconds (also the coast of the terrain surface): the game time of the graphics mod
/// (gameTime::getSeconds), so it pauses with the game like the original water, runs with the game speed and two
/// sessions at the same game frame show the same image
double getTime();

/// Building blocks of the water shader (the family water): each is a #define WATER_<PART> (1 or 0) of the
/// fragment shader, the core (water/WaterSurface.frag.glsl) includes their files at its docking points, and a part that
/// is off is not compiled in. A program per combination (variant), created on first use. The parts of a draw follow
/// from the switches and the landscape, not from what the frame shows, so a map keeps its variant.
enum Part : unsigned
{
    PART_WAVES = 1u << 0,   ///< wave trains and swell with whitecaps (water_waves)
    PART_SEA = 1u << 1,     ///< colors and caustics of the natural sea (water_style 3 with the colors of water_surf)
    PART_SURF = 1u << 2,    ///< surf, swash, rocky shores (water_surf, water_swash, water_surf_rock, water_swash_edge)
    PART_SWAMP = 1u << 3,   ///< swamp as water (water_swamp)
    PART_MUD = 1u << 4,     ///< mud of the wasteland with its shore and the toxic mud (water_mud_shore, water_toxic)
    PART_RIVER = 1u << 5,   ///< flow of the rivers and its data view (water_river, water_river_view)
    PART_WAKE = 1u << 6,    ///< wake of the ships (water_wake)
    PART_FLOES = 1u << 7,   ///< a few swaying ice floes (water_floes)
    PART_SNOW = 1u << 8,    ///< snow shores of the winter (water_surf_winter SNOW_SHORE_STAGE)
    PART_NATURAL = 1u << 9, ///< natural coast: ground through the shallows, ripple, torn foam (water_natural)
};
constexpr unsigned NUM_PARTS = 10;
constexpr unsigned ALL_PARTS = (1u << NUM_PARTS) - 1u;
/// Name of the #define of part i (bit 1 << i), e.g. "WATER_SURF"
const char* getPartDefine(unsigned i);
/// GLSL sources (GLSL 1.20), exposed for tests and benchmarks. The fragment shader includes the
/// functions of worldNoise::getGlsl() and the defines of the parts (by default all).
const char* getVertexShader();
const char* getFragmentShader(unsigned parts = ALL_PARTS);

/// State for status displays
struct Info
{
    bool available = false;
    bool enabled = false;
    /// Stages of the switches (from the register, getInfo)
    unsigned style = 0;
    unsigned waves = 0;
    unsigned depth = 0;
    unsigned swamp = 0;
    unsigned wet = 0;
    unsigned mudShore = 0;
    unsigned toxic = 0;
    unsigned routeAlpha = 0;
    unsigned surf = 0;
    unsigned swash = 0;
    unsigned surfRock = 0;
    unsigned swashEdge = 0;
    /// The shader could not be set up with this driver (water is drawn as before), see error
    bool failed = false;
    std::string error;
};
Info getInfo();

/// While it exists, the 2D texture bound on texture unit 0 does not repeat along its columns (GL_TEXTURE_WRAP_T is
/// GL_CLAMP_TO_EDGE): the edge textures of the terrain have their row 0 along the border of the triangle, repeated the
/// filter blends it with their last, transparent row (a light seam along the border). The wrap of that texture before
/// is restored; the active unit and the bindings stay as they are
class EdgeRowClamp
{
public:
    EdgeRowClamp();
    ~EdgeRowClamp();
    EdgeRowClamp(const EdgeRowClamp&) = delete;
    EdgeRowClamp& operator=(const EdgeRowClamp&) = delete;

private:
    /// The clamped texture (0: none was bound) and its wrap before
    int texture_ = 0;
    int prevWrap_ = 0;
};

/// While it exists, drawing the water terrain uses the shader (inactive when not shown, see above).
/// Needs the vertex arrays of the terrain bound (position, texture coordinates, color) and the texture of what is drawn
/// on unit 0 (its alpha is kept, e.g. for edges). Binds its own program and the array of texture unit 1 and restores
/// both. The texture of the original water (first animation frame) gives the base color.
class DrawScope
{
public:
    /// periodPx: size of the map in world pixels (it wraps around), shadeScale: factor of the vertex colors as in
    /// the fixed function path (GL_RGB_SCALE), landscape: chooses the water profile (getProfile).
    /// floes: what is drawn is a texture of ice floes on water (winter): the light floes stay from the texture on
    /// unit 0, the water between them is drawn by the shader; originalTexture is then the water of the landscape.
    /// floeIce: the ice of the floes the shader draws (getFloes; nullptr: their mean color of FloeIce)
    DrawScope(const graphicsMod::frame::FrameContext& context, const ShoreDistance& shore, unsigned originalTexture,
              const std::array<float, 2>& periodPx, float shadeScale, Landscape landscape = Landscape::Greenland,
              bool floes = false, const FloeIce* floeIce = nullptr);
    ~DrawScope();
    DrawScope(const DrawScope&) = delete;
    DrawScope& operator=(const DrawScope&) = delete;

    bool isActive() const { return active_; }
    /// Draw the water layer of the coast (see ShoreEdgeVertex). Sets its own client arrays: the caller sets its vertex
    /// arrays again afterwards.
    /// swash: only the swash of the surf (water_surf), drawn after the roads so it runs over them; the water layer
    /// leaves it out while the surf is on (see hasSurf)
    void drawShoreEdge(const std::vector<ShoreEdgeVertex>& vertices, bool swash = false) const;
    /// The same from a buffer object of these vertices (one after the other from its start): the runs of vertices
    /// firsts/counts, drawn as one glDrawArrays each in this order
    void drawShoreEdge(unsigned buffer, const std::vector<int>& firsts, const std::vector<int>& counts,
                       bool swash = false) const;
    /// The surf is on (water_surf > 0 in this landscape): the swash needs its own pass after the roads
    bool hasSurf() const { return surfArray_ && surfOn_; }
    /// What is drawn are edge textures of the water over the land (bound on unit 0): clamped while the scope is open
    /// (see EdgeRowClamp)
    void clampEdgeTexture();

private:
    /// Sets the vertex arrays of the water layer of the coast (base: the address of the first vertex, or 0 in the bound
    /// buffer object), calls draw and resets the arrays
    template<class T_Draw>
    void drawShoreEdgeArrays(const char* base, bool swash, const T_Draw& draw) const;

    bool active_;
    /// The share of swamp is bound as an array on texture unit 2
    bool swampArray_ = false;
    /// The surf per corner (ShoreDistance::getCornerSurf) is bound as an array on texture unit 4, the texture of the
    /// surf distance on unit SURF_TEXTURE_UNIT (the texture bound there before is restored)
    bool surfArray_ = false;
    int prevSurfTexture_ = 0;
    /// The surf is on (the arrays of the surf are also bound for the flow of the rivers alone, graphicsMod::riverFlow)
    bool surfOn_ = false;
    /// The texture of the flow of the rivers is bound on its unit (the texture bound there before is restored)
    bool riverBound_ = false;
    int prevRiverTexture_ = 0;
    /// The field of the stones at the water is bound on its unit (water_natural stones, the texture before is restored)
    bool stonesBound_ = false;
    int prevStoneTexture_ = 0;
    /// The fetch of the whole water is bound on its unit (water_natural calm, the texture before is restored)
    bool bodyFetchBound_ = false;
    int prevBodyFetchTexture_ = 0;
    bool mudNoiseBound_ = false;
    int prevMudNoiseTexture_ = 0;
    /// The texture of the ice of the floes is bound on its unit (the texture bound there before is restored)
    bool floeBound_ = false;
    int prevFloeTexture_ = 0;
    std::optional<EdgeRowClamp> edgeClamp_;
    /// Parts of the program in use (see Part)
    unsigned parts_ = 0;
};

/// Waterways (boat roads) on the shader water: instead of the road texture a thin, slightly transparent dashed line
/// along the route of the ship. Each segment between two nodes gets a whole number of dashes with a dash centered on
/// each node, so the pattern belongs to the segment: it does not depend on the direction of the road and does not move
/// when scrolling. Where a waterway bends at a node, the corner is rounded slightly (graphicsMod/RoundedPath): a short
/// arc starting WATERWAY_CORNER_TRIM of the dash period before the node, a few pixels off the route the ships take; the
/// dash on the node follows the arc. Width and opacity follow the zoom (thin, still visible zoomed out). Only the look
/// changes: the mask pass of the capture mode keeps drawing the original waterway (layer Road), without the water
/// surface it is drawn as before.
struct WaterwaySegment
{
    std::array<float, 2> from, to; ///< node positions in world pixels
    float shade1, shade2;          ///< vertex colors of the terrain at both ends (shading, fog of war)
};
/// Corner of a quad around a piece of a segment, laid out for the fixed function arrays of the terrain renderer
struct WaterwayVertex
{
    /// texture coordinates: 0..1 along the segment (node to node, see roundedPath::Sample::along), world pixels across,
    /// length of the segment, dash count
    float t, across, length, dashes;
    float r, g, b; ///< vertex color (shade)
    float x, y;    ///< position in world pixels
};
/// Dash period aimed at in world pixels (the count per segment is rounded, so all segments look alike)
constexpr float WATERWAY_DASH_PX = 14.f;
/// Share of the period covered by a dash
constexpr float WATERWAY_DASH_FILL = 0.55f;
/// Line width in screen pixels and opacity for a zoom given as screen pixels per world pixel
float getWaterwayWidthPx(float screenPxPerWorldPx);
float getWaterwayOpacity(float screenPxPerWorldPx);
/// Shortest dash period in screen pixels: zoomed out the dashes get longer, so they stay dashes and not dots
constexpr float WATERWAY_MIN_PERIOD_SCREEN_PX = 10.f;
/// Dash period in world pixels for a zoom: WATERWAY_DASH_PX, zoomed out at least WATERWAY_MIN_PERIOD_SCREEN_PX
float getWaterwayDashPeriod(float screenPxPerWorldPx);
/// Number of dashes of a segment of the given length in world pixels (at least 1)
unsigned getWaterwayDashes(float lengthPx, float periodPx = WATERWAY_DASH_PX);
/// Share of the dash period before a node where the rounding of a bend starts (the dash on the node follows the arc)
constexpr float WATERWAY_CORNER_TRIM = 0.42f;
/// Pieces per half arc of a rounded bend
constexpr unsigned WATERWAY_ARC_STEPS = 4;
/// Quads (GL_QUADS, 4 corners each) along the segments, reaching halfExtentPx world pixels to both sides of the route.
/// Bends where exactly two segments meet at a node are rounded (cornerTrimPx before the node, 0: not rounded).
std::vector<WaterwayVertex> buildWaterwayQuads(const std::vector<WaterwaySegment>& segments, float halfExtentPx,
                                               float periodPx = WATERWAY_DASH_PX,
                                               float cornerTrimPx = WATERWAY_CORNER_TRIM * WATERWAY_DASH_PX);
/// True if waterways are drawn as the line now: the water surface is shown, not in the mask pass and the line shader
/// works with this driver. Otherwise the caller draws the original waterways.
bool isWaterwayLineShown(const graphicsMod::frame::FrameContext& context);
/// Draws the line (needs the vertex, texture coordinate and color arrays enabled, blending on; changes their pointers).
/// shadeScale: factor of the vertex colors as in the fixed function path (GL_RGB_SCALE)
void drawWaterwayLines(const std::vector<WaterwaySegment>& segments, float shadeScale);
const char* getWaterwayVertexShader();
const char* getWaterwayFragmentShader();

} // namespace graphicsMod::waterSurface
