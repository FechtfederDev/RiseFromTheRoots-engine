// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GRAPHICS_MOD_MAP_LOOK_SEPIA_GLSL
#define GRAPHICS_MOD_MAP_LOOK_SEPIA_GLSL
// Sepia plan of the map look (setting map_look_style 1): the landscape drawn in brown ink on warm parchment like a
// Roman building plan, the water light and hatched with short strokes, the coasts as ink lines. Buildings, flags,
// figures, roads and player colours keep their colours. Included by MapLook.colour.frag.glsl, which declares image,
// invSize and LUMA. Every value that shapes the look is a named constant below; colours are sRGB 0..1, lengths are
// pixels on the screen. With the switch glsl_reload the game reads this file again as soon as it is saved.
#include "core/glsl/noise.glsl"

// ---- Paper and ink ----
// Colour of the bare parchment (the brightest parts of the land)
const vec3 PAPER = vec3(0.90, 0.80, 0.60);
// Colour of the ink (the darkest lines and shades)
const vec3 INK = vec3(0.32, 0.20, 0.10);

// ---- Tone of the land: brightness of the world -> share of ink ----
// Brightness of the world drawn with the most ink and from which it is bare paper
const float TONE_DARK = 0.05;
const float TONE_LIGHT = 0.60;
// Curve between them: below 1 more mid tones turn to paper, above 1 more stay dark
const float TONE_GAMMA = 1.3;
// Share of ink at the darkest land as an even wash (the rest of the shade is hatching, see LAND_HATCH)
const float LAND_WASH = 0.45;

// ---- Hatching of the dark land (forests, shaded slopes) ----
// Extra ink drawn as diagonal lines where the land is dark: 0 none
const float LAND_HATCH = 0.6;
// Distance of the lines and their width at the darkest land
const float LAND_HATCH_SPACING = 5.0;
const float LAND_HATCH_WIDTH = 1.6;

// ---- Hatching of the mountains (stone: little colour, steep change of brightness) ----
// Ink of the hatching on the mountains: 0 none
const float MOUNTAIN_HATCH = 0.55;
// Saturation of the world below which a pixel counts as stone, fully below the second
const float STONE_SATURATION = 0.32;
const float STONE_SATURATION_FULL = 0.18;
// Change of brightness per pixel from which the hatching starts and where it is full, measured over the distance
const float SLOPE_FROM = 0.006;
const float SLOPE_FULL = 0.025;
const float SLOPE_DISTANCE = 4.0;
// Distance and width of the lines (they run the other diagonal than those of the land)
const float MOUNTAIN_HATCH_SPACING = 4.0;
const float MOUNTAIN_HATCH_WIDTH = 1.2;

// ---- Water ----
// Which pixels are water: blue over red from WATER_BLUE_FROM, fully from WATER_BLUE_FULL, and blue at least green
// minus WATER_GREEN_MARGIN (teal water still counts, the green of the grass not)
const float WATER_BLUE_FROM = 0.03;
const float WATER_BLUE_FULL = 0.10;
const float WATER_GREEN_MARGIN = 0.06;
// Colour of the water: light paper, not dark
const vec3 WATER_PAPER = vec3(0.93, 0.86, 0.70);
// Short horizontal strokes on the water: ink, distance of the rows, width, length of a stroke with its gap, share of
// the strokes drawn
const float WATER_STROKE_INK = 0.45;
const float WATER_STROKE_SPACING = 7.0;
const float WATER_STROKE_WIDTH = 1.0;
const float WATER_STROKE_LENGTH = 22.0;
const float WATER_STROKE_SHARE = 0.55;
// Ink of the line along the coast and its half width
const float COAST_INK = 0.75;
const float COAST_WIDTH = 1.5;

// ---- Paper grain ----
// Strength of the fine grain of the paper and its size
const float GRAIN = 0.05;
const float GRAIN_SIZE = 2.5;
// Strength of the large stains of the parchment and their size
const float MOTTLE = 0.06;
const float MOTTLE_SIZE = 220.0;

// ---- Colours kept ----
// Share of their colour the roads and the pixels in the colour of a player keep (buildings, flags and figures keep
// all of it)
const float ROAD_COLOUR = 0.8;
const float PLAYER_COLOUR = 0.85;
// Strength of the plan at the subtle stage of map_look (the strong stage draws it fully)
const float SUBTLE_STAGE = 0.7;

// ---- Light of the glow and of the roads ----
// Light added onto the bright parchment shows little: it is nearly the colour of the paper. The glow of the borders
// and flags therefore first tints the paper in a light, saturated tone of its colour, then its light is added on top:
// share of the tint per strength of the light and at most, saturation of the tint against that of the light (1 the
// same), share of white in it, share of the light added
const float GLOW_TINT = 2.0;
const float GLOW_TINT_MAX = 0.75;
const float GLOW_TINT_SATURATION = 1.4;
const float GLOW_TINT_PALE = 0.2;
const float GLOW_ADDED = 0.6;
// The light of the roads shades the paper around it like ink, so its bright middle stands out: share of shade per
// strength of the light and at most, colour of the shade
const float ROAD_SHADE = 2.0;
const float ROAD_SHADE_MAX = 0.35;
const vec3 ROAD_SHADE_INK = vec3(0.45, 0.30, 0.16);
// Golden glow between the shade and the middle: strength of the light where it starts and where it is full, its
// largest share and its colour (more saturated than the paper, so it reads as light and not as paper)
const float ROAD_GOLD_FROM = 0.04;
const float ROAD_GOLD_FULL = 0.30;
const float ROAD_GOLD_MAX = 0.8;
const vec3 ROAD_GOLD = vec3(1.0, 0.76, 0.28);
// Strength of the light from which it brightens the middle fully, and the colour of the bright middle
const float ROAD_CORE_FROM = 0.25;
const float ROAD_CORE_FULL = 0.65;
const vec3 ROAD_CORE = vec3(1.0, 0.97, 0.86);

// Share of the far view: 0 the world as it is, 1 the plan in full
uniform float planShare;
// 1 at the strong stage of map_look, 0 at the subtle one
uniform float planStrong;
// Pixel of the map at a pixel of the screen: planOrigin + gl_FragCoord.xy * planScale (the strokes and the grain stay
// on the land while the view scrolls)
uniform vec2 planOrigin;
uniform vec2 planScale;

// Share of a line of width (pixels) at a pixel coord (pixels across the lines) of lines spacing apart, smooth edges
float planLines(float coord, float spacing, float width)
{
    float away = abs(fract(coord / spacing) - 0.5) * spacing;
    return 1.0 - smoothstep(max(width * 0.5 - 0.5, 0.0), width * 0.5 + 0.5, away);
}

// Share of water of a colour
float planWater(vec3 c)
{
    return smoothstep(WATER_BLUE_FROM, WATER_BLUE_FULL, c.b - c.r) * step(c.g - WATER_GREEN_MARGIN, c.b);
}

float planWaterAt(vec2 uv)
{
    return planWater(texture2D(image, uv).rgb);
}

// The glow on a pixel of the plan of colour drawn: a light tone of its colour, the light on top
vec3 planGlow(vec3 drawn, vec3 light)
{
    float strength = max(light.r, max(light.g, light.b));
    vec3 tint = strength > 0.0 ? light / strength : vec3(1.0);
    vec3 tone = mix(clamp(mix(vec3(dot(tint, LUMA)), tint, GLOW_TINT_SATURATION), 0.0, 1.0), vec3(1.0), GLOW_TINT_PALE);
    return mix(drawn, tone, min(strength * GLOW_TINT, GLOW_TINT_MAX)) + light * GLOW_ADDED;
}

// The light of the roads on a pixel of the plan of colour drawn: shade around, golden glow, bright in the middle
vec3 planRoadLight(vec3 drawn, vec3 light)
{
    float strength = max(light.r, max(light.g, light.b));
    vec3 shaded = mix(drawn, drawn * ROAD_SHADE_INK / PAPER, min(strength * ROAD_SHADE, ROAD_SHADE_MAX));
    vec3 gold = mix(shaded, ROAD_GOLD, smoothstep(ROAD_GOLD_FROM, ROAD_GOLD_FULL, strength) * ROAD_GOLD_MAX);
    return mix(gold, ROAD_CORE, smoothstep(ROAD_CORE_FROM, ROAD_CORE_FULL, strength));
}

// The colour of the plan at a pixel of the world of colour rgb, with the masks of the colour pass (covered: r
// building, flag or figure, g road), the share of a player colour and the light of the roads and of the glow on it
vec3 sepiaPlan(vec2 uv, vec3 rgb, vec3 covered, float player, vec3 roadLit, vec3 glowLit)
{
    // Position on the map measured in pixels of the screen: fixed to the land while the view scrolls
    vec2 at = (planOrigin + gl_FragCoord.xy * planScale) / abs(planScale.x);
    float luma = dot(rgb, LUMA);
    float high = max(rgb.r, max(rgb.g, rgb.b));
    float sat = high > 0.0 ? (high - min(rgb.r, min(rgb.g, rgb.b))) / high : 0.0;

    // Paper with grain and stains
    float grain = valueNoise(at / GRAIN_SIZE) * 0.6 + valueNoise(at / (GRAIN_SIZE * 3.7)) * 0.4;
    float stain = valueNoise(at / MOTTLE_SIZE);
    float paperLight = 1.0 + (grain - 0.5) * 2.0 * GRAIN + (stain - 0.5) * 2.0 * MOTTLE;

    // Land: the darker the world, the more ink, as a wash and as diagonal hatching
    float dark = pow(max(1.0 - smoothstep(TONE_DARK, TONE_LIGHT, luma), 1e-4), TONE_GAMMA);
    float ink = dark * LAND_WASH;
    ink += LAND_HATCH * dark * planLines(at.x + at.y, LAND_HATCH_SPACING, LAND_HATCH_WIDTH * dark);
    // Mountains: hatching on the steep changes of the brightness of stone
    vec2 d = invSize * SLOPE_DISTANCE;
    float slope = length(vec2(dot(texture2D(image, uv + vec2(d.x, 0.0)).rgb - texture2D(image, uv - vec2(d.x, 0.0)).rgb,
                                  LUMA),
                              dot(texture2D(image, uv + vec2(0.0, d.y)).rgb - texture2D(image, uv - vec2(0.0, d.y)).rgb,
                                  LUMA)))
                  / (2.0 * SLOPE_DISTANCE);
    float stone = 1.0 - smoothstep(STONE_SATURATION_FULL, STONE_SATURATION, sat);
    ink += MOUNTAIN_HATCH * stone * smoothstep(SLOPE_FROM, SLOPE_FULL, slope)
           * planLines(at.x - at.y, MOUNTAIN_HATCH_SPACING, MOUNTAIN_HATCH_WIDTH);
    vec3 land = mix(PAPER * paperLight, INK, clamp(ink, 0.0, 1.0));

    // Water: light paper with short strokes in rows
    float row = floor(at.y / WATER_STROKE_SPACING);
    float along = at.x / WATER_STROKE_LENGTH + hashUnit(vec2(row, 17.0)) * 8.0;
    float stroke = step(1.0 - WATER_STROKE_SHARE, hashUnit(vec2(row, floor(along))));
    float inStroke = fract(along);
    stroke *= smoothstep(0.0, 0.08, inStroke) * (1.0 - smoothstep(0.55, 0.65, inStroke));
    stroke *= planLines(at.y + WATER_STROKE_SPACING * 0.5, WATER_STROKE_SPACING, WATER_STROKE_WIDTH);
    vec3 sea = mix(WATER_PAPER * paperLight, INK, stroke * WATER_STROKE_INK);
    float water = planWater(rgb) * (1.0 - player);

    // Coast: where the water ends within COAST_WIDTH
    vec2 c = invSize * COAST_WIDTH;
    float around = planWaterAt(uv + vec2(c.x, 0.0)) + planWaterAt(uv - vec2(c.x, 0.0))
                   + planWaterAt(uv + vec2(0.0, c.y)) + planWaterAt(uv - vec2(0.0, c.y));
    float coast = clamp(abs(around * 0.25 - water) * 2.0, 0.0, 1.0);

    vec3 plan = mix(land, sea, water);
    plan = mix(plan, INK, coast * COAST_INK);

    // What keeps its colour: buildings, flags and figures fully, roads and player colours mostly
    float keep = max(covered.r, max(covered.g * ROAD_COLOUR, player * PLAYER_COLOUR));
    float amount = planShare * mix(SUBTLE_STAGE, 1.0, planStrong);
    vec3 drawn = mix(rgb, mix(plan, rgb, keep), amount);
    return mix(drawn + roadLit + glowLit, planGlow(planRoadLight(drawn, roadLit), glowLit), amount);
}
#endif
