// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Building block of the family water: the natural coast (water_natural; waterSurface::PART_NATURAL). The ground shows
// through the shallow water at every kind of shore, the open sea gets a fine ripple with glitter and whitecaps as
// narrow streaks along the crests, the foam of the surf is torn along the water line.
#if WATER_NATURAL
#if WATER_AT == WATER_AT_DECL
// (ground through the shallows, ripple of the open sea, torn surf, 1 in the winter), 0 = off
uniform vec4 uNatural;
// 1: the waves grow with the fetch of the wind (calm rivers and small lakes), 0 = off
uniform float uNaturalCalm;
// Fetch of the wind in nodes (alpha of the surf texture, 0..ShoreDistance::MAX_DISTANCE) up to which the water is calm
// and from which it is as open as the sea (water_natural_calm_fetch_nodes, _open_fetch_nodes); what is left of the
// swell and the whitecaps, of the surf, of the large wave layers and of the fine ones on calm water
const float NATURAL_FETCH_MAX = 24.0;
uniform vec2 uNaturalFetch;
const float NATURAL_CALM_SWELL = 0.15;
const float NATURAL_CALM_SURF = 0.5;
const float NATURAL_CALM_FOLDS = 0.5;
const float NATURAL_CALM_RIPPLE = 1.0;
// What is left of the sheen of the fine ripple on calm water
const float NATURAL_CALM_SHEEN = 0.8;
// The surge in a pond: fetch of the wind of the whole water (ShoreDistance::getBodyFetchTexture, one texel per node,
// 0..1 for 0..NATURAL_FETCH_MAX; size 0 without it) in nodes up to which the water is a pond and from which the surge
// is as before (a larger lake has a shore long enough for the phase of the coast to vary along it, a bay of the sea is
// part of the sea), what is left of the waves carried towards the shore and back and of the water line running up and
// back (and of the sheet of the swash) in a pond, and the cycles its phase varies by per unit of the still noise on top
// of the coast's (a pond laps gently, its shore never runs in and out as one, its water does not pulse)
uniform sampler2D uBodyFetchTexture;
uniform vec2 uBodyFetchTextureSize;
const vec2 NATURAL_POND_FETCH = vec2(2.5, 4.5);
// A calm bay of the sea: fetch of the wind of its water in nodes from which it is part of the sea and from which fully,
// and what is left of the surf, of the swell and of the large wave layers there instead of NATURAL_CALM_SURF,
// NATURAL_CALM_SWELL and NATURAL_CALM_FOLDS (the swell of the sea still runs in gently)
const vec2 NATURAL_SEA_FETCH = vec2(8.0, 16.0);
const float NATURAL_BAY_SURF = 0.6;
const float NATURAL_BAY_SWELL = 0.35;
const float NATURAL_BAY_FOLDS = 0.75;
const float NATURAL_POND_SURGE = 0.15;
const float NATURAL_POND_LINE = 0.35;
const float NATURAL_POND_SPREAD = 1.5;
// How open the water is for the wind (0 a river or pond, 1 the open sea; 1 without water_natural calm), and the
// openness of the water for its waves before the calm took its share
float naturalOpen = 1.0;
float naturalOpenWater = 1.0;
// How much of a pond the water is (0 from NATURAL_POND_FETCH.y on), what is left of the surge there (the waves carried,
// the water line) and the shift of its phase in cycles ((1, 1, 0) outside ponds)
float naturalPond = 0.0;
// How much of the sea the calm water is (0 inland, 1 a bay of the sea from NATURAL_SEA_FETCH.y on)
float naturalSea = 0.0;
vec3 naturalSurge = vec3(1.0, 1.0, 0.0);
// The rim of calm water (water_natural rim): share of the lapping of the open coast the rim keeps however calm the
// water is (0 = as calm as the water: the water line runs up and back NATURAL_POND_LINE of it, no surf), so the small
// waves still run up the shore: the water line, the sheet of the swash and the surf close to it; low crests without
// foam roll in by that share too. Nodes of surf distance up to which the rim is full and from which gone, and the
// weight of the crests here (the share times the closeness to the water line and how calm the water is); the crests
// fade in between these nodes from the water line
uniform float uNaturalRim;
const vec2 NATURAL_RIM_NODES = vec2(0.4, 1.2);
const vec2 NATURAL_LAP_FRONT = vec2(0.15, 0.4);
// Their height in ground pixels at full strength (a little more than SURF_HEIGHT_PX: without foam only the light on
// their slopes shows them) and how much lighter their crests are than the troughs
const float NATURAL_LAP_HEIGHT_PX = 2.4;
const float NATURAL_LAP_LIFT = 0.2;
// Mean of the crest line over a wave (surfCrestLine: 0.09 * sqrt(pi)), taken from the lift so the water keeps its mean
// brightness
const float NATURAL_LAP_MEAN_LINE = 0.16;
float naturalRim = 0.0;
// Large lakes (water_natural lake): how open the largest lakes are for the wind (share of the open sea, 0 as calm as a
// pond); how much of a large lake the water is is the blue of uBodyFetchTexture (ShoreDistance::setLakeReach: by
// its size, fading out behind a strait); how open the lake is here
uniform float uNaturalLake;
float naturalLake = 0.0;
// Pace of the coast of calm inland water (ponds and lakes below the large ones, not the sea and its bays): the phase
// and whole cycles of its slower surge (waterSurface::getNaturalCalmPace), the base 2 logarithm of the size of a water
// in nodes that is 1 on green of uBodyFetchTexture (ShoreDistance::BODY_AREA_LOG2_MAX) and those of the sizes from
// which a water is a lake and a large one (water_natural_lake_from_nodes, _full_nodes). Where the waves of a larger water
// reach through a strait into a smaller one (its lake share above its own, ShoreDistance::setLakeReach), they bring
// their pace along: the paces blend while that share fades from NATURAL_PACE_REACH.y to .x, so the coast shows no seam
// at the strait; NATURAL_PACE_ABOVE: by how much the share has to exceed the own one for that (below, the pace is that
// of the whole water: the slow one from half the sea or half a large lake down)
uniform vec2 uNaturalPace;
const float NATURAL_AREA_LOG2_MAX = 16.0;
uniform vec2 uNaturalLakeLog2;
const vec2 NATURAL_PACE_REACH = vec2(0.2, 0.6);
const vec2 NATURAL_PACE_ABOVE = vec2(0.04, 0.12);
#if WATER_SURF
// Blend the pace of the coast (phase and whole cycles) from the slow one of calm water (uNaturalPace) towards the given
// one by the share fast (0..1): as angles, so the phase stays continuous in space; whole cycles from the nearer pace,
// counted to the blended phase
void naturalBlendPace(float fast, inout float phase, inout float cycle)
{
    vec2 slow = vec2(cos(6.2831853 * uNaturalPace.x), sin(6.2831853 * uNaturalPace.x));
    vec2 own = vec2(cos(6.2831853 * phase), sin(6.2831853 * phase));
    vec2 m = mix(slow, own, fast);
    float blended = fract(atan(m.y, m.x) / 6.2831853);
    vec2 near = fast < 0.5 ? uNaturalPace : vec2(phase, cycle);
    cycle = mod(near.y + floor(near.x - blended + 0.5), SURF_LACE_WAVES);
    phase = blended;
}
#endif
// How much the water belongs to a large water, a bay of the sea or a large lake (0..1): its shallows look like those of
// the open coast however narrow the bay is
float naturalBodyOpen = 0.0;
// How calm the coast is (0 the sea and its bays and open water, 1 a pond or a calm river): the water line runs up and
// back, the waves are carried to the shore and back and the swash runs only as far as the waves in front give
// (NATURAL_POND_SURGE, NATURAL_POND_LINE at 1)
float naturalStill = 0.0;
// Level water (water_natural level): 1 the water lies level. vLevel: the shade the terrain gives the node relative to
// level ground and how level the water lies there (1 inside the water, 0 at its shore: the rim keeps the shade of the
// land; ShoreDistance::setLevelShade)
uniform float uNaturalLevel;
varying vec2 vLevel;
// 1: the waves respect the stones at the water (ShoreDistance::setStones), 0 = off. Their field: STONE_TEXELS texels per
// node spacing and row, (signed distance to the nearest foot, lee, facing the sea) (ShoreDistance::getStoneTexture)
uniform float uNaturalStones;
uniform sampler2D uStoneTexture;
uniform vec2 uStoneTextureSize;
const float NATURAL_STONE_TEXELS = 4.0;
const float NATURAL_STONE_RANGE_PX = 40.0;
// The seam of white water at the foot of a stone: ground pixels wide at calm water and where the surf is full, how
// white; ground pixels in front of the foot where the incoming water piles up and how white it gets there; the size of
// the grain of the seam in ground pixels
const vec2 NATURAL_SEAM_PX = vec2(2.5, 5.0);
const float NATURAL_SEAM = 0.85;
const float NATURAL_PILE_PX = 12.0;
const float NATURAL_PILE = 0.35;
const float NATURAL_SEAM_GRAIN_PX = 2.5;
// Around the stones (set where the water opens): how calm the water is (1 under the foot, up to the lee in the
// texture behind it), the seam of white water, the distance to the nearest foot in ground pixels
float naturalStoneCalm = 0.0;
float naturalStoneSeam = 0.0;
// How far the ground shows (nodes from the water line in which its share falls to 1/e) and how clearly at the water
// line: in a pond (openness 0) and on the open sea (openness 1); a pond keeps the color of its water in the middle
const vec2 NATURAL_REACH_NODES = vec2(0.3, 2.4);
const vec2 NATURAL_CLEAR = vec2(0.45, 0.85);
// Flowing water carries silt: share of the clearness left where a river flows at full strength
const float NATURAL_RIVER_CLEAR = 0.55;
// Reach per kind of shore (sand, grass, rock, swamp): a beach shelves gently, the silt of a swamp hides the ground
const vec4 NATURAL_KIND_REACH = vec4(1.0, 0.75, 0.85, 0.4);
// Colors of the ground under the water (before the water takes the red): sand, silt of a grass shore, algae on it,
// stones of a rocky shore, mud of a swamp, the gravel of the winter
const vec3 NATURAL_SAND = vec3(0.74, 0.66, 0.5);
const vec3 NATURAL_SILT = vec3(0.64, 0.58, 0.44);
const vec3 NATURAL_ALGAE = vec3(0.38, 0.44, 0.24);
const vec3 NATURAL_STONE = vec3(0.66, 0.64, 0.58);
const vec3 NATURAL_MUD = vec3(0.3, 0.25, 0.16);
const vec3 NATURAL_GRAVEL = vec3(0.56, 0.58, 0.58);
// What the water lets through of the ground per channel close to the water line and deeper (squared), and the light
// of the clear shallows: they turn a light cyan instead of green or beige, so the water line keeps its contrast
// against sand and grass alike by the hue while the ground still shows
const vec3 NATURAL_TINT = vec3(0.18, 0.72, 0.95);
const float NATURAL_THROUGH = 1.3;
// Scree on the ground of a rocky shore and pebbles in the silt: soft rounded stones of two layers of gradient noise
// (no cells, so no pattern of slabs), lit from the side of the sun, of low contrast, fading out with the depth; the
// stones fade to their mean where they get smaller than a few screen pixels (NATURAL_STONE_PX)
const float NATURAL_STONE_PX = 9.0;
const float NATURAL_SCREE = 0.15;
// The kind of the ground changes from scree to silt over a few nodes: the rock of the shores around (offsets in node
// spacings) blended, the border meandering with the still noise, so no line shows under the water
const float NATURAL_ROCK_SPREAD = 1.3;
// Grass shores show the ground less clearly right at the water line (share of the clearness taken, nodes from the
// water line where it is back in full): the bank keeps its contrast against the green, the shallows further out stay
// light
const float NATURAL_GRASS_CLEAR = 0.85;
const float NATURAL_GRASS_BANK = 0.8;
// A strait wider than about two nodes keeps a deep middle: depth added there (share of the distance) where the shores
// on both sides cancel the slope of the surf distance
const float NATURAL_CHANNEL = 1.0;
// The details of the ground are only computed where it shows clearly enough (share of the clearness)
const vec2 NATURAL_DETAIL = vec2(0.06, 0.18);
// Caustics on the ground: strength, faded out zoomed out
const float NATURAL_CAUSTIC = 0.22;
// Ripple of the open sea: share of the slope of the large wave layers left (the silky folds), slope of the fine chop
// added to each of the three fine layers (as steep as an own layer of that size: no extra noise to compute)
const float NATURAL_SILK = 0.75;
const float NATURAL_CHOP = 2.6;
// Glitter of the sun on the fine chop: sharpness of the lobe and strength
const float NATURAL_GLITTER_POWER = 160.0;
const float NATURAL_GLITTER = 0.55;
// Whitecaps: half width in ground pixels of the streak along the crest of a wave the foam is narrowed to
const float NATURAL_CAP_HALF_PX = 3.5;
// Torn surf: the foam hugs the water line (nodes of surf distance where it is full and where only a rest is left)
// and is torn into pieces of about NATURAL_TEAR_PX ground pixels
const vec2 NATURAL_SURF_BAND = vec2(0.45, 1.0);
const float NATURAL_SURF_REST = 0.45;
const float NATURAL_TEAR_PX = 26.0;
// Shade of the scree at g (-1..1): the stones are the rounded highs of two noise layers (10 and 5 ground pixels), lit
// from the side of the sun; coarse 1 for the scree of a rocky shore, 0 for the pebbles in the silt
float naturalScree(vec2 g, float coarse)
{
    vec3 a = worldNoise(g * uBase[4] / uPeriod + vec2(11.0, 37.0), uBase[4], uRot[4].yx);
    vec3 b = worldNoise(g * uBase[5] / uPeriod + vec2(41.0, 19.0), uBase[5], uRot[5].yx);
    vec2 w = mix(vec2(0.5, 1.0), vec2(1.0, 0.45), coarse);
    float h = w.x * a.x + w.y * b.x;
    // (the slope per lattice cell: the derivatives are per base unit)
    vec2 slope = w.x * a.yz * length(uRot[4]) + w.y * b.yz * length(uRot[5]);
    float lit = -dot(slope, normalize(SUN_LIGHT.xy));
    return clamp(0.6 * (2.0 * smoothstep(-0.35, 0.45, h) - 1.0) + 0.25 * lit, -1.0, 1.0);
}
#endif
#if WATER_AT == WATER_AT_OPEN
#if WATER_SURF
    // Calm inland water (water_natural calm): the swell, its whitecaps, the wave trains and the surf grow with the fetch
    // of the wind, a river or a small lake keeps a fine ripple and a gentle shore, the open sea stays as it is
    if(uNaturalCalm > 0.0 && uSurf.x > 0.0)
    {
        float fetch = surfLinear(vSurf.zw).a * NATURAL_FETCH_MAX;
        naturalOpen = smoothstep(uNaturalFetch.x, uNaturalFetch.y, fetch);
        naturalOpenWater = openWater;
        float calmSurf = NATURAL_CALM_SURF;
        float calmSwell = NATURAL_CALM_SWELL;
        if(uBodyFetchTextureSize.x > 0.0)
        {
            vec4 bodyW =
              texture2D(uBodyFetchTexture, (vec2(vSurf.z, vSurf.w / SURF_ROW) + 0.5) / uBodyFetchTextureSize);
            float body = bodyW.r * NATURAL_FETCH_MAX;
            naturalPond = 1.0 - smoothstep(NATURAL_POND_FETCH.x, NATURAL_POND_FETCH.y, body);
            naturalSea = smoothstep(NATURAL_SEA_FETCH.x, NATURAL_SEA_FETCH.y, body);
            calmSurf = mix(NATURAL_CALM_SURF, NATURAL_BAY_SURF, naturalSea);
            calmSwell = mix(NATURAL_CALM_SWELL, NATURAL_BAY_SWELL, naturalSea);
            naturalBodyOpen = naturalSea;
            // (the pace of the sea: the sea and its bays, the large lakes and where their waves reach behind a strait)
            float ownLake = smoothstep(uNaturalLakeLog2.x, uNaturalLakeLog2.y, bodyW.g * NATURAL_AREA_LOG2_MAX);
            float seaPace = step(0.5, max(naturalSea, ownLake));
            seaPace = mix(seaPace, max(seaPace, smoothstep(NATURAL_PACE_REACH.x, NATURAL_PACE_REACH.y, bodyW.b)),
                          smoothstep(NATURAL_PACE_ABOVE.x, NATURAL_PACE_ABOVE.y, bodyW.b - ownLake));
            if(seaPace <= 0.0)
            {
                coastPhase = uNaturalPace.x;
                coastCycle = uNaturalPace.y;
            } else if(seaPace < 1.0)
                naturalBlendPace(seaPace, coastPhase, coastCycle);
            // (a large lake is open for the wind by its size, the larger the more, below the sea; it is no pond, its
            // shore is long enough for the phase of the coast to vary along it, and it gets a light surf. uNaturalLake
            // sets how open: its open middle too, 0 a large lake as calm as a pond, 1 as the sea)
            float lake = bodyW.b * (1.0 - naturalSea);
            naturalPond *= 1.0 - lake;
            naturalLake = uNaturalLake * lake;
            naturalBodyOpen = max(naturalBodyOpen, lake);
            naturalOpen = max(naturalOpen, lake) * mix(1.0, uNaturalLake, lake);
            surfOpen = max(surfOpen, naturalLake);
        }
        // (the coast moves as much as the waves in front of it: the calmer the water, the less the water line runs up
        // and back and the less the waves are carried; a pond also laps at other times along the shore)
        naturalStill = (1.0 - naturalSea) * (1.0 - naturalOpen);
        // (the rim keeps uNaturalRim of the lapping of the open coast)
        if(naturalStill > 0.0 || naturalPond > 0.0)
            naturalSurge = vec3(mix(1.0, NATURAL_POND_SURGE, naturalStill),
                                mix(1.0, max(NATURAL_POND_LINE, uNaturalRim), naturalStill),
                                NATURAL_POND_SPREAD * naturalPond * stillB);
        // (the rim of calm water: its low crests, and it keeps that share of the surf of the open coast, the more the
        // calmer the water: open water keeps its own)
        naturalRim = uNaturalRim * naturalStill * (1.0 - smoothstep(NATURAL_RIM_NODES.x, NATURAL_RIM_NODES.y, surfD));
        if(naturalOpen < 1.0)
        {
            float calmW = 1.0 - naturalOpen;
            openWater *= 1.0 - (1.0 - calmSwell) * calmW;
            surfOpen *= mix(1.0 - (1.0 - calmSurf) * calmW, 1.0, naturalRim);
        }
    }
#endif
    // Stones at the water (water_natural stones): the water ends at their foot instead of running under them, piles up
    // in front of it with a narrow, grainy seam of white water in the rhythm of the surf, runs through the gaps and is
    // calmer in their lee; the stronger the surf there, the wider the seam (at calm water hardly more than a line)
    if(uNaturalStones > 0.0)
    {
        vec4 field = texture2D(uStoneTexture,
                               vec2(vSurf.z, vSurf.w / SURF_ROW) * NATURAL_STONE_TEXELS / uStoneTextureSize);
        if(field.r < 0.99 || field.g > 0.0)
        {
            float stoneD = (2.0 * field.r - 1.0) * NATURAL_STONE_RANGE_PX;
            float under = 1.0 - smoothstep(-2.0, 0.0, stoneD);
            naturalStoneCalm = max(under, field.g);
            float surfW = clamp(surfOpen, 0.0, 1.0);
            // (the water arrives with the surge: the same phase as the coast)
            float wash = 0.5 + 0.5 * sin(6.2831853 * (coastPhase + SURGE_SPREAD * (stillA + 0.5 * stillB)));
            float facing = mix(0.25, 1.0, field.b);
            float width = mix(NATURAL_SEAM_PX.x, NATURAL_SEAM_PX.y, surfW) * (0.7 + 0.6 * wash)
                          * (0.8 + 0.4 * smoothstep(-0.5, 0.5, stillB));
            float grain = 0.5 + 0.5 * foamGrain(vGround, NATURAL_SEAM_GRAIN_PX);
            float seam = (1.0 - smoothstep(0.3 * width, width, stoneD)) * (0.6 + 0.4 * wash);
            float pile = (1.0 - smoothstep(0.0, NATURAL_PILE_PX, stoneD)) * field.b * surfW * wash * NATURAL_PILE;
            naturalStoneSeam = (1.0 - under) * facing * smoothstep(0.2, 0.6, grain + 0.3 * seam)
                               * max(NATURAL_SEAM * seam * mix(0.7, 1.0, surfW), pile);
        }
    }
#endif
#if WATER_AT == WATER_AT_EDGE_LINE
    // (calm water: the water line runs up and back less, in a pond at other times along the shore; the same mean line)
    if(naturalStill > 0.0 || naturalPond > 0.0)
    {
        surgeUp = 0.5 + 0.5 * naturalSurge.y * sin(phase + 6.2831853 * naturalSurge.z);
        edgeLine = coastA.x - coastA.y * surgeUp;
        edgeD = edgeV - edgeLine;
    }
#endif
#if WATER_AT == WATER_AT_FLOW
    // (calm water: the waves are carried towards the shore and back less, in a pond at other times along the shore)
    if(naturalStill > 0.0 || naturalPond > 0.0)
    {
        surge = naturalSurge.x
                * sin(6.2831853 * (coastPhase + SURGE_SPREAD * (stillA + 0.5 * stillB) + naturalSurge.z));
        carry = SURGE_PX * surge * coast * vFlow;
    }
#endif
#if WATER_AT == WATER_AT_EDGE_SWASH
    // (calm water: the sheet of the swash only as far as the waves in front give, in a pond a faint lapping)
    if(naturalStill > 0.0 || naturalPond > 0.0)
    {
        swashAmount *= naturalSurge.y;
        swashA *= naturalSurge.y;
        swashFoam *= naturalSurge.y;
        swashCarpet *= naturalSurge.y;
        swashWet *= naturalSurge.y;
    }
    // (the swash ends at the foot of a stone and is calmer in its lee)
    if(naturalStoneCalm > 0.0)
    {
        float keep = 1.0 - naturalStoneCalm;
        swashAmount *= keep;
        swashA *= keep;
        swashFoam *= keep;
        swashCarpet *= keep;
        swashWet *= keep;
    }
#endif
#if WATER_AT == WATER_AT_FLOW_SHIFT
    // Ripple of the open sea (water_natural sea): the large folds weaker, the fine layers carry a chop as steep as two
    // layers of their size together (waveLayers); in ponds and in a swamp nothing changes, a little less at the coast
    if(uNatural.y > 0.0)
    {
        // (the layers are weighted by the share of open water against the swamp already)
        float chopW = openWater * mix(0.6, 1.0, smoothstep(0.08, 0.4, vShore) * (1.0 - coast));
        naturalSlope.xy = vec2(1.0 - (1.0 - NATURAL_SILK) * chopW * (1.0 - swamp), NATURAL_CHOP * chopW);
    }
    // (calm water: the large folds much weaker, the fine ripple a little)
    if(naturalOpen < 1.0)
    {
        float calmW = 1.0 - naturalOpen;
        float calmFolds = mix(NATURAL_CALM_FOLDS, NATURAL_BAY_FOLDS, naturalSea);
        naturalSlope.zw = vec2(1.0 - (1.0 - calmFolds) * calmW, 1.0 - (1.0 - NATURAL_CALM_RIPPLE) * calmW);
    }
#endif
#if WATER_AT == WATER_AT_NORMAL
    // (the sheen of the fine ripple stays on calm water, only the waves of the open water were taken)
    if(naturalOpen < 1.0)
        openWater = naturalOpenWater * (1.0 - (1.0 - NATURAL_CALM_SHEEN) * (1.0 - naturalOpen));
#if WATER_SURF
    // Lapping at the rim of calm water (water_natural rim): low crests like those of the surf, without foam, roll in
    // along the shore in pieces and reach the water line when it runs up, faded in from the line and out with the zoom;
    // never on the standing water of a swamp
    if(naturalRim > 0.0)
    {
        float lap = naturalRim * (1.0 - smoothstep(0.12, 0.3, footprint / (SURF_WAVE * NODE_PX))) * (1.0 - swamp);
        float sd = surfD + 0.12 * stillA + 0.06 * stillB;
        float q = fract(sd / SURF_WAVE
                        + SURF_PER_CYCLE * (coastPhase + SURGE_SPREAD * (stillA + 0.5 * stillB) + naturalSurge.z));
        lap *= surfPieces(warped, stillB) * smoothstep(NATURAL_LAP_FRONT.x, NATURAL_LAP_FRONT.y, sd);
        vec2 seaward = surfGrad / max(length(surfGrad), 0.3);
        grad += NATURAL_LAP_HEIGHT_PX * lap * surfSlope(q) * seaward / (SURF_WAVE * NODE_PX);
        // (lighter on the crest, a little darker in the trough: the mean brightness stays)
        lift += NATURAL_LAP_LIFT * lap * (surfCrestLine(q) - NATURAL_LAP_MEAN_LINE);
    }
#endif
    // (the surf, the whitecaps and the waves end at the foot of a stone and are calmer in its lee)
    if(naturalStoneCalm > 0.0)
    {
        float keep = 1.0 - naturalStoneCalm;
#if WATER_SURF
        surfAmount *= keep;
        surfFoam *= keep;
        surfSpray *= keep;
        surfZone *= keep;
#endif
        capDens *= keep;
        crest *= keep;
        grad *= 1.0 - 0.7 * naturalStoneCalm;
    }
    if(uNatural.y > 0.0)
    {
#if WATER_WAVES
        // Whitecaps as narrow streaks along the crest of the highest wave there, not patches over the whole pile
        if(capDens > 0.0)
        {
            // (the distance to the crest in ground pixels from the phase: a ribbon of the same width at every wave
            // length; at least about a screen pixel wide zoomed out, so it never breaks into dots)
            float halfPx = max(NATURAL_CAP_HALF_PX, 0.8 * footprint);
            float top = 0.0;
            for(int i = 0; i < 4; i++)
            {
                float theta = dot(uSwellK[i], vGround) - uSwellPhase[i] + (1.1 + 0.3 * float(i)) * still
                              + 0.8 * ((i == 1 || i == 3) ? stillA : stillB);
                float off = mod(theta - 1.5707963 + 3.1415927, 6.2831853) - 3.1415927;
                float px = abs(off) / length(uSwellK[i]);
                top = max(top, exp(-px * px / (halfPx * halfPx)));
            }
            // (zoomed out fewer: no flecks like scraps of paper)
            capDens *= top * (1.0 - 0.3 * smoothstep(1.0, 2.0, footprint));
        }
#endif
    }
#if WATER_SURF
    // Torn surf (water_natural surf): the foam hugs the water line and is torn into pieces, out there only a rest of
    // it on the breaking crests
    if(uNatural.z > 0.0 && surfAmount > 0.0)
    {
        float sdN = surfD + 0.1 * stillA + 0.05 * detail;
        float hug = mix(NATURAL_SURF_REST, 1.0, 1.0 - smoothstep(NATURAL_SURF_BAND.x, NATURAL_SURF_BAND.y, sdN));
        // (the larger pieces from the small waves themselves, the finer ones from an own layer: the foam tears where
        // the water moves)
        vec2 tp = p + 6.0 * vec2(detail, swell);
        float tearB = worldNoise(tp * uBase[4] / uPeriod + vec2(7.0, 23.0), uBase[4], uRot[4]).x;
        // (close to the water line only small holes, out there pieces)
        float torn = smoothstep(-0.15 - 0.4 * hug, 0.2 - 0.25 * hug, 0.7 * detail + 0.3 * tearB);
        surfFoam *= hug * torn;
        surfSpray *= hug;
        surfZone *= hug * mix(0.5, 1.0, torn);
    }
#endif
#endif
#if WATER_AT == WATER_AT_COLOR
    // Ground through the shallow water (water_natural shallows): at every coast, its kind from the nearest shore
    // (sand of a beach, silt with algae and pebbles at grass, stones at rock, mud in a swamp, gravel in the winter),
    // how far out and how clearly from the openness of the water: the sea fully, lakes and rivers less, a pond only at
    // its rim; a narrow bay of the sea or of a large lake as the open coast of its water
    if(uNatural.x > 0.0)
    {
        float open01 = max(clamp(vSurf.y, 0.0, 1.0), naturalBodyOpen);
        // (the smooth surf distance close to the shore, the land distance further out: the surf distance ends at a few
        // nodes)
        float dN = vLand * UNIT_NODES;
        if(uSurf.x > 0.0)
            dN = mix(max(surfD, 0.0), dN, smoothstep(2.0, 2.9, surfD));
        float sandK = clamp(vSurf.x, 0.0, 1.0);
        // (the rock of the shores around blended over a few nodes, the border meandering: scree turns into silt
        // gradually, no line under the water)
        float rockWide = rock;
#if WATER_SURF
        if(uSurf.x > 0.0)
        {
            vec2 q = vSurf.zw;
            // (only where rock and other shores meet: the spread field is exactly 0 or 1 away from them)
            if(uSurfRock.x <= 0.0)
                rockWide = surfRock(q);
            if(rockWide > 0.0 && rockWide < 1.0)
            {
                vec2 dx = vec2(NATURAL_ROCK_SPREAD, 0.0);
                vec2 dy = vec2(0.0, NATURAL_ROCK_SPREAD);
                rockWide = 0.2
                           * (rockWide + surfRock(q + dx) + surfRock(q - dx) + surfRock(q + dy) + surfRock(q - dy));
            }
        }
#endif
        float rockK = smoothstep(0.08, 0.6, rockWide + 0.15 * stillA) * (1.0 - sandK);
        float grassK = max(1.0 - sandK - rockK, 0.0);
        vec4 kindW = vec4(sandK, grassK, rockK, 0.0) * (1.0 - swamp) + vec4(0.0, 0.0, 0.0, swamp);
        float reach = mix(NATURAL_REACH_NODES.x, NATURAL_REACH_NODES.y, open01) * dot(kindW, NATURAL_KIND_REACH)
                      * (1.0 + 0.3 * still) * (1.0 - 0.2 * uNatural.w);
        float clearMax = mix(NATURAL_CLEAR.x, NATURAL_CLEAR.y, open01)
                         * (1.0 - NATURAL_GRASS_CLEAR * kindW.y * (1.0 - smoothstep(0.1, NATURAL_GRASS_BANK, dN)));
#if WATER_RIVER
        clearMax *= mix(1.0, NATURAL_RIVER_CLEAR, flowing);
#endif
        // (a strait: on the ridge of the surf distance between two shores the ground lies deeper, from about two
        // nodes of width on; wider bays and straits are deep in the middle anyway)
        if(uSurf.x > 0.0)
        {
            float ridge = (1.0 - smoothstep(0.15, 0.55, length(surfGrad))) * smoothstep(0.8, 1.2, surfD)
                          * (1.0 - smoothstep(1.7, 2.3, surfD));
            dN *= 1.0 + NATURAL_CHANNEL * ridge;
        }
        // (never in a swamp: NATURAL_TINT is the cyan of clear water, it turns the brown mud at its rim blue-green)
        float clearN = clearMax * exp(-dN / max(reach, 0.05)) * (1.0 - ice) * (1.0 - swamp);
        if(clearN > 0.004)
        {
            vec2 gp = vGround - 3.0 * grad;
            // (the details only where the ground shows clearly enough: further out its mean color)
            float detailW = smoothstep(NATURAL_DETAIL.x, NATURAL_DETAIL.y, clearN);
            float g1 = 0.0;
            float g2 = 0.0;
            if(detailW > 0.0)
            {
                g1 = detailW * worldNoise(gp * uBase[2] / uPeriod + vec2(23.0, 17.0), uBase[2], uRot[2]).x;
                g2 = detailW * worldNoise(gp * uBase[3] / uPeriod + vec2(29.0, 5.0), uBase[3], uRot[3].yx).x;
            }
            // (the deeper, the more of the red the water takes, and the fainter the stones)
            float deeper = smoothstep(0.0, 1.5, dN / max(reach, 0.05));
            float screeW = detailW * (1.0 - smoothstep(0.25, 0.6, footprint / NATURAL_STONE_PX)) * (1.0 - 0.6 * deeper);
            float cobble = 0.87;
            if(screeW > 0.0 && kindW.z + 0.5 * kindW.y > 0.05)
                cobble += NATURAL_SCREE * screeW * naturalScree(gp, rockK);
            vec3 sandG = NATURAL_SAND * (0.94 + 0.14 * g1 + 0.09 * g2);
            // (the large still noise: patches of algae on silt and on the stones, bare places between them)
            float algae = smoothstep(-0.15, 0.5, g1 + 0.7 * stillB);
            vec3 siltG = mix(NATURAL_SILT, NATURAL_ALGAE, 0.45 * algae) * (0.92 + 0.12 * g2);
            siltG = mix(siltG, NATURAL_STONE * cobble, 0.35 * smoothstep(0.2, 0.6, g2 - 0.5 * g1));
            vec3 rockG = mix(NATURAL_STONE * cobble, NATURAL_ALGAE * cobble, 0.3 * algae);
            vec3 mudG = NATURAL_MUD * (0.9 + 0.15 * g1);
            if(uNatural.w > 0.0)
            {
                sandG = mix(sandG, NATURAL_GRAVEL * (0.95 + 0.1 * g1), 0.6);
                siltG = NATURAL_GRAVEL * cobble * (0.92 + 0.1 * g2);
                rockG = NATURAL_GRAVEL * cobble * 0.9;
            }
            vec3 ground = kindW.x * sandG + kindW.y * siltG + kindW.z * rockG + kindW.w * mudG;
            // Caustics: a slow net of light, only where the ground is clear, faded out zoomed out
            float caustic = NATURAL_CAUSTIC * (1.0 - smoothstep(0.1, 0.25, footprint / 15.0))
                            * smoothstep(0.1, 0.5, clearN) * (1.0 - swamp);
            if(caustic > 0.0)
            {
                vec3 c1 = worldNoise(gp * uBase[3] / uPeriod + uShift[3] + vec2(3.0, 41.0), uBase[3], uRot[3]);
                vec3 c2 = worldNoise(gp * uBase[4] / uPeriod - uShift[4] + vec2(17.0, 9.0), uBase[4], uRot[4].yx);
                float w1 = max(0.08, 0.9 * length(c1.yz * uBase[3] / uPeriod) * footprint);
                float w2 = max(0.08, 0.9 * length(c2.yz * uBase[4] / uPeriod) * footprint);
                float net = max(exp(-c1.x * c1.x / (w1 * w1)), 0.7 * exp(-c2.x * c2.x / (w2 * w2)));
                ground *= 1.0 + caustic * (net - 0.2);
            }
            vec3 seen = NATURAL_THROUGH * ground * mix(NATURAL_TINT, NATURAL_TINT * NATURAL_TINT, deeper);
            body = mix(body, seen, min(clearN, 1.0));
        }
    }
#endif
#if WATER_AT == WATER_AT_FOAM
    // The seam of white water at the foot of the stones
    if(naturalStoneSeam > 0.0)
        color = mix(color, foamColor * 1.05, min(naturalStoneSeam, 1.0) * (1.0 - 0.3 * uDark));
#endif
#if WATER_AT == WATER_AT_SHADE
    // Level water (water_natural level): inside the water the shade of level ground instead of that of the heights of
    // the nodes under it (the terrain shades every node by the slope of its heights, World::recalcShadow: a pond on
    // uneven nodes showed light and dark patches the waves drift across as if the water ran down them); the fog of war
    // stays, it is the share of the shade of the node (vLevel.x) that the terrain gives
    if(uNaturalLevel > 0.0 && vLevel.y > 0.0)
        color *= mix(1.0, 1.0 / max(vLevel.x, 0.2), vLevel.y);
#endif
#if WATER_AT == WATER_AT_LIGHT
    // Glitter of the sun on the fine chop (water_natural sea), soft and faded out zoomed out so no pixel blinks
    if(uNatural.y > 0.0)
    {
        float glitterW = (1.0 - swamp) * openWater * (1.0 - 0.6 * coast) * (1.0 - smoothstep(0.8, 1.8, footprint));
        float g = pow(max(dot(normal, normalize(light + view)), 0.0), NATURAL_GLITTER_POWER);
        color += vec3(1.0, 0.96, 0.86) * g * NATURAL_GLITTER * glitterW * (1.0 - 0.5 * uDark);
    }
#endif
#endif
