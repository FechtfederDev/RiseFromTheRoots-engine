// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// The pulse of the reach of a catapult (FarViewReachPulse.h), included by FarViewOverlay.glsl after fvNodes and fvOver.
// A spot of FV_KIND_BAND_PULSE holds the reach in nodes and the strength of the pulse in whole steps of FV_PULSE_WHOLE
// with its phase as the fraction. In the first FV_PULSE_TRAVEL of a loop a front of light runs out from the catapult
// to the rim of its reach, the rim flares up as it arrives and dies away until the next one starts; between two pulses
// the rim is a faint line. A spot of FV_KIND_PULSE_FRONT is the same without the rim.
#ifndef GRAPHICS_MOD_FAR_VIEW_REACH_PULSE_GLSL
#define GRAPHICS_MOD_FAR_VIEW_REACH_PULSE_GLSL

const int FV_KIND_BAND_PULSE = 12;
const int FV_KIND_PULSE_FRONT = 13;
const float FV_PULSE_WHOLE = 100.0;

// Share of a loop in which the front runs out to the rim, and the share before it arrives in which the rim flares up
const float FV_PULSE_TRAVEL = 0.5;
const float FV_PULSE_RISE = 0.06;
// The front: its crest and its soft edge outwards in pixels of the screen, its tail inwards falling to 1/e over this
// share of the reach, their opacities at the full strength. It grows in over the first FV_PULSE_EMERGE of its way and
// fades out over the last FV_PULSE_MERGE, where the flaring rim takes over, without a rim only just before its end.
const float FV_PULSE_CREST_PX = 2.5;
const float FV_PULSE_EDGE_PX = 1.5;
const float FV_PULSE_TAIL = 0.1;
const float FV_PULSE_CREST_ALPHA = 0.7;
const float FV_PULSE_TAIL_ALPHA = 0.16;
const float FV_PULSE_EMERGE = 0.08;
const float FV_PULSE_MERGE = 0.2;
const float FV_PULSE_FRONT_MERGE = 0.06;
// The rim: a line this many pixels of the screen wide (wider when near, as the rim of a front line), its opacity at
// rest and flared, a glow inwards falling to a third over FV_PULSE_GLOW_PX with its opacity and its light flared
const float FV_PULSE_LINE_PX = 2.0;
const float FV_PULSE_REST_ALPHA = 0.18;
const float FV_PULSE_FLARE_ALPHA = 1.0;
const float FV_PULSE_GLOW_PX = 16.0;
const float FV_PULSE_GLOW_ALPHA = 0.5;
const float FV_PULSE_GLOW_LIGHT = 0.45;
// Flared, the colour of the band turns towards this hot light by this share and cools down again as it dies away; the
// front is a little hot all its way
const vec3 FV_PULSE_HOT = vec3(1.0, 0.86, 0.55);
const float FV_PULSE_HOT_SHARE = 0.6;
const float FV_PULSE_FRONT_HOT = 0.35;

// Strength (x) and phase (y) of a spot of the pulse from its strength
vec2 fvPulseOf(float strengthAndPhase)
{
    return vec2(floor(strengthAndPhase) / FV_PULSE_WHOLE, fract(strengthAndPhase));
}

// How much the rim flares at the phase: rising as the front arrives, dying away until the next one starts
float fvPulseFlare(float phase)
{
    if(phase < FV_PULSE_TRAVEL)
        return smoothstep(FV_PULSE_TRAVEL - FV_PULSE_RISE, FV_PULSE_TRAVEL, phase);
    float left = 1.0 - (phase - FV_PULSE_TRAVEL) / (1.0 - FV_PULSE_TRAVEL);
    return left * left * left;
}

// Opacity of the front at nodes from the catapult (reach those of its rim) at the phase, px pixels of the map per node
// across the edge there, screenPx those per pixel of the screen, fading out over the last merge of its way. The tail is
// measured in nodes: its hexagon has no seam where the sides meet.
float fvPulseWave(float nodes, float reach, float phase, float px, float screenPx, float merge)
{
    if(phase >= FV_PULSE_TRAVEL)
        return 0.0;
    float way = phase / FV_PULSE_TRAVEL;
    float behindNodes = way * reach - nodes;
    float behindPx = behindNodes * px / screenPx;
    float crest = 1.0 - smoothstep(0.0, FV_PULSE_CREST_PX, abs(behindPx));
    float tail = behindNodes >= 0.0 ? exp(-behindNodes / (FV_PULSE_TAIL * reach))
                                    : 1.0 - smoothstep(0.0, FV_PULSE_EDGE_PX, -behindPx);
    float within = smoothstep(-screenPx, screenPx, (reach - nodes) * px);
    float life = smoothstep(0.0, FV_PULSE_EMERGE, way) * (1.0 - smoothstep(1.0 - merge, 1.0, way));
    return within * life * max(FV_PULSE_CREST_ALPHA * crest, FV_PULSE_TAIL_ALPHA * tail);
}

// The colour of the front
vec3 fvPulseFrontColour(vec3 colour)
{
    return mix(colour, FV_PULSE_HOT, FV_PULSE_FRONT_HOT);
}

// The rim of the reach at sd pixels of the map inside of its edge (inside the share of the pixel within it), with the
// pulse of strength at the phase: a faint line at rest, flaring up with a glow inwards as the front arrives
void fvPulseRim(float sd, float inside, float strength, float phase, vec3 colour, float screenPx, inout vec4 ink,
                inout vec3 add)
{
    // (in pixels of the screen times the width of a line, which grows when near, as the rim of a front line)
    float unit = screenPx * max(1.0, FV_BAND_RIM_LINE / screenPx);
    float s = sd / unit;
    float flare = fvPulseFlare(phase) * strength;
    vec3 hot = mix(colour, FV_PULSE_HOT, FV_PULSE_HOT_SHARE * min(flare, 1.0));
    float lineA = inside * (1.0 - smoothstep(FV_PULSE_LINE_PX, FV_PULSE_LINE_PX + 1.0, s));
    float glow = inside * exp(-1.0986 * max(s, 0.0) / FV_PULSE_GLOW_PX) * flare;
    ink = fvOver(ink, hot, clamp(FV_PULSE_GLOW_ALPHA * glow, 0.0, 1.0));
    ink = fvOver(ink, hot, clamp(mix(FV_PULSE_REST_ALPHA, FV_PULSE_FLARE_ALPHA, min(flare, 1.0)) * lineA, 0.0, 1.0));
    add = max(add, hot * FV_PULSE_GLOW_LIGHT * min(glow, 1.0));
}

#endif
