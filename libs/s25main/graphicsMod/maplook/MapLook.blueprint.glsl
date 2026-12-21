// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GRAPHICS_MOD_MAP_LOOK_BLUEPRINT_GLSL
#define GRAPHICS_MOD_MAP_LOOK_BLUEPRINT_GLSL
// Blueprint view of the far view: the ground in calm slate blue, every object of the world as it is drawn (the sprites of
// the graphics set in use) turned into a two-tone slate ramp by its brightness at a low opacity with a thin outline, the
// highlighted buildings in their own colours with a shimmer of gold (of copper in the workshops view), the roads
// between them in flowing gold. Included by MapLook.colour.frag.glsl after MapLook.sepia.glsl (the water test and the
// coast width), which declares image, cover, invSize and LUMA. Colours are sRGB 0..1, lengths are pixels of the screen
// unless a name says the world.
// With the switch glsl_reload the game reads this file again as soon as it is saved.

// Opacity of the objects over the ground, strength and width (pixels) of their outline, strength of the gold
uniform vec4 bpLook;
// Seconds, for the flow of the gold roads
uniform float bpTime;
// Share of the gold shimmer round the highlighted buildings (1, less in the goods and roads view)
uniform float bpShimmer;
// Share of copper in the shimmer and the outline of the highlighted buildings: 0 gold, 1 copper (the workshops view)
uniform float bpCopper;
// Lift of the brightness of a highlighted workshop at the top of its pulse (a share, the workshops view), 0 none: then
// the blue of the cover holds no pulse
uniform float bpPulse;
// The highlighted buildings have a golden outline and the outline of the toned objects (1) or none (0)
uniform float bpHighlightOutline;
// The chain of the workshops view: its roads lit as the gold roads (x, 1 or 0) and the opacity of the outline of the
// accent round its buildings (y, 0 none)
uniform vec2 bpChain;
// The light of the borders times this (FarViewMapTable: more on the map table, where the own border is strong and
// the borders of others are dashes, else 1)
uniform float bpBorderGain;

// ---- Ground ----
// Slate blue of the land from its darkest to its brightest tone, and the brightness of the world that spans them
const vec3 GROUND_DARK = vec3(0.106, 0.145, 0.192);
const vec3 GROUND_LIGHT = vec3(0.145, 0.192, 0.251);
const float GROUND_TONE_FROM = 0.05;
const float GROUND_TONE_TO = 0.55;
// Water is darker, the coast a thin light line of this colour and share
const vec3 WATER_COLOUR = vec3(0.070, 0.102, 0.145);
const vec3 SHORE_COLOUR = vec3(0.45, 0.56, 0.66);
const float SHORE_SHARE = 0.55;
// Half width of the coast line, as in the sepia plan
const float SHORE_WIDTH = 1.5;
// Body of the roads: a little lighter ground, share
const vec3 ROAD_BODY_COLOUR = vec3(0.30, 0.38, 0.48);
const float ROAD_BODY_SHARE = 0.22;
// Light of the borders and flags on the ground, share
const float BORDER_LIGHT = 0.35;
// What lies under an object (its own ground is hidden): the middle tone of the land
const vec3 UNDER_OBJECT = vec3(0.126, 0.168, 0.222);

// ---- Objects ----
// Dark and bright end of the ramp the brightness of an object is laid on, and the brightness of the sprites that span it
const vec3 RAMP_DARK = vec3(0.106, 0.145, 0.200);
const vec3 RAMP_LIGHT = vec3(0.525, 0.624, 0.722);
const float OBJECT_LUMA_LOW = 0.04;
const float OBJECT_LUMA_HIGH = 0.72;
// Colour of the outline
const vec3 OUTLINE_COLOUR = vec3(0.769, 0.831, 0.886);

// ---- Highlight ----
// Cover from which a highlighted object shows its own colours, and how fast they come in above it
const float KEPT_FROM = 0.35;
const float KEPT_GAIN = 3.0;
// Gold of the shimmer and the roads, their bright middle and the pale crest of a pulse
const vec3 GOLD = vec3(0.886, 0.706, 0.369);
const vec3 GOLD_CORE = vec3(1.0, 0.886, 0.549);
const vec3 GOLD_PALE = vec3(1.0, 0.961, 0.847);
// Copper of the shimmer and the outline in the workshops view, and its bright middle
const vec3 COPPER = vec3(0.788, 0.482, 0.282);
const vec3 COPPER_CORE = vec3(0.976, 0.706, 0.510);
// The strength of the gold at the default of the setting is 1: its share of this multiplies it
const float GOLD_GAIN = 2.0;
// Reach of the shimmer round a highlighted building in pixels of the world, its strength
const float SHIMMER_REACH = 7.0;
const float SHIMMER_STRENGTH = 0.55;
// The pulse of a workshop tints its colours this much towards the bright copper, and lifts the shimmer round it this
// many times as much as its brightness
const float PULSE_TINT = 0.25;
const float PULSE_SHIMMER_GAIN = 3.0;
// Share of the ground under the light of a road from which it is the bright middle, and of the halo round it
const float THREAD_CORE_FROM = 0.80;
const float THREAD_CORE_FULL = 0.97;
const float THREAD_HALO = 0.35;
// Flow of the gold roads: length of a wave in pixels of the world and speed in waves per second
const float FLOW_WAVELENGTH = 36.0;
const float FLOW_SPEED = 0.7;

float bpObject(vec2 uv)
{
    return texture2D(cover, uv).a;
}

float bpHighlight(vec2 uv)
{
    return texture2D(cover, uv).r;
}

// The highlight (r) and the pulse (b) of the cover at a pixel
vec2 bpHighlightPulse(vec2 uv)
{
    return texture2D(cover, uv).rb;
}

// What the outline runs round: every object, or without the outline of the highlighted only the toned ones
float bpOutlined(vec2 uv)
{
    vec4 c = texture2D(cover, uv);
    return c.a * mix(1.0 - c.r, 1.0, bpHighlightOutline);
}

// The colour of the blueprint at a pixel of the world of colour rgb with the masks of the colour pass (r highlighted
// buildings, g the body of a road, b the light of the gold roads or with the pulse the level of the pulse of the
// highlighted times their opacity, a every object) and the light of the borders
vec3 blueprintPlan(vec2 uv, vec3 rgb, vec4 covered, vec3 glowLit)
{
    float object = covered.a;
    float kept = covered.r;
    float luma = dot(rgb, LUMA);

    // Ground: calm slate from the brightness of the world, darker water with a light coast line
    float water = planWater(rgb) * (1.0 - object);
    vec3 ground = mix(GROUND_DARK, GROUND_LIGHT, smoothstep(GROUND_TONE_FROM, GROUND_TONE_TO, luma));
    ground = mix(ground, WATER_COLOUR, water);
    vec2 c = invSize * SHORE_WIDTH;
    float around = planWaterAt(uv + vec2(c.x, 0.0)) + planWaterAt(uv - vec2(c.x, 0.0)) + planWaterAt(uv + vec2(0.0, c.y))
                   + planWaterAt(uv - vec2(0.0, c.y));
    float shore = clamp(abs(around * 0.25 - water) * 2.0, 0.0, 1.0) * (1.0 - object);
    ground = mix(ground, SHORE_COLOUR, shore * SHORE_SHARE);
    ground = mix(ground, ROAD_BODY_COLOUR, covered.g * ROAD_BODY_SHARE * (1.0 - object));
    ground += glowLit * BORDER_LIGHT * bpBorderGain;

    // Objects: the brightness on the ramp over the ground at the opacity of the setting
    float tone = clamp((luma - OBJECT_LUMA_LOW) / (OBJECT_LUMA_HIGH - OBJECT_LUMA_LOW), 0.0, 1.0);
    vec3 result = mix(mix(ground, UNDER_OBJECT, object), mix(RAMP_DARK, RAMP_LIGHT, tone), object * bpLook.x);

    // Thin outline round the objects, the opacity falling off smoothly over the width
    vec2 w = invSize * bpLook.z;
    vec2 d = w * 0.7071;
    float outer = max(max(bpOutlined(uv + vec2(w.x, 0.0)), bpOutlined(uv - vec2(w.x, 0.0))),
                      max(bpOutlined(uv + vec2(0.0, w.y)), bpOutlined(uv - vec2(0.0, w.y))));
    outer = max(outer, max(max(bpOutlined(uv + d), bpOutlined(uv - d)), max(bpOutlined(uv + vec2(d.x, -d.y)),
                                                                                 bpOutlined(uv + vec2(-d.x, d.y)))));
    result = mix(result, OUTLINE_COLOUR, clamp(outer - object, 0.0, 1.0) * bpLook.y);

    float gold = bpLook.w * GOLD_GAIN;
    vec3 accent = mix(GOLD, COPPER, bpCopper);
    vec3 accentCore = mix(GOLD_CORE, COPPER_CORE, bpCopper);

    // Gold roads (copper in the workshops view): halo and a thin bright middle with pulses flowing along (the phase
    // runs along the map, so the pulses of roads in different directions run at different speeds)
    float onGround = 1.0 - max(kept, object);
    float thread = bpPulse > 0.0 && bpChain.x < 0.5 ? 0.0 : covered.b;
    vec2 at = planOrigin + gl_FragCoord.xy * planScale;
    float wave = 0.5 + 0.5 * sin(6.2831853 * ((at.x * 0.6 + at.y) / FLOW_WAVELENGTH - bpTime * FLOW_SPEED));
    float pulse = wave * wave;
    float core = smoothstep(THREAD_CORE_FROM, THREAD_CORE_FULL, thread);
    result = mix(result, accent, smoothstep(0.02, 0.6, thread) * THREAD_HALO * gold * onGround);
    result = mix(result, mix(accentCore, GOLD_PALE, pulse), core * (0.55 + 0.45 * pulse) * min(gold, 1.0) * onGround);

    // Highlighted buildings: their own colours, and a shimmer of gold or copper round them
    float reach = max(SHIMMER_REACH / abs(planScale.x), 2.0);
    vec2 r = invSize * reach;
    vec2 h = invSize * reach * 0.5;
    vec2 rd = r * 0.7071;
    vec2 hd = h * 0.7071;
    vec2 spreads = bpHighlightPulse(uv + vec2(r.x, 0.0)) + bpHighlightPulse(uv - vec2(r.x, 0.0))
                   + bpHighlightPulse(uv + vec2(0.0, r.y)) + bpHighlightPulse(uv - vec2(0.0, r.y))
                   + bpHighlightPulse(uv + rd) + bpHighlightPulse(uv - rd) + bpHighlightPulse(uv + vec2(rd.x, -rd.y))
                   + bpHighlightPulse(uv + vec2(-rd.x, rd.y)) + bpHighlightPulse(uv + vec2(h.x, 0.0))
                   + bpHighlightPulse(uv - vec2(h.x, 0.0)) + bpHighlightPulse(uv + vec2(0.0, h.y))
                   + bpHighlightPulse(uv - vec2(0.0, h.y)) + bpHighlightPulse(uv + hd) + bpHighlightPulse(uv - hd)
                   + bpHighlightPulse(uv + vec2(hd.x, -hd.y)) + bpHighlightPulse(uv + vec2(-hd.x, hd.y));
    float spread = spreads.x;
    // (the pulse of the highlighted near by: the mean of their levels)
    float shimmerPulse = bpPulse * spreads.y / max(spread, 0.001);
    float shimmer = clamp(spread / 16.0 * 2.2, 0.0, 1.0) * (1.0 - kept) * (1.0 + PULSE_SHIMMER_GAIN * shimmerPulse);
    result = mix(result, accent, shimmer * SHIMMER_STRENGTH * bpShimmer * min(gold, 1.0));
    vec2 e = invSize * max(bpLook.z, 1.0);
    float edge = max(max(bpHighlight(uv + vec2(e.x, 0.0)), bpHighlight(uv - vec2(e.x, 0.0))),
                     max(bpHighlight(uv + vec2(0.0, e.y)), bpHighlight(uv - vec2(0.0, e.y))));
    result = mix(result, accentCore,
                 clamp(edge - kept, 0.0, 1.0) * 0.6 * min(gold, 1.0) * max(bpHighlightOutline, bpChain.y));
    vec3 colour = clamp(rgb * vec3(1.04, 1.0, 0.92) * 0.95, 0.0, 1.0);
    // A pulsing workshop: brighter and towards the bright copper by its level
    float lift = bpPulse * clamp(covered.b / max(kept, 0.004), 0.0, 1.0);
    colour = clamp(mix(colour, accentCore, lift * PULSE_TINT) * (1.0 + lift), 0.0, 1.0);
    return mix(result, colour, clamp((kept - KEPT_FROM) * KEPT_GAIN, 0.0, 1.0));
}
#endif
