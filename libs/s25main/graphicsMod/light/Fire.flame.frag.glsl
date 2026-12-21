// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform vec4 uHeap;  // centre x, centre h, half width, half height of the heap (an ellipse on the ground)
uniform vec4 uFlame; // height of the flames, opacity, share of the cells with a spark, strength of the embers
uniform vec4 uMove;  // rise of the flame noise, drift of the hot spots, rise of the sparks, pulse of the embers
uniform vec4 uSeed;  // shift of the noise lattice (x, y), twinkle of the sparks, unused
uniform vec4 uClip;  // flames, sparks and embers only within: half width around the heap centre, bottom, top
uniform vec4 uGlow;  // light on the ground: centre x, centre h, radius along x (half of it along h), strength
varying vec2 vLocal;

#include "core/glsl/noise.glsl"

// Three octaves around 0.5; an octave fades out where its cells are smaller than about 1.5 pixels (cells per pixel
// in fp), so the fire stays calm zoomed out
float fbm(vec2 p, float fp)
{
    float s = 0.0;
    float a = 0.55;
    for(int i = 0; i < 3; i++)
    {
        float w = clamp((0.67 - fp) / 0.34, 0.0, 1.0);
        s += a * w * (valueNoise(p) - 0.5);
        p = p * 2.0 + vec2(5.0, 3.0);
        fp *= 2.0;
        a *= 0.5;
    }
    return 0.5 + s;
}

// Colour of the flame by temperature (a black body seen through smoke): deep red where it is thin and cool, orange,
// yellow, a pale yellow core only where it is hottest
vec3 ramp(float t)
{
    vec3 c = mix(vec3(0.42, 0.05, 0.01), vec3(0.95, 0.30, 0.04), smoothstep(0.05, 0.40, t));
    c = mix(c, vec3(1.0, 0.58, 0.12), smoothstep(0.35, 0.65, t));
    c = mix(c, vec3(1.0, 0.80, 0.34), smoothstep(0.62, 0.86, t));
    return mix(c, vec3(1.0, 0.95, 0.78), smoothstep(0.86, 1.0, t));
}

void main()
{
    vec2 p = vLocal;
    float fp = max(0.5 * (fwidth(p.x) + fwidth(p.y)), 0.001);
    vec2 e = vec2((p.x - uHeap.x) / uHeap.z, (p.y - uHeap.y) / uHeap.w);
    float w = sqrt(max(1.0 - e.x * e.x, 0.0));
    vec3 col = vec3(0.0);
    float cover = 0.0;
    bool inFire = abs(p.x - uHeap.x) < uClip.x && p.y > uClip.y && p.y < uClip.z;

    // Embers: glowing spots in the rubble, each flickering on its own
    float r = length(e);
    if(inFire && uFlame.w > 0.0 && r < 1.0)
    {
        float g = fbm(vec2(p.x * 0.17, p.y * 0.3) + uSeed.yx, fp * 0.3);
        float fl = 0.62 + 0.22 * sin(uMove.w * 2.0 + g * 31.0) + 0.16 * sin(uMove.w * 5.0 + g * 57.0);
        float ember = smoothstep(0.48, 0.66, g) * (1.0 - smoothstep(0.45, 1.0, r)) * uFlame.w * fl;
        col += vec3(1.0, 0.30, 0.05) * ember + vec3(0.40, 0.26, 0.06) * ember * ember;
        cover += 0.35 * ember;
    }

    // Flames: rise from a few hot spots in the heap (a back and a front layer, the spots drift slowly), torn by
    // turbulence that rises fast: the noise eats the fire from the top into single licks with soft, thin edges.
    float H = uFlame.x;
    float above = p.y - uHeap.y;
    if(inFire && H > 0.5 && above < 1.2 * H + uHeap.w)
    {
        float yh = clamp(above / H, 0.0, 1.3);
        // sideways licking, stronger further up
        float wn = fbm(vec2(p.x * 0.05, p.y * 0.035 - uMove.x * 0.5) + uSeed.yx, fp * 0.05) - 0.5;
        float qx = p.x + wn * (3.0 + 30.0 * yh);
        // rising turbulence, stretched along the rise (licks), two speeds so the shapes change quickly
        float t1 = fbm(vec2(qx * 0.09, p.y * 0.05 - uMove.x) + uSeed.xy, fp * 0.09);
        float t2 = fbm(vec2(qx * 0.21, p.y * 0.11 - uMove.x * 2.0) + uSeed.yx * 1.7, fp * 0.21);
        float turb = mix(t1, t2, 0.3 + 0.35 * yh);
        float I = 0.0;
        float Tk = 0.0;
        for(int k = 0; k < 2; k++)
        {
            float front = float(k);
            float base = uHeap.y + (0.35 - 0.75 * front) * uHeap.w * w;
            float hot = valueNoise(vec2(qx * (0.055 + 0.02 * front) + uSeed.x + 17.0 * front, uMove.y * 0.3 + 5.0 * front));
            float src = sqrt(w) * smoothstep(0.25, 0.7, hot);
            float hb = p.y - base;
            float y = hb / (H * (0.45 + 0.55 * src) * (0.85 + 0.15 * front));
            float ik = 1.25 * sqrt(src) - y + (turb - 0.5) * (0.6 + 2.6 * clamp(y, 0.0, 1.2));
            ik *= smoothstep(-5.0, 2.0, hb + (t2 - 0.5) * 10.0);
            float tk = ik * (1.0 - 0.75 * clamp(y, 0.0, 1.0)) * (0.5 + 0.5 * src) * (0.85 + 0.3 * (t2 - 0.5));
            I = max(I, ik);
            Tk = max(Tk, tk);
        }
        I = clamp(I, 0.0, 1.0);
        float a = smoothstep(0.04, 0.7, I) * smoothstep(0.0, 0.25, Tk) * uFlame.y;
        // hot near the embers, cooling fast upwards
        vec3 fc = ramp(clamp(Tk * 0.92, 0.0, 1.0));
        col = col * (1.0 - a) + fc * a;
        // the flame hides less than it emits: the hot core lightens what is behind it, the thin top is see-through
        cover = cover * (1.0 - a) + a * (0.2 + 0.55 * smoothstep(0.1, 0.6, I) - 0.25 * smoothstep(0.6, 1.0, Tk));
    }

    // Sparks: few and small, one in some cells of a lattice that rises with the hot air, fading out above the flames
    if(inFire && uFlame.z > 0.0)
    {
        vec2 cs = vec2(7.0, 12.0);
        vec2 g = vec2(p.x, p.y - uMove.z) / cs;
        vec2 cell = floor(g);
        vec2 f = fract(g);
        float h0 = hashUnit(mod(cell + uSeed.xy * 3.0 + 9.0, 64.0));
        if(h0 < uFlame.z)
        {
            vec2 c = vec2(0.2 + 0.6 * hashUnit(mod(cell + 3.7, 64.0)), 0.2 + 0.6 * hashUnit(mod(cell + 7.3, 64.0)));
            c.x += 0.12 * sin(p.y * 0.21 + h0 * 40.0);
            float d = length((f - c) * cs);
            float rad = max(0.45, 0.8 * fp);
            float above = p.y - uHeap.y;
            float life = (1.0 - smoothstep(H * 0.7, H * 1.7, above)) * smoothstep(H * 0.3, H * 0.7, above);
            life *= 1.0 - smoothstep(0.6, 0.8, abs(e.x));
            float s = (1.0 - smoothstep(rad * 0.3, rad, d)) * life * (0.55 + 0.45 * sin(uSeed.z + h0 * 61.0));
            col += vec3(1.0, 0.70, 0.32) * s * 0.8;
            cover += 0.2 * s;
        }
    }
    cover = clamp(cover, 0.0, 1.0);

    // Warm light on the ground, under the flames (only added)
    if(uGlow.w > 0.0)
    {
        vec2 d = vec2((p.x - uGlow.x) / uGlow.z, (p.y - uGlow.y) / (0.5 * uGlow.z));
        float g = 1.0 - smoothstep(0.0, 1.0, length(d));
        col += vec3(1.0, 0.55, 0.22) * (g * g * uGlow.w) * (1.0 - cover);
    }
    gl_FragColor = vec4(col, cover);
}
