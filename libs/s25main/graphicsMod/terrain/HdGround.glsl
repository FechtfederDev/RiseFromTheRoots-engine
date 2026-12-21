// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GRAPHICS_MOD_HD_GROUND_GLSL
#define GRAPHICS_MOD_HD_GROUND_GLSL
// HD ground of a terrain (hdGround): a texture or a blend of materials in world coordinates, three lookups per texture
// and pixel with a random offset per corner of the triangle of cells around it, blended so that the contrast stays (no
// repetition, no blur).
#include "core/glsl/noise.glsl"
uniform float uHdOn;
uniform sampler2D uHdTex;
// ground position -> uv of the texture and -> cell coordinates (row major 2 x 2)
uniform vec4 uHdUv;
uniform vec4 uHdCell;
// cells over one period of the map (x, y; the period in y also moves y / 2 cells in x), unused, unused
uniform vec4 uHdCells;
// mean color of the texture, factor per channel (color match); 1: the factor only on the grass (hdGrassShare)
uniform vec3 uHdTint;
uniform vec3 uHdMean;
uniform float uHdTintOnGrass;
// shift of the mipmap level of the lookups (negative sharper)
uniform float uHdMipBias;
// 1: the blend of the materials instead of the texture. Per material its texture (color, height in alpha), its uv
// (as uHdUv), its mean (color, height) and its lead; variety, edge, height blend and the number of materials; the
// weight map (noise per material, 0..1 for -HD_WEIGHT_RANGE..HD_WEIGHT_RANGE) and ground position -> its uv
uniform float uHdMaterials;
uniform sampler2D uHdMat[4];
uniform vec4 uHdMatUv[4];
uniform vec4 uHdMatMean[4];
uniform vec4 uHdLead;
uniform vec4 uHdBlend;
uniform sampler2D uHdWeights;
uniform vec2 uHdWeightScale;
// Exponent of the weights of the corners: higher keeps one lookup alone over more of the cell
const float HD_SHARPNESS = 3.0;
// Range of the noise in the weight map (hdGround::WEIGHT_RANGE)
const float HD_WEIGHT_RANGE = 3.0;
// Green above red and blue from which a color is all grass (the grass of the HD meadows is about 0.11 to 0.13 above)
const float HD_GRASS_GREEN = 0.1;

// The corners of the triangle of cells around the pixel, in the order of the lookups, their weights and the factor
// that keeps the variance of the blend
vec2 hdCorner0;
vec2 hdCorner1;
vec2 hdCorner2;
vec3 hdWeight;
float hdNorm;

// Random offset (uv) of a corner of the cells, the corner wrapped into one period of the map, its own per seed
vec2 hdCornerOffset(vec2 corner, vec2 seed)
{
    float y = mod(corner.y, uHdCells.y);
    float x = mod(corner.x + 0.5 * (corner.y - y), uHdCells.x);
    return vec2(hashUnit(vec2(x, y) + seed), hashUnit(vec2(x, y) + seed + vec2(36.0, -14.0)));
}

void hdCorners(vec2 ground)
{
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
    hdCorner0 = r < 0.5 ? first : (r < 1.5 ? d : b);
    hdCorner1 = r < 0.5 ? b : (r < 1.5 ? first : d);
    hdCorner2 = r < 0.5 ? d : (r < 1.5 ? b : first);
    vec3 wk = r < 0.5 ? w : (r < 1.5 ? w.zxy : w.yzx);
    wk = pow(max(wk, 0.0), vec3(HD_SHARPNESS));
    hdWeight = wk / max(wk.x + wk.y + wk.z, 1e-6);
    hdNorm = 1.0 / sqrt(dot(hdWeight, hdWeight));
}

// A texture at uv with the three lookups of the corners, blended around its mean with the weights normalised to keep
// the variance (a plain mix would blur the contrast)
vec4 hdLookup(sampler2D tex, vec2 uv, vec4 mean, vec2 seed)
{
    vec4 s0 = texture2D(tex, uv + hdCornerOffset(hdCorner0, seed), uHdMipBias);
    vec4 s1 = texture2D(tex, uv + hdCornerOffset(hdCorner1, seed), uHdMipBias);
    vec4 s2 = texture2D(tex, uv + hdCornerOffset(hdCorner2, seed), uHdMipBias);
    return mean + (hdWeight.x * (s0 - mean) + hdWeight.y * (s1 - mean) + hdWeight.z * (s2 - mean)) * hdNorm;
}

vec2 hdUv(vec4 m, vec2 ground)
{
    return vec2(dot(m.xy, ground), dot(m.zw, ground));
}

// The materials: per material its lead, the noise of the weight map and its height against its mean; those within the
// edge of the highest value blend by their distance to it, so a material shows first on its own high spots
vec3 hdMaterials(vec2 ground)
{
    vec4 noise = (texture2D(uHdWeights, ground * uHdWeightScale) * 2.0 - 1.0) * HD_WEIGHT_RANGE;
    vec4 m0 = hdLookup(uHdMat[0], hdUv(uHdMatUv[0], ground), uHdMatMean[0], vec2(11.0, 29.0));
    vec4 m1 = m0;
    vec4 m2 = m0;
    vec4 m3 = m0;
    if(uHdBlend.w > 1.5)
        m1 = hdLookup(uHdMat[1], hdUv(uHdMatUv[1], ground), uHdMatMean[1], vec2(23.0, 7.0));
    if(uHdBlend.w > 2.5)
        m2 = hdLookup(uHdMat[2], hdUv(uHdMatUv[2], ground), uHdMatMean[2], vec2(31.0, 47.0));
    if(uHdBlend.w > 3.5)
        m3 = hdLookup(uHdMat[3], hdUv(uHdMatUv[3], ground), uHdMatMean[3], vec2(53.0, 19.0));
    vec4 height = vec4(m0.a - uHdMatMean[0].a, m1.a - uHdMatMean[1].a, m2.a - uHdMatMean[2].a, m3.a - uHdMatMean[3].a);
    vec4 v = uHdLead + uHdBlend.x * noise + uHdBlend.z * height;
    float top = max(max(v.x, v.y), max(v.z, v.w));
    vec4 w = max(v - top + uHdBlend.y, 0.0);
    w /= max(dot(w, vec4(1.0)), 1e-6);
    return w.x * m0.rgb + w.y * m1.rgb + w.z * m2.rgb + w.w * m3.rgb;
}

// Share of the grass in a color of a ground of grass with sand or flowers: 0 where green is not above red and blue
// (sand, flowers, gray), 1 from HD_GRASS_GREEN above them
float hdGrassShare(vec3 color)
{
    return clamp((color.g - max(color.r, color.b)) / HD_GRASS_GREEN, 0.0, 1.0);
}

vec3 terrainHdGround(vec2 ground)
{
    hdCorners(ground);
    vec3 color;
    if(uHdMaterials > 0.5)
        color = hdMaterials(ground);
    else
        color = hdLookup(uHdTex, hdUv(uHdUv, ground), vec4(uHdMean, 0.0), vec2(5.0, 17.0)).rgb;
    vec3 tint = uHdTintOnGrass > 0.5 ? mix(vec3(1.0), uHdTint, hdGrassShare(color)) : uHdTint;
    return clamp(color * tint, 0.0, 1.0);
}
#endif
