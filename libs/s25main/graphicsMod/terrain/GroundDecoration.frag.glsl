// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform vec2 uPeriod;
uniform vec2 uGrassCells;
uniform vec2 uStoneCells;
uniform vec2 uCrackCells;
uniform float uShadeScale;
uniform vec2 uDensityScale;
// Share of the decoration shown (far zoom simplification): 1 all
uniform float uFade;
uniform vec3 uWind;
uniform vec3 uLush;
uniform vec3 uDry;
uniform vec3 uStone;
uniform vec3 uCrack;
uniform vec3 uDust;
uniform vec3 uBare;
// Bare patches from world noise (deco_bare): amplitude of the noise of the border (0: the sine patterns as before),
// bases of the coarse and the fine layer of the border (xy, zw) and of the tone (worldNoise::getBase)
uniform float uBareNoise;
uniform vec4 uBareBase;
uniform vec2 uBareToneBase;
// Factor on the opacity of the bare patches (deco_bare_patch_percent, 1: all of it)
uniform float uBareOpacity;
#ifdef CALM
// Wasteland, weaker: factors of the density (x) and of the opacity (y) of the stones, cracks,
// dust and bare patches
uniform vec2 uCalm;
#define CALM_DENSITY uCalm.x
#define CALM_ALPHA uCalm.y
// (flat details are left out where the game shows something on the ground, stricter than the roots of the tufts, since
// they lie right under the frayed edge of a road)
#define CALM_FREE smoothstep(0.55, 0.85, vShadeFree.y)
#else
#define CALM_DENSITY 1.0
#define CALM_ALPHA 1.0
#define CALM_FREE 1.0
#endif
uniform sampler2D uGrassRandom;
uniform sampler2D uStoneRandom;
// Stones rolled down from the rock (mountainLook): sizes where they start to be such stones and where they are full
// (the scree of the flat mountain is 1.5 at most), how much lighter they are, how much their outline breaks and
// their facets
const vec2 ROCK_STONE_SIZE = vec2(1.6, 2.2);
const float ROCK_STONE_LIGHT = 1.2;
const float ROCK_STONE_EDGES = 0.16;
const float ROCK_STONE_FACETS = 5.0;
uniform sampler2D uCrackRandom;
varying vec2 vWorld;
varying vec3 vShadeFree;
varying vec4 vDensity;
varying vec4 vLook;

#include "core/glsl/sun.glsl"
const float REACH_PX = 3.9;
const float HEIGHT_PX = 4.4;
const float MAX_HEIGHT_PX = 9.0;
const float LOD_FP = 1.2;
// Area of a cell of tufts relative to the first version (9 x 8.4 px): the same density per area
const float GRASS_AREA = 1.164;
const float BLADE_PX = 0.8;

vec3 gColor;
float gKeep;

void over(vec3 color, float alpha)
{
    gColor = mix(gColor, color, alpha);
    gKeep *= 1.0 - alpha;
}

vec4 decoHash(vec2 c, vec2 cells, float salt)
{
    c -= cells * floor(c / cells);
    vec4 p4 = fract(vec4(c.xyxy + salt) * vec4(0.1031, 0.1030, 0.0973, 0.1099));
    p4 += dot(p4, p4.wzxy + 33.33);
    return fract((p4.xxyz + p4.yzzw) * p4.zywx);
}

// Random values of a cell from the texture of its lattice (two texels per cell, one texel column per cell and value,
// nearest, wrapped to the map): cheaper than a hash in the shader
vec4 cellRandom(sampler2D table, vec2 c, vec2 cells, float second)
{
    c -= cells * floor(c / cells);
    return texture2D(table, vec2((2.0 * c.x + second + 0.5) / (2.0 * cells.x), (c.y + 0.5) / cells.y));
}

// Distance of p to the segment a-b and the position along it (0 at a)
vec2 segment(vec2 p, vec2 a, vec2 b)
{
    vec2 pa = p - a;
    vec2 ba = b - a;
    float t = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-4), 0.0, 1.0);
    return vec2(length(pa - ba * t), t);
}

// Coverage of a line of the given width at distance d, fp world pixels per screen pixel: thin lines keep their
// brightness integral instead of getting wider
float lineCoverage(float d, float width, float fp)
{
    float w = max(width, fp);
    return clamp((0.5 * w - d) / fp + 0.5, 0.0, 1.0) * (width / w);
}

float discCoverage(float d, float radius, float fp)
{
    float r = max(radius, 0.5 * fp);
    float k = radius / r;
    return clamp((r - d) / fp + 0.5, 0.0, 1.0) * k * k;
}


void main()
{
    vec2 p = vWorld;
    float fx = dFdx(p.x);
    float fy = dFdy(p.y);
    float fp = max(abs(fx), 1e-3);
    if(abs(fy) < 1e-4)
        fy = fp;
    // Profile per world pixel (the densities and the free share, extrapolated to the roots of the tufts)
    vec4 densX = dFdx(vDensity) / fx;
    vec4 densY = dFdy(vDensity) / fy;
    float freeX = dFdx(vShadeFree.y) / fx;
    float freeY = dFdy(vShadeFree.y) / fy;
    float lookX = dFdx(vLook.x) / fx;
    float lookY = dFdy(vLook.x) / fy;
    if(max(max(vDensity.x, vDensity.y), max(vDensity.z, vDensity.w)) < 0.002 && vShadeFree.z < 0.01)
        discard;
    float shade = vShadeFree.x * uShadeScale;
    // Fewer and softer details where a world pixel is smaller than a screen pixel (zoomed out): calm, no shimmer
    float detail = smoothstep(2.3, 1.1, fp);
    gColor = vec3(0.0);
    gKeep = 1.0;

    // Bare ground (large scale variation): earth, in the wasteland dust, the edge broken up a little
    if(vShadeFree.z > 0.02)
    {
        if(uBareNoise > 0.0)
        {
            // (deco_bare: gradient noise on rotated lattices fixed to the world instead of the sine patterns, which
            // repeat as a lattice of diamonds; the border meanders further and breaks the straight contours of the
            // bare share interpolated per node)
            vec2 q = p / uPeriod;
            float fine = 1.8 * worldNoise(q * uBareToneBase, uBareToneBase, vec2(2.0, 3.0)).x * mix(0.4, 1.0, detail);
            // (three octaves, the finest the tone: a ragged border as the sine patterns had, without their lattice)
            float wobble = 1.3 * (0.5 * worldNoise(q * uBareBase.xy, uBareBase.xy, vec2(1.0, 2.0)).x
                                  + 0.33 * worldNoise(q * uBareBase.zw, uBareBase.zw, vec2(3.0, 1.0)).x)
                           + 0.17 * fine;
            float bare = smoothstep(0.3, 0.7, vShadeFree.z + uBareNoise * wobble + 0.12 * fine)
                         * smoothstep(0.15, 0.5, vShadeFree.y);
            over(uBare * shade * (0.9 + 0.2 * fine), bare * 0.42 * uBareOpacity * CALM_ALPHA * CALM_FREE);
        } else
        {
        float wobble = sin(p.x * 0.23 + 1.7 * sin(p.y * 0.31)) * sin(p.y * 0.19 - 1.3 * sin(p.x * 0.17));
        float fine = sin(p.x * 0.9 + 2.1 * sin(p.y * 1.3)) * sin(p.y * 1.1 - 1.7 * sin(p.x * 0.7));
        float bare = smoothstep(0.3, 0.7, vShadeFree.z + 0.3 * wobble + 0.12 * fine) * smoothstep(0.15, 0.5, vShadeFree.y);
        over(uBare * shade * (0.9 + 0.2 * fine), bare * 0.42 * uBareOpacity * CALM_ALPHA * CALM_FREE);
        }
    }

    // Dust: fine light specks on dry ground (cells a third of the tufts)
    if(vDensity.w > 0.01 && fp <= LOD_FP)
    {
        vec2 cells = uGrassCells * 3.0;
        vec2 size = uPeriod / cells;
        vec2 c = floor(p / size);
        vec4 h = decoHash(c, cells, 71.0);
        if(h.z < vDensity.w * 0.55 * CALM_DENSITY)
        {
            vec2 q = (c + 0.25 + 0.5 * h.xy) * size;
            float a = discCoverage(length((p - q) * vec2(1.0, 1.4)), 0.35 + 0.35 * h.w, fp);
            over(uDust * shade * (0.9 + 0.2 * h.x), a * 0.45 * mix(0.5, 1.0, detail) * CALM_ALPHA * CALM_FREE);
        }
    }

    // Cracks in dry ground: a short jagged line with a branch per cell, flat on the ground
    if(vDensity.z > 0.01 && fp <= LOD_FP * 1.3)
    {
        vec2 size = uPeriod / uCrackCells;
        vec2 c0 = floor(p / size - 0.5);
        for(int j = 0; j < 2; j++)
        {
            for(int i = 0; i < 2; i++)
            {
                vec2 c = c0 + vec2(float(i), float(j));
                vec4 h = cellRandom(uCrackRandom, c, uCrackCells, 0.0);
                vec2 m = (c + 0.3 + 0.4 * h.xy) * size;
                vec4 dens = vDensity + densX * (m.x - p.x) + densY * (m.y - p.y);
                if(h.w >= dens.z * uDensityScale.y * CALM_DENSITY || length(p - m) > 0.52 * size.x + 1.0)
                    continue;
                vec4 g = cellRandom(uCrackRandom, c, uCrackCells, 1.0);
                float ang = 6.2831853 * h.z;
                vec2 dir = vec2(cos(ang), sin(ang) * 0.577) * size.x * (0.22 + 0.12 * g.x);
                vec2 nrm = vec2(-dir.y, dir.x) * (g.y - 0.5) * 0.8;
                vec2 a = m - dir;
                vec2 b = m + nrm;
                vec2 e = m + dir;
                vec2 f = b + vec2(dir.x * cos(1.9) - dir.y * sin(1.9), dir.x * sin(1.9) + dir.y * cos(1.9)) * g.z * 0.7;
                vec2 s1 = segment(p, a, b);
                vec2 s2 = segment(p, b, e);
                vec2 s3 = segment(p, b, f);
                float w1 = 0.5 + 0.4 * (1.0 - abs(s1.y * 2.0 - 2.0));
                float cov = max(max(lineCoverage(s1.x, w1 * (0.4 + 0.6 * s1.y), fp),
                                    lineCoverage(s2.x, w1 * (1.0 - 0.6 * s2.y), fp)),
                                lineCoverage(s3.x, 0.4 * (1.0 - s3.y), fp));
                over(uCrack * shade, cov * 0.7 * mix(0.6, 1.0, detail) * CALM_ALPHA * CALM_FREE);
            }
        }
    }

    // Pebbles and stones: shaded ellipses with a small shadow away from the light
    if(vDensity.y > 0.002)
    {
        vec2 size = uPeriod / uStoneCells;
        vec2 c0 = floor(p / size - 0.5);
        for(int j = 0; j < 2; j++)
        {
            for(int i = 0; i < 2; i++)
            {
                vec2 c = c0 + vec2(float(i), float(j));
                vec4 h = cellRandom(uStoneRandom, c, uStoneCells, 0.0);
                vec2 q = (c + 0.25 + 0.5 * h.xy) * size;
                vec4 dens = vDensity + densX * (q.x - p.x) + densY * (q.y - p.y);
                float free = vShadeFree.y + freeX * (q.x - p.x) + freeY * (q.y - p.y);
                vec2 d = p - q;
#ifdef CALM
                // (stones lie flat under the frayed edge of a road: further away from it than the tufts)
                free = smoothstep(0.25, 0.55, free);
#endif
                if(h.w >= dens.y * uDensityScale.y * smoothstep(0.15, 0.5, free) * CALM_DENSITY || abs(d.x) > 5.0
                   || abs(d.y) > 3.5)
                    continue;
                vec4 g = cellRandom(uStoneRandom, c, uStoneCells, 1.0);
                // (stones rolled down from the rock: mostly small, a few large ones, angular and faceted)
                float rock = smoothstep(ROCK_STONE_SIZE.x, ROCK_STONE_SIZE.y, vLook.w);
                float rx = mix(0.6 + 1.5 * h.z * h.z, 0.45 + 1.75 * h.z * h.z * h.z, rock) * (0.7 + 0.5 * vLook.w);
                float ry = rx * (0.55 + 0.15 * g.x);
                d.x += d.y * (g.y - 0.5) * 0.9;
                // (the shadow of the top of the stone, about 0.8 rx high)
                vec2 ds = (d - SUN_SHADOW * (0.8 * rx)) / vec2(1.15 * rx, 1.1 * ry);
                over(vec3(0.0), 0.32 * (1.0 - smoothstep(0.55, 1.0, length(ds))) * CALM_ALPHA);
                vec2 e = d / vec2(rx, ry);
                float r = length(e);
                if(rock > 0.0 && r > 1e-3)
                {
                    float a = atan(e.y, e.x);
                    r *= 1.0
                         + rock * ROCK_STONE_EDGES
                             * (0.6 * cos(3.0 * a + 6.283 * g.x) + 0.4 * cos(5.0 * a + 6.283 * g.y));
                    float step = 6.283 / ROCK_STONE_FACETS;
                    float af = (floor((a - 6.283 * g.z) / step) + 0.5) * step + 6.283 * g.z;
                    e = mix(e, length(e) * vec2(cos(af), sin(af)), 0.7 * rock);
                }
                float cov = clamp((1.0 - r) * ry / fp + 0.5, 0.0, 1.0);
                if(cov <= 0.0)
                    continue;
                vec3 n = normalize(vec3(e * 0.9, sqrt(max(1.0 - r * r, 0.0)) + 0.25));
                float light = max(dot(n, normalize(SUN_LIGHT)), 0.0);
                vec3 tone = uStone * (0.8 + 0.4 * g.z) * vec3(1.0 + 0.1 * (g.w - 0.5), 1.0, 1.0 - 0.1 * (g.w - 0.5));
                // (stones rolled down from the rock, larger than the pebbles and the scree: lighter, as the rock, and
                // more varied in their tone)
                tone *= mix(1.0, ROCK_STONE_LIGHT * (0.85 + 0.3 * h.y), rock);
                over(tone * (0.55 + 0.6 * light) * shade, cov * CALM_ALPHA);
            }
        }
    }

    // Tufts of grass: a fan of 3 to 6 blades from the root, darker at the base and lighter at the tip, some with small
    // flowers on their tips, a soft contact shadow on the ground. The blades are described by their slope (sideways
    // per pixel up), so the fragment finds the two blades next to it from its own slope seen from the root: only those
    // can cover it. Rows from the back to the front. Heights stay below GRASS_CELL_PX.y - 1, so two rows of cells
    // hold every root whose tuft can reach the fragment.
    if(vDensity.x > 0.002)
    {
        vec2 size = uPeriod / uGrassCells;
        vec2 g0 = floor(vec2((p.x - REACH_PX) / size.x, (p.y - 1.0) / size.y));
        float grassAlpha = 0.92 * mix(0.55, 1.0, detail);
        for(int j = 0; j < 2; j++)
        {
            for(int i = 0; i < 2; i++)
            {
                vec2 c = g0 + vec2(float(i), float(j));
                vec4 h = cellRandom(uGrassRandom, c, uGrassCells, 0.0);
                vec2 root = (c + 0.05 + 0.9 * h.xy) * size;
                vec4 dens = vDensity + densX * (root.x - p.x) + densY * (root.y - p.y);
                float free = vShadeFree.y + freeX * (root.x - p.x) + freeY * (root.y - p.y);
                if(h.z >= dens.x * uDensityScale.x * GRASS_AREA * smoothstep(0.15, 0.5, free))
                    continue;
                // (the look extrapolated to the root as well: tussocks of long grass, short lawn; now and then a single
                // tuft clearly longer than its neighbours)
                float look = vLook.x + lookX * (root.x - p.x) + lookY * (root.y - p.y);
                float height = min(HEIGHT_PX * look * (0.7 + 0.5 * h.w + (h.w > 0.9 ? 0.45 : 0.0)), MAX_HEIGHT_PX);
                vec2 d = p - root;
                if(d.y > 1.0 || d.y < -height - 1.0 || abs(d.x) > REACH_PX)
                    continue;
                vec4 g = cellRandom(uGrassRandom, c, uGrassCells, 1.0);
                // Contact shadow, away from the light: around the shadow of the middle of the tuft
                // (only near the ground: most fragments of a tuft are above its shadow)
                vec2 shadowAt = SUN_SHADOW * (0.5 * height);
                vec2 shadowSize = vec2(0.45 * height + 0.8, 0.2 * height + 0.5);
                if(d.y > shadowAt.y - shadowSize.y)
                {
                    vec2 ds = (d - shadowAt) / shadowSize;
                    over(vec3(0.0), 0.24 * detail * (1.0 - smoothstep(0.3, 1.0, length(ds))));
                }
                if(fp > LOD_FP)
                {
                    // Zoomed out, a blade is thinner than a pixel: the tuft as a soft speck, darker at the base, and
                    // its flower as a dot (calm, no shimmer while scrolling)
                    vec2 e = (d + vec2(0.0, 0.45 * height)) / vec2(1.4 + 0.15 * height, 0.55 * height + 0.3);
                    float t = clamp(-d.y / height, 0.0, 1.0);
                    vec3 color = mix(uLush, uDry, vLook.y) * (0.7 + 0.6 * t);
                    over(color * shade, clamp(1.0 - length(e), 0.0, 1.0) * 0.8 * grassAlpha);
                    if(g.w < vLook.z)
                    {
                        float kind = fract(g.z * 3.7);
                        vec3 bloom = kind < 0.3 ? vec3(0.88, 0.86, 0.8)
                                                : (kind < 0.55 ? vec3(0.86, 0.74, 0.22) : vec3(0.82, 0.5, 0.58));
                        over(bloom * shade, discCoverage(length(d + vec2(0.0, 0.8 * height)), 0.8, fp) * 0.9);
                    }
                    continue;
                }
                // (tall tussocks have more blades; the tips of long blades sway a little further in the wind, the slope
                // is scaled so they do not move much more than short ones: calm images)
                float tall = smoothstep(5.0, 8.0, height);
                float blades = 3.0 + floor(g.x * 3.99) + floor(3.0 * tall);
                float fan = (0.3 + 0.3 * g.y) * (1.0 - 0.3 * tall);
                float step = 2.0 * fan / (blades - 1.0);
                float tilt = (g.z - 0.5) * 0.2 + uWind.z * (1.0 + 0.1 * tall) * HEIGHT_PX / max(height, HEIGHT_PX)
                             * sin(uWind.x + dot(root, vec2(0.045, 0.027)))
                             * (0.6 + 0.4 * sin(uWind.y + root.x * 0.011 + root.y * 0.004));
                // (the blade whose slope is nearest to that of the fragment; a flower sits on the tip of blade 0 or 1)
                float near = clamp(floor((d.x / max(-d.y, 0.3) - tilt + fan) / step + 0.5), 0.0, blades - 1.0);
                bool flowers = g.w < vLook.z;
                float best = 0.0;
                vec4 bestB = vec4(0.0);
                float bestT = 0.0;
                float bestSlope = 0.0;
                for(int m = 0; m < 2; m++)
                {
                    float k = m == 0 ? near : (near < 0.5 ? 1.0 : 0.0);
                    if(m == 1 && !(flowers && near < 1.5))
                        break;
                    vec4 b = fract(g * (1.0 + k * 1.618034) + h.wzyx * (0.37 + k * 0.7549));
                    float len = min(height * (0.6 + 0.4 * b.w) * (k == 1.0 && g.z > 0.75 ? 1.15 : 1.0), MAX_HEIGHT_PX);
                    float slope = clamp(-fan + k * step + tilt + (b.z - 0.5) * 0.4 * step, -3.8 / len, 3.8 / len);
                    vec2 base = root + vec2((b.x - 0.5) * 1.2, (b.y - 0.5) * 0.5);
                    // Height above the base along the blade (0..1) and the distance across it
                    float up = base.y - p.y;
                    if(m == 0)
                    {
                        float t = up / len;
                        float across = abs(p.x - base.x - slope * up) * inversesqrt(1.0 + slope * slope);
                        float width = BLADE_PX * (1.0 - 0.75 * clamp(t, 0.0, 1.0));
                        best = lineCoverage(across, width, fp)
                               * clamp(up / fp + 0.5, 0.0, 1.0) * clamp((len - up) / fp + 0.5, 0.0, 1.0);
                        bestB = b;
                        bestT = clamp(t, 0.0, 1.0);
                        bestSlope = slope;
                    }
                    if(flowers && k < 1.5)
                    {
                        vec2 tip = base + vec2(slope * len, -len);
                        float fc = discCoverage(length((p - tip) * vec2(1.0, 1.25)), 0.6 + 0.4 * b.y, fp);
                        if(fc > 0.002)
                        {
                            float kind = fract(g.z * 3.7 + k * 0.31);
                            vec3 bloom = kind < 0.3 ? vec3(0.88, 0.86, 0.8)
                                                    : (kind < 0.55 ? vec3(0.86, 0.74, 0.22)
                                                                   : (kind < 0.8 ? vec3(0.82, 0.5, 0.58)
                                                                                 : (kind < 0.9 ? vec3(0.58, 0.46, 0.74)
                                                                                               : vec3(0.78, 0.3, 0.18))));
                            over(bloom * shade * (0.85 + 0.3 * b.z), fc * 0.95);
                        }
                    }
                }
                if(best > 0.002)
                {
                    float dry = clamp(vLook.y + (bestB.y - 0.5) * 0.2 + bestT * (0.08 + 0.25 * tall) * (1.0 - vLook.y), 0.0, 1.0);
                    float lit = 1.0 - 0.35 * bestSlope + 0.15 * (bestB.x - 0.5);
                    vec3 color = mix(uLush, uDry, dry) * (0.58 + bestT) * lit
                                 + vec3(0.1, 0.1, 0.02) * bestT * bestT;
                    over(color * shade, best * grassAlpha);
                }
            }
        }
    }
    if(gKeep > 0.999)
        discard;
    if(uFade < 1.0)
        gl_FragColor = vec4(gColor * uFade, 1.0 - uFade * (1.0 - gKeep));
    else
        gl_FragColor = vec4(gColor, gKeep);
}
