// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform vec4 uShape; // height, radius at the source, radius at the top, lean per pixel of height
uniform vec4 uMove;  // scroll of the noise, scroll of the warp, phase of the puffs, phase of the sway
uniform vec4 uLook;  // opacity, soot, height between two puffs, amplitude of the sway
uniform vec4 uSeed;  // shift of the noise lattice (x, y), left and right edge of the quad
uniform float uDark; // 0 smoke of the buildings, up to 1 dark soot (plume over a fire)
varying vec2 vLocal;

float gN;
float gFp;

// Grey of the smoke in the shade at the source and lit at the top: neutral, it takes no tint of its own
const vec3 SMOKE_GREY_ROOT = vec3(0.46, 0.46, 0.47);
const vec3 SMOKE_GREY_TOP = vec3(0.86, 0.86, 0.87);

#include "core/glsl/noise.glsl"
#include "core/glsl/sun.glsl"

// Four octaves around 0.5; an octave fades out where its cells are smaller than about 1.5 pixels (cells per pixel
// in fp), so the picture stays calm zoomed out
float fbm(vec2 p, float fp)
{
    float s = 0.0;
    float a = 0.55;
    for(int i = 0; i < 4; i++)
    {
        float w = clamp((0.67 - fp) / 0.34, 0.0, 1.0);
        s += a * w * (valueNoise(p) - 0.5);
        p = p * 2.0 + vec2(5.0, 3.0);
        fp *= 2.0;
        a *= 0.5;
    }
    return 0.5 + s;
}

float radiusAt(float u)
{
    return mix(uShape.y, uShape.z, pow(clamp(u, 0.0, 1.0), 0.7));
}

// Density of the plume at a place p (x, h) with the warp of the place at the sample
float dens(vec2 p, vec2 warp)
{
    float u = p.y / uShape.x;
    float ru = radiusAt(u);
    vec2 pw = p + warp * (1.9 * ru);
    float xc = uShape.w * p.y + uLook.w * smoothstep(0.0, 0.6, u) * sin(p.y * 0.12 + uMove.w);
    float core = 1.0 - abs(pw.x - xc) / ru;
    float body = smoothstep(0.0, 0.7, core);
    float n = fbm(vec2(pw.x, pw.y - uMove.x) * 0.16 + uSeed.xy, gFp * 0.16);
    gN = n;
    float pulse = 0.82 + 0.18 * cos(6.2831853 * (p.y / uLook.z - uMove.z));
    return body * clamp(0.25 + 1.5 * n, 0.0, 1.5) * pulse;
}

void main()
{
    vec2 p = vLocal;
    gFp = max(0.5 * (fwidth(p.x) + fwidth(p.y)), 0.001);
    float u = p.y / uShape.x;
    vec2 wq = vec2(p.x, p.y - uMove.y) * 0.1 + uSeed.xy;
    vec2 warp = vec2(fbm(wq, gFp * 0.1), fbm(wq + vec2(7.0, 3.0), gFp * 0.1)) - 0.5;
    float d0 = dens(p, warp);
    float n0 = gN;
    float reach = max(2.6, 1.6 * gFp);
    // towards the sun in the plane of the plume (x, h): it faces the viewer, the part of the light towards the front
    // does not show
    float d1 = dens(p + normalize(SUN_LIGHT.xz) * reach, warp);
    float lit = clamp(0.5 + (d0 - d1) * 1.1, 0.0, 1.0);

    float env = smoothstep(-2.0, 1.5, p.y) * (1.0 - smoothstep(0.35, 1.0, u));
    env *= smoothstep(uSeed.z, uSeed.z + 2.0, p.x) * (1.0 - smoothstep(uSeed.w - 2.0, uSeed.w, p.x));
    float a = smoothstep(0.12, 1.0, d0) * env * uLook.x;
    // over a fire (uDark): denser at the root, torn open further up
    a = min(a * (1.0 + 0.7 * uDark * (1.0 - smoothstep(0.0, 0.4, u))), 1.0);
    a *= 1.0 - uDark * smoothstep(0.3, 0.9, u) * (1.0 - smoothstep(0.32, 0.6, n0));

    float tone = smoothstep(0.0, 0.8, u + 0.25 * (n0 - 0.5));
    vec3 col = mix(SMOKE_GREY_ROOT, SMOKE_GREY_TOP, tone);
    col = mix(col, vec3(0.26, 0.27, 0.29), uLook.y * (1.0 - smoothstep(0.0, 0.35, u)));
    col *= 0.80 + 0.40 * lit;
    col = mix(col, col * vec3(0.36, 0.33, 0.31), uDark);
    // the flames light the root of a plume over a fire from below
    col += uDark * vec3(0.45, 0.17, 0.03) * (1.0 - smoothstep(0.0, 0.2, u)) * (1.0 - 0.5 * lit);
    gl_FragColor = vec4(col, a);
}
