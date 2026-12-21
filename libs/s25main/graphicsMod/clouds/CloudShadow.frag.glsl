// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
#include "core/glsl/noise.glsl"
uniform vec2 worldCenter;    // world pixel at the centre of the view
uniform vec2 screenCenter;   // centre of the view in pixels of the framebuffer (y up)
uniform float worldPerScreen;
uniform vec2 mapInvSize;     // 1 / size of the map in world pixels
uniform vec2 cells;          // cells of the large layer along the map (ground plane)
uniform vec2 driftLarge;     // shift of the layers with the wind (world pixels, wrapped into the map)
uniform vec2 driftSmall;
uniform float strength;      // darkening in linear light under a full cloud
// Share of the darkening per colour: the blue light of the sky still falls into the shade
const vec3 TINT = vec3(1.0, 0.97, 0.88);
// Weight of the small layer in the pattern
const float SMALL_SHARE = 0.35;
// Octaves of a layer, each half the size and weight of the one before
const int OCTAVES = 4;
// Cloud cover: the pattern (about -0.6 .. 0.6) from COVER_FROM is shade, full from COVER_TO (soft edges)
const float COVER_FROM = -0.03;
const float COVER_TO = 0.17;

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

void main()
{
    // World pixel of this fragment: the screen y of the world runs down
    vec2 world = worldCenter + vec2(1.0, -1.0) * (gl_FragCoord.xy - screenCenter) * worldPerScreen;
    float large = layer((world + driftLarge) * mapInvSize * cells, cells);
    float small = layer((world + driftSmall) * mapInvSize * cells * 2.0, cells * 2.0);
    float cloud = (1.0 - SMALL_SHARE) * large + SMALL_SHARE * small;
    float shade = smoothstep(COVER_FROM, COVER_TO, cloud);
    vec3 factor = vec3(1.0) - strength * shade * TINT;
    // The image is in sRGB: this factor darkens in linear light
    gl_FragColor = vec4(pow(factor, vec3(1.0 / 2.2)), 1.0);
}
