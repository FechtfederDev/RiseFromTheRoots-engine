// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GRAPHICS_MOD_CLOUD_PATTERN_GLSL
#define GRAPHICS_MOD_CLOUD_PATTERN_GLSL
// Pattern of the cloud shadows (cloudShadow): two layers of periodic gradient noise over the map
#include "core/glsl/noise.glsl"
// Octaves of a layer, each half the size and weight of the one before
const int OCTAVES = 4;
// Gradient noise in about [-0.7, 0.7] whose lattice repeats every period cells (whole numbers)
float periodicNoise(vec2 p, vec2 period)
{
    vec2 i = floor(p);
    vec2 f = p - i;
    vec2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
    float a00 = 6.2831853 * hashUnit(mod(i, period));
    float a10 = 6.2831853 * hashUnit(mod(i + vec2(1.0, 0.0), period));
    float a01 = 6.2831853 * hashUnit(mod(i + vec2(0.0, 1.0), period));
    float a11 = 6.2831853 * hashUnit(mod(i + vec2(1.0, 1.0), period));
    float n00 = dot(vec2(cos(a00), sin(a00)), f);
    float n10 = dot(vec2(cos(a10), sin(a10)), f - vec2(1.0, 0.0));
    float n01 = dot(vec2(cos(a01), sin(a01)), f - vec2(0.0, 1.0));
    float n11 = dot(vec2(cos(a11), sin(a11)), f - vec2(1.0, 1.0));
    return mix(mix(n00, n10, u.x), mix(n01, n11, u.x), u.y);
}

// Sum of OCTAVES octaves at p (cells of the first octave), repeating every period cells
float layer(vec2 p, vec2 period)
{
    float sum = 0.0;
    float weight = 0.5;
    for(int k = 0; k < OCTAVES; k++)
    {
        // (a whole offset per octave keeps the lattice of the octaves apart without breaking the period)
        sum += weight * periodicNoise(p + vec2(float(k) * 17.0, float(k) * 31.0), period);
        p *= 2.0;
        period *= 2.0;
        weight *= 0.5;
    }
    return sum / (1.0 - weight * 2.0);
}

// The large and the small layer at u (map periods, without the drift of the wind); cells: cells of the large layer
vec2 cloudLayersOf(vec2 u, vec2 cells)
{
    return vec2(layer(u * cells, cells), layer(u * cells * 2.0, cells * 2.0));
}
#endif
