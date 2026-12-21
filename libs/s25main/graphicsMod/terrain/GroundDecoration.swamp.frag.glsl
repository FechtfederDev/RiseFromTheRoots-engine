// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform float uShadeScale;
varying vec2 vLocal;
varying vec4 vClump;
varying vec4 vRand;
varying float vSway;

// Colors at neutral shading: reeds (base, tip, plume), bulrushes (head), rushes (base, tip, flowers), sedges
const vec3 REED_BASE = vec3(0.27, 0.34, 0.14);
const vec3 REED_TIP = vec3(0.57, 0.54, 0.31);
const vec3 PLUME = vec3(0.41, 0.34, 0.24);
const vec3 BULRUSH = vec3(0.29, 0.19, 0.11);
const vec3 RUSH_BASE = vec3(0.16, 0.25, 0.10);
const vec3 RUSH_TIP = vec3(0.33, 0.41, 0.17);
const vec3 RUSH_FLOWER = vec3(0.42, 0.32, 0.19);
const vec3 SEDGE_BASE = vec3(0.26, 0.38, 0.11);
const vec3 SEDGE_TIP = vec3(0.55, 0.62, 0.24);
const float LOD_FP = 1.2;

#include "core/glsl/sun.glsl"

vec3 gColor;
float gKeep;

void over(vec3 color, float alpha)
{
    gColor = mix(gColor, color, alpha);
    gKeep *= 1.0 - alpha;
}

vec2 segment(vec2 p, vec2 a, vec2 b)
{
    vec2 pa = p - a;
    vec2 ba = b - a;
    float t = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-4), 0.0, 1.0);
    return vec2(length(pa - ba * t), t);
}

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

// A stroke from a over b to c, width w0 at a and w1 at c, the color from base to tip
void paint(vec2 p, vec2 a, vec2 b, vec2 c, float w0, float w1, vec3 base, vec3 tip, float shade, float fp)
{
    vec2 s1 = segment(p, a, b);
    vec2 s2 = segment(p, b, c);
    vec2 s = s1.x < s2.x ? vec2(s1.x, 0.5 * s1.y) : vec2(s2.x, 0.5 + 0.5 * s2.y);
    float cov = lineCoverage(s.x, mix(w0, w1, s.y), fp);
    if(cov > 0.002)
        over(mix(base, tip, s.y) * shade, cov);
}

void main()
{
    vec2 p = vLocal;
    float fp = max(abs(dFdx(p.x)), 1e-3);
    float height = vClump.x;
    float kind = vClump.y;
    float fade = smoothstep(0.15, 0.5, vClump.z);
    if(fade <= 0.0)
        discard;
    float shade = vClump.w * uShadeScale;
    float sway = vSway;
    gColor = vec3(0.0);
    gKeep = 1.0;
    // A soft dark foot away from the light, along the cast shadows from the foot on: wet ground, shadow on the water
    vec2 along = normalize(SUN_SHADOW);
    vec2 q = p - vec2(0.0, 0.2) - along * (0.25 * height);
    vec2 ds = vec2(dot(q, along), along.x * q.y - along.y * q.x) / vec2(0.3 * height + 2.0, 0.08 * height + 1.0);
    over(vec3(0.0), 0.13 * (1.0 - smoothstep(0.25, 1.0, length(ds))));
    // (zoomed out, where strokes get thinner than a pixel: fewer of them, no leaves: calm, no shimmer)
    bool zoomedOut = fp > LOD_FP;
    if(kind < 0.5)
    {
        // Reeds: 3 to 5 stalks almost straight up from a narrow foot, leaning a little together, a leaf off to one
        // side and drooping, feathery plumes on most tips; now and then bulrushes with brown heads instead
        bool bulrush = vRand.w > 0.8;
        float stalks = 3.0 + floor(vRand.x * 2.99) - (zoomedOut ? 1.0 : 0.0);
        float lean = (vRand.y - 0.5) * 0.18;
        for(int k = 0; k < 5; k++)
        {
            float fk = float(k);
            if(fk >= stalks)
                break;
            vec4 b = fract(vRand * (1.0 + fk * 1.618034) + vRand.wzyx * (0.37 + fk * 0.7549));
            float len = height * (0.72 + 0.28 * b.y);
            float slope = lean + (fk / max(stalks - 1.0, 1.0) - 0.5) * 0.22 + (b.z - 0.5) * 0.08;
            vec2 a = vec2((b.x - 0.5) * 2.4, 0.0);
            vec2 tip = a + vec2((slope + sway) * len, -len);
            vec2 mid = a + vec2((0.5 * slope + 0.3 * sway) * len, -0.52 * len);
            float lit = (1.0 - 0.6 * slope) * (0.9 + 0.2 * b.w);
            paint(p, a, mid, tip, 0.95, 0.45, REED_BASE * lit, REED_TIP * lit, shade, fp);
            if(!zoomedOut && b.w > 0.5)
            {
                float side = b.z > 0.5 ? 1.0 : -1.0;
                float h0 = 0.25 + 0.3 * b.x;
                vec2 l0 = a + vec2(slope * len * h0, -len * h0);
                float ll = 0.35 * height * (0.7 + 0.4 * b.y);
                vec2 l1 = l0 + vec2((side * 0.55 + 0.5 * sway) * ll, -0.55 * ll);
                vec2 l2 = l0 + vec2((side + sway) * ll, -0.35 * ll);
                paint(p, l0, l1, l2, 0.9, 0.25, REED_BASE * lit, REED_TIP * lit * 0.78, shade, fp);
            }
            if(bulrush)
            {
                if(k < 2)
                {
                    // (a short thick brown head below the tip)
                    float hc = lineCoverage(segment(p, mix(mid, tip, 0.25), mix(mid, tip, 0.68)).x, 1.8, fp);
                    if(hc > 0.002)
                        over(BULRUSH * lit * shade, hc);
                }
            } else if(b.w > 0.6)
            {
                // (a plume: soft, drooping to the side the stalk leans to and with the wind)
                vec2 e = p - tip - vec2(0.0, 1.2);
                e.x -= (0.35 * sign(slope + 0.01) + 4.0 * sway) * e.y;
                float r = length(e / vec2(1.0, 2.2));
                float pc = clamp((1.0 - r) * 1.6 / fp + 0.5, 0.0, 1.0) * 0.7;
                if(pc > 0.002)
                    over(PLUME * (1.05 - 0.12 * e.y) * shade, pc);
            }
        }
    } else if(kind < 1.5)
    {
        // Rushes: a tight fan of thin dark straight stalks, small brown flowers on the side of a few
        float stalks = zoomedOut ? 4.0 : 7.0;
        for(int k = 0; k < 7; k++)
        {
            float fk = float(k);
            if(fk >= stalks)
                break;
            vec4 b = fract(vRand * (1.0 + fk * 1.618034) + vRand.wzyx * (0.37 + fk * 0.7549));
            float len = height * (0.65 + 0.35 * b.y);
            float slope = (fk / (stalks - 1.0) - 0.5) * 0.75 + (b.z - 0.5) * 0.1;
            vec2 a = vec2((b.x - 0.5) * 1.4, 0.0);
            vec2 tip = a + vec2((slope + 0.6 * sway) * len, -len);
            vec2 mid = a + vec2((0.47 * slope + 0.2 * sway) * len, -0.5 * len);
            float lit = (1.0 - 0.5 * slope) * (0.9 + 0.2 * b.w);
            paint(p, a, mid, tip, 0.65, 0.3, RUSH_BASE * lit, RUSH_TIP * lit, shade, fp);
            if(b.w > 0.72)
            {
                float fc = discCoverage(length(p - mix(mid, tip, 0.5) - vec2(0.5 * sign(slope + 0.01), 0.0)), 0.65, fp);
                if(fc > 0.002)
                    over(RUSH_FLOWER * lit * shade, fc * 0.9);
            }
        }
    } else
    {
        // Sedges: low arching leaves, upright in the middle, bending out and down to the sides
        float leaves = zoomedOut ? 4.0 : 6.0;
        for(int k = 0; k < 6; k++)
        {
            float fk = float(k);
            if(fk >= leaves)
                break;
            vec4 b = fract(vRand * (1.0 + fk * 1.618034) + vRand.wzyx * (0.37 + fk * 0.7549));
            float side = mod(fk, 2.0) < 0.5 ? -1.0 : 1.0;
            float bend = side * (0.25 + 0.85 * b.x) * (k < 2 ? 0.3 : 1.0);
            vec2 a = vec2((b.z - 0.5) * 1.6, 0.0);
            vec2 mid = a + vec2((0.45 * bend + 0.5 * sway) * height, -height * (0.55 + 0.25 * b.y));
            vec2 tip = a + vec2((bend + sway) * height, -height * (1.0 - 0.68 * abs(bend)));
            float lit = (1.0 - 0.3 * bend) * (0.9 + 0.2 * b.w);
            paint(p, a, mid, tip, 0.95, 0.3, SEDGE_BASE * lit, SEDGE_TIP * lit, shade, fp);
        }
    }
    if(gKeep > 0.999)
        discard;
    gl_FragColor = vec4(gColor * fade, 1.0 - fade * (1.0 - gKeep));
}
