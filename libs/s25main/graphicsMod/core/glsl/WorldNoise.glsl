// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later


// World noise (graphicsMod/WorldNoise): gradient noise on a rotated square lattice that wraps with the map
#include "core/glsl/noise.glsl"

// Random unit gradient of the lattice node c (base coordinates, whole numbers), repeating with the period base
vec2 worldNoiseGradient(vec2 c, vec2 base, vec2 invBase)
{
    c -= base * floor((c + 0.5) * invBase);
    float a = 6.2831853 * hashUnit(c);
    return vec2(cos(a), sin(a));
}

// Gradient noise at b (base units) on the lattice spanned by (q, p) and (-p, q), rot = (p, q):
// value (about -1..1) and derivative per base unit
vec3 worldNoise(vec2 b, vec2 base, vec2 rot)
{
    float n = dot(rot, rot);
    vec2 u = vec2(rot.y * b.x + rot.x * b.y, rot.y * b.y - rot.x * b.x) / n;
    vec2 i = floor(u);
    vec2 f = u - i;
    vec2 ex = vec2(rot.y, rot.x);
    vec2 ey = vec2(-rot.x, rot.y);
    vec2 c = i.x * ex + i.y * ey;
    // (c + 0.5) * invBase is never within 0.5 / base of a whole number, so rounding does not change the node
    vec2 invBase = 1.0 / base;
    vec2 ga = worldNoiseGradient(c, base, invBase);
    vec2 gb = worldNoiseGradient(c + ex, base, invBase);
    vec2 gc = worldNoiseGradient(c + ey, base, invBase);
    vec2 gd = worldNoiseGradient(c + ex + ey, base, invBase);
    float va = dot(ga, f);
    float vb = dot(gb, f - vec2(1.0, 0.0));
    float vc = dot(gc, f - vec2(0.0, 1.0));
    float vd = dot(gd, f - vec2(1.0, 1.0));
    vec2 w = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    vec2 dw = 30.0 * f * f * (f * (f - 2.0) + 1.0);
    float k = va - vb - vc + vd;
    float v = va + w.x * (vb - va) + w.y * (vc - va) + w.x * w.y * k;
    vec2 d = ga + w.x * (gb - ga) + w.y * (gc - ga) + w.x * w.y * (ga - gb - gc + gd)
             + dw * (w.yx * k + vec2(vb, vc) - va);
    // Derivative per lattice unit back to base units, scaled to a standard deviation of about 0.43
    return 2.0 * vec3(v, (rot.y * d.x - rot.x * d.y) / n, (rot.x * d.x + rot.y * d.y) / n);
}
