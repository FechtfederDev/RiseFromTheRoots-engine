// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

// Overlay of the views of the far view (FarViewOverlay.h), included by the colour pass of the map look. It needs
// planOrigin and planScale (the pixel of the map at a pixel of the screen) and the sampler cover.
// Spots: fvA = (x, y in pixels of the map, radius, strength), fvB = (colour rgb, kind). Kinds: 0 a soft round light
// on
// the ground (radius in pixels), 1 lines of the strength (radius = reach in nodes), 2 an aura of the reach (nodes),
// 3 a mark that shines over everything (pixels), 4 an even band of a reach with a fixed edge (radius in nodes as the
// game counts them, strength the opacity inside of the edge).
#ifndef GRAPHICS_MOD_FAR_VIEW_OVERLAY_GLSL
#define GRAPHICS_MOD_FAR_VIEW_OVERLAY_GLSL

#define FV_MAX 96
uniform int fvCount;
uniform vec4 fvA[FV_MAX];
uniform vec4 fvB[FV_MAX];
// Width of the edge in pixels of the map, colour inside of it, flicker, merge (0 maximum, 1 sum of the field)
uniform vec4 fvP;
uniform float fvTime;

// Value of the aura field at its rim, and the ln of it (the field falls as T ^ (r ^ 4) with r the distance in reaches)
const float FV_RIM = 0.4;
const float FV_LN_RIM = 0.9163;

float fvHash(vec2 p)
{
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

float fvNoise(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(fvHash(i), fvHash(i + vec2(1.0, 0.0)), f.x), mix(fvHash(i + vec2(0.0, 1.0)), fvHash(i + vec2(1.0, 1.0)), f.x), f.y);
}

// Glow of a power: dark red matt, orange, gold, white hot (the brightness only rises; FarViewOverlay::getGlowColour)
vec3 fvGlow(float power)
{
    float p = clamp(power, 0.0, 1.0) * 3.0;
    vec3 c0 = vec3(0.38, 0.07, 0.05);
    vec3 c1 = vec3(0.90, 0.36, 0.07);
    vec3 c2 = vec3(1.00, 0.74, 0.22);
    vec3 c3 = vec3(1.00, 0.96, 0.82);
    if(p < 1.0)
        return mix(c0, c1, p);
    if(p < 2.0)
        return mix(c1, c2, p - 1.0);
    return mix(c2, c3, p - 2.0);
}

// Distance in nodes as a rounded hexagon (the reach of the land), its gradient in nodes per pixel in g
float fvReach(vec2 d, out vec2 g)
{
    vec2 a = abs(d);
    float v = a.y / 28.0;
    float h = (a.x + a.y) / 56.0;
    float s = v * v * v * v + h * h * h * h;
    float r = sqrt(sqrt(s));
    float r3 = max(r * r * r, 1e-4);
    g = vec2(h * h * h * sign(d.x) / 56.0, (v * v * v / 28.0 + h * h * h / 56.0) * sign(d.y)) / r3;
    return r;
}

// Width of the fixed edge of a band in pixels of the screen, and its opacity
const float FV_BAND_EDGE_PX = 2.0;
const float FV_BAND_EDGE_ALPHA = 0.85;

// Distance in nodes as the game counts it (World::CalcDistance, FarViewOverlay::getNodeDistance), a hexagon flat at the
// top and the bottom; px the pixels of the map per node across its edge there
float fvNodes(vec2 d, out float px)
{
    vec2 a = abs(d);
    float rows = a.y / 28.0;
    float across = a.x / 56.0 + rows * 0.5;
    // (across the slanted sides a node is 56 pixels along the row and 28 down: 56 / sqrt(2) across the edge)
    px = rows >= across ? 28.0 : 39.6;
    return max(rows, across);
}

// Layer over: premultiplied top over the layers below
vec4 fvOver(vec4 below, vec3 colour, float alpha)
{
    return vec4(colour * alpha + below.rgb * (1.0 - alpha), alpha + below.a * (1.0 - alpha));
}

// The overlay at the pixel w of the map with the share of water there: ink (premultiplied colour, opacity) laid over the
// ground, add the light added onto it, mark the light of the marks added onto everything
void fvOverlay(vec2 w, float water, out vec4 ink, out vec3 add, out vec3 mark)
{
    ink = vec4(0.0);
    add = vec3(0.0);
    mark = vec3(0.0);
    float edge = fvP.x;
    // Aura: sum and maximum of the fields, the power of the strongest and the mean by field
    float fSum = 0.0, fMax = 0.0, pWeighted = 0.0, pMax = 0.0;
    // Lines: the nearest building by its reach
    float nearR = 1e9, nearPower = 0.0, nearReach = 1.0;
    vec2 nearGrad = vec2(0.0);
    // Bands: the signed distance of the union of all to their edge in pixels of the map (positive inside), the colour and
    // opacity of the one reaching farthest
    float bandSd = -1e9, bandFill = 0.0, bandOnWater = 0.0;
    vec3 bandColour = vec3(0.0);
    for(int i = 0; i < FV_MAX; i++)
    {
        if(i >= fvCount)
            break;
        vec4 a = fvA[i];
        vec4 b = fvB[i];
        vec2 d = w - a.xy;
        int kind = int(b.w + 0.5);
        if(kind == 0 || kind == 3)
        {
            float rr = dot(d, d) / (a.z * a.z);
            if(rr < 1.0)
            {
                float f = (1.0 - rr) * (1.0 - rr);
                if(kind == 0)
                    add = max(add, b.rgb * a.w * f);
                else
                    mark = max(mark, b.rgb * a.w * f);
            }
            continue;
        }
        if(abs(d.x) > 80.0 * a.z || abs(d.y) > 40.0 * a.z)
            continue;
        if(kind == 4 || kind == 5)
        {
            float px;
            float sd = (a.z - fvNodes(d, px)) * px;
            if(sd > bandSd)
            {
                bandSd = sd;
                bandFill = a.w;
                bandColour = b.rgb;
                bandOnWater = kind == 5 ? 1.0 : 0.0;
            }
            continue;
        }
        vec2 g;
        float r = fvReach(d, g) / a.z;
        if(kind == 2)
        {
            float f = exp(-FV_LN_RIM * r * r * r * r);
            fSum += f;
            fMax = max(fMax, f);
            pWeighted += f * a.w;
            if(r < 1.15)
                pMax = max(pMax, a.w);
        } else if(r < nearR)
        {
            nearR = r;
            nearPower = a.w;
            nearReach = a.z;
            nearGrad = g;
        }
    }
    float screenPx = abs(planScale.x);
    if(bandSd > -2.0 * screenPx)
    {
        float inside = smoothstep(-screenPx, screenPx, bandSd);
        float rimA = inside * (1.0 - smoothstep(FV_BAND_EDGE_PX * screenPx, (FV_BAND_EDGE_PX + 1.0) * screenPx, bandSd));
        ink = fvOver(ink, bandColour, bandFill * inside * mix(1.0, water, bandOnWater));
        ink = fvOver(ink, bandColour, FV_BAND_EDGE_ALPHA * rimA);
    }
    // (the derivatives are taken for every pixel, outside of the branches)
    float merge = fvP.w;
    float field = mix(fMax, fSum, merge);
    float slope = length(vec2(dFdx(field), dFdy(field)));
    if(fSum > 0.01)
    {
        // Distance to the rim in pixels of the map, positive inside; the rim breathes a little like embers
        float sd = (field - FV_RIM) / max(slope, 1e-6) * abs(planScale.x);
        sd = clamp(sd, -4.0 * edge, 4.0 * edge);
        float power = mix(pMax, pWeighted / max(fSum, 1e-4), merge);
        if(pMax <= 0.0)
            power = pWeighted / max(fSum, 1e-4);
        float lively = 0.5 + power;
        float n = fvNoise(w / 90.0 + vec2(fvTime * 0.12 * lively, -fvTime * 0.07 * lively));
        float n2 = fvNoise(w / 37.0 + vec2(-fvTime * 0.31 * lively, fvTime * 0.19));
        float flicker = fvP.z * (0.6 + 0.6 * power);
        sd += edge * 0.35 * flicker * (2.0 * n - 1.0);
        vec3 glow = fvGlow(power);
        float inside = smoothstep(0.0, edge * 0.2, sd);
        float fillA = fvP.y * smoothstep(0.0, edge * 0.6, sd);
        float rimA = inside * (1.0 - smoothstep(edge * 0.2, edge, sd)) * 0.9 * (1.0 - flicker * 0.3 * n2);
        float saumA = 0.7 * smoothstep(-edge * 0.9, -edge * 0.05, sd) * (1.0 - smoothstep(0.0, edge * 0.3, sd));
        vec3 rimColour = mix(glow, vec3(1.0, 0.95, 0.8), 0.2 + 0.2 * power) * (1.0 + 0.3 * power);
        ink = fvOver(ink, glow, fillA);
        ink = fvOver(ink, vec3(0.07, 0.03, 0.02), saumA);
        ink = fvOver(ink, rimColour, rimA);
    }
    if(nearR < 1.3)
    {
        // Lines like contour lines: one per step of the strength, the outermost at the reach of the land
        float count = 1.0 + floor(clamp(nearPower, 0.0, 1.0) * 5.0 + 0.01);
        float t = nearR * count;
        float line = clamp(floor(t + 0.5), 1.0, count);
        float qPx = abs(t - line) / max(count * length(nearGrad) / nearReach, 1e-6);
        float coreA = 1.0 - smoothstep(edge * 0.12, edge * 0.3, qPx);
        float saumA = 0.7 * (1.0 - smoothstep(edge * 0.3, edge * 0.8, qPx));
        vec3 core = mix(fvGlow(nearPower), vec3(1.0, 0.95, 0.8), 0.35);
        ink = fvOver(ink, vec3(0.07, 0.03, 0.02), saumA);
        ink = fvOver(ink, core, coreA);
    }
}

#endif
