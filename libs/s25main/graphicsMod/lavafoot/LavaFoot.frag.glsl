// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform sampler2D tex;
uniform vec4 uvRect;        // texture coordinates of the sprite at its left, top, right and bottom edge
uniform vec2 uvPerWorld;    // change of the texture coordinates per world pixel to the right and downwards
uniform float minAlpha;     // texels with this alpha or less are not part of the body
uniform float strength;     // how much the node stands in the lava (0 .. 1)
uniform float ringStrength; // strength of the ring of melt (0 .. 1)
uniform vec2 node;          // the node of the object: its own pattern of the ring
varying vec2 vUv;
varying vec4 vColor;

#include "core/glsl/noise.glsl"

// Rock darkened to a neutral grey (no brown cast: grey rock stays grey); the darkening fades towards the top: at
// DARK_TOP_SHARE of it at the tip, over DARK_HEIGHT world pixels
const vec3 DARK = vec3(0.42, 0.42, 0.43);
const float DARK_TOP_SHARE = 0.3;
const float DARK_HEIGHT = 14.0;
// Glow of the lava around the foot, added as with a screen: a share GLOW_TOP is left at the top (none: the glow
// is only at the foot), the rest fades out over GLOW_HEIGHT world pixels above the lower edge of the body
const vec3 GLOW = vec3(0.58, 0.19, 0.022);
const float GLOW_TOP = 0.0;
const float GLOW_HEIGHT = 2.5;
// The lowest FOOT_HEIGHT world pixels of the body glimmer: half way to the colour of embers at the edge
const vec3 FOOT_COLOR = vec3(0.35, 0.10, 0.03);
const float FOOT_HEIGHT = 2.7;
const float FOOT_SHARE = 0.5;
// Ring of melt on the ground around the lowest RING_BAND world pixels of the body: RING_RADIUS world pixels to the
// sides, half of it up and down (flat as the ground), with a soft edge of RING_SOFTNESS; its strength varies over
// cells of RING_CELL world pixels
const float RING_BAND = 1.7;
const float RING_RADIUS = 1.7;
const float RING_SOFTNESS = 0.8;
const float RING_CELL = 2.5;
const float RING_MAX = 0.95;
const vec3 RING_GLOW = vec3(1.0, 0.42, 0.06);
const vec3 RING_HOT = vec3(1.0, 0.75, 0.3);
// The denser the ring, the more of it is hot
const float RING_HOT_SHARE = 0.4;
// Taps on the outer ellipse count less, so the ring fades out there; the cover of a full ring reaches 1 early
const float RING_OUTER_WEIGHT = 0.6;
const float RING_COVER_GAIN = 1.2;
// The pattern scales the ring by RING_PATTERN_GAIN times RING_PATTERN_MIN up to RING_PATTERN_MIN + RING_PATTERN_RANGE
const float RING_PATTERN_MIN = 0.35;
const float RING_PATTERN_RANGE = 0.9;
const float RING_PATTERN_GAIN = 1.2;
// Shift of the pattern per node, so neighbouring rocks of the same sprite do not repeat it
const vec2 NODE_SHIFT = vec2(7.31, 3.17);
// A pixel this opaque hides the ring below it
const float OPAQUE_ALPHA = 0.99;
// The lower edge is searched in fine steps close to the pixel, then in coarse ones (world pixels)
const float FINE_STEP = 0.5;
const int FINE_STEPS = 6;
const float COARSE_STEP = 2.0;
const int COARSE_STEPS = 12;
const int RING_TAPS = 8;
// Alpha above which the soft edge of a sprite counts as covered
const float COVERED_ALPHA = 0.15;

bool isInside(vec2 uv)
{
    vec2 lo = min(uvRect.xy, uvRect.zw);
    vec2 hi = max(uvRect.xy, uvRect.zw);
    return all(greaterThanEqual(uv, lo)) && all(lessThanEqual(uv, hi));
}

float bodyAlpha(vec2 uv)
{
    if(!isInside(uv))
        return 0.0;
    float a = texture2D(tex, uv).a;
    return a > minAlpha ? a : 0.0;
}

// The body for the ring: its silhouette at half alpha
bool isBody(vec2 uv)
{
    return bodyAlpha(uv) > 0.5;
}

// The body for the height above its lower edge: also the soft edge, so the edge of the sprite does not glimmer
bool isCovered(vec2 uv)
{
    return bodyAlpha(uv) > COVERED_ALPHA;
}

vec2 below(float worldPixels)
{
    return vec2(0.0, worldPixels * uvPerWorld.y);
}

// Height of a pixel of the body above the lower edge of the body in its column, in world pixels
float heightAboveEdge(vec2 uv)
{
    for(int i = 1; i <= FINE_STEPS; i++)
    {
        if(!isCovered(uv + below(float(i) * FINE_STEP)))
            return (float(i) - 0.5) * FINE_STEP;
    }
    float fine = float(FINE_STEPS) * FINE_STEP;
    for(int i = 1; i <= COARSE_STEPS; i++)
    {
        if(!isCovered(uv + below(fine + float(i) * COARSE_STEP)))
            return fine + (float(i) - 0.5) * COARSE_STEP;
    }
    return fine + float(COARSE_STEPS) * COARSE_STEP;
}

// True if the point is on the lowest RING_BAND world pixels of the body, where its lower edge runs across: nothing
// below it and beside that (a ragged vertical edge of a sprite is no foot)
bool isLowEdge(vec2 uv)
{
    vec2 under = uv + below(RING_BAND);
    vec2 side = vec2(uvPerWorld.x, 0.0);
    return isBody(uv) && !isCovered(under) && !isCovered(under - side) && !isCovered(under + side);
}

// Cover of the ring at a pixel off the body (0 .. 1): taps on an inner and an outer flat ellipse around it
float ringCover(vec2 uv)
{
    float cover = 0.0;
    for(int i = 0; i < RING_TAPS; i++)
    {
        float angle = (float(i) + 0.5) * (6.2831853 / float(RING_TAPS));
        vec2 dir = vec2(cos(angle), 0.5 * sin(angle));
        if(isLowEdge(uv + dir * RING_RADIUS * uvPerWorld))
            cover += 1.0;
        if(isLowEdge(uv + dir * (RING_RADIUS + RING_SOFTNESS) * uvPerWorld))
            cover += RING_OUTER_WEIGHT;
    }
    return clamp(cover * RING_COVER_GAIN, 0.0, 1.0);
}

void main()
{
    vec4 texel = isInside(vUv) ? texture2D(tex, vUv) : vec4(0.0);
    float a = texel.a > minAlpha ? texel.a * vColor.a : 0.0;
    vec3 rock = texel.rgb * vColor.rgb;
    if(a > 0.0)
    {
        float h = heightAboveEdge(vUv);
        float darkness = strength * (DARK_TOP_SHARE + (1.0 - DARK_TOP_SHARE) * exp(-h / DARK_HEIGHT));
        rock *= mix(vec3(1.0), DARK, darkness);
        vec3 glow = clamp(GLOW * (GLOW_TOP + (1.0 - GLOW_TOP) * exp(-h / GLOW_HEIGHT)) * strength, 0.0, 1.0);
        rock = 1.0 - (1.0 - rock) * (1.0 - glow);
        float foot = clamp(1.0 - h / FOOT_HEIGHT, 0.0, 1.0) * FOOT_SHARE * strength;
        rock = mix(rock, FOOT_COLOR, foot);
    }
    float ring = 0.0;
    if(a < OPAQUE_ALPHA && ringStrength > 0.0)
    {
        vec2 local = (vUv - uvRect.xy) / uvPerWorld;
        float pattern = valueNoise(local / RING_CELL + node * NODE_SHIFT);
        ring = clamp(ringCover(vUv) * (RING_PATTERN_MIN + RING_PATTERN_RANGE * pattern) * RING_PATTERN_GAIN, 0.0,
                     RING_MAX) * ringStrength * strength;
    }
    vec3 melt = mix(RING_GLOW, RING_HOT, RING_HOT_SHARE * ring);
    float alpha = a + ring * (1.0 - a);
    if(alpha <= 0.0)
        discard;
    gl_FragColor = vec4((rock * a + melt * ring * (1.0 - a)) / alpha, alpha);
}
