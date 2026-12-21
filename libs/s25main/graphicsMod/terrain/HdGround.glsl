// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later


// HD ground texture of a terrain (hdGround): the texture in world coordinates, three lookups per pixel with a random
// offset per corner of the triangle of cells around it, blended so that the contrast stays (no repetition, no blur).
#include "core/glsl/noise.glsl"
uniform float uHdOn;
uniform sampler2D uHdTex;
// ground position -> uv of the texture and -> cell coordinates (row major 2 x 2)
uniform vec4 uHdUv;
uniform vec4 uHdCell;
// cells over one period of the map (x, y; the period in y also moves y / 2 cells in x), unused, unused
uniform vec4 uHdCells;
// mean color of the texture, factor per channel (color match)
uniform vec3 uHdMean;
uniform vec3 uHdTint;
// Exponent of the weights of the corners: higher keeps one lookup alone over more of the cell
const float HD_SHARPNESS = 3.0;

// Random offset (uv) of a corner of the cells, the corner wrapped into one period of the map
vec2 hdCornerOffset(vec2 corner)
{
    float y = mod(corner.y, uHdCells.y);
    float x = mod(corner.x + 0.5 * (corner.y - y), uHdCells.x);
    return vec2(hashUnit(vec2(x, y) + vec2(5.0, 17.0)), hashUnit(vec2(x, y) + vec2(41.0, 3.0)));
}

vec3 terrainHdGround(vec2 ground)
{
    vec2 uv = vec2(dot(uHdUv.xy, ground), dot(uHdUv.zw, ground));
    vec2 c = vec2(dot(uHdCell.xy, ground), dot(uHdCell.zw, ground));
    vec2 base = floor(c);
    vec2 f = c - base;
    // Corners of the triangle: the first (0, 0) or (1, 1), then (1, 0) and (0, 1) with their weights
    bool upper = f.x + f.y > 1.0;
    vec2 first = upper ? base + 1.0 : base;
    vec3 w = upper ? vec3(f.x + f.y - 1.0, 1.0 - f.y, 1.0 - f.x) : vec3(1.0 - f.x - f.y, f.x, f.y);
    // Each corner always takes the same of the three lookups (colour (x - y) mod 3, all three differ in a triangle):
    // the offset of a lookup only jumps where its weight is 0, so the derivatives that pick the mipmap stay smooth
    float r = mod(base.x - base.y, 3.0);
    vec2 b = base + vec2(1.0, 0.0);
    vec2 d = base + vec2(0.0, 1.0);
    vec2 c0 = r < 0.5 ? first : (r < 1.5 ? d : b);
    vec2 c1 = r < 0.5 ? b : (r < 1.5 ? first : d);
    vec2 c2 = r < 0.5 ? d : (r < 1.5 ? b : first);
    vec3 wk = r < 0.5 ? w : (r < 1.5 ? w.zxy : w.yzx);
    wk = pow(max(wk, 0.0), vec3(HD_SHARPNESS));
    wk /= max(wk.x + wk.y + wk.z, 1e-6);
    vec3 s0 = texture2D(uHdTex, uv + hdCornerOffset(c0)).rgb;
    vec3 s1 = texture2D(uHdTex, uv + hdCornerOffset(c1)).rgb;
    vec3 s2 = texture2D(uHdTex, uv + hdCornerOffset(c2)).rgb;
    // Blend around the mean with the weights normalised to keep the variance (a plain mix would blur the contrast)
    vec3 detail = wk.x * (s0 - uHdMean) + wk.y * (s1 - uHdMean) + wk.z * (s2 - uHdMean);
    vec3 color = uHdMean + detail / sqrt(dot(wk, wk));
    return clamp(color * uHdTint, 0.0, 1.0);
}
