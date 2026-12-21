// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef GRAPHICS_MOD_NOISE_GLSL
#define GRAPHICS_MOD_NOISE_GLSL
// Noise of the graphics mod (core/glsl/noise.glsl), include it with #include "core/glsl/noise.glsl"

// Hash of a lattice node c in [0, 1) (hash without sine: the same value on every GPU, no large arguments to sin)
float hashUnit(vec2 c)
{
    vec3 p3 = fract(vec3(c.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

// Value noise in [0, 1] with a cubic fade; the lattice repeats every 64 cells (so a scroll wraps without a jump)
float valueNoise(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hashUnit(mod(i, 64.0)), hashUnit(mod(i + vec2(1.0, 0.0), 64.0)), f.x),
               mix(hashUnit(mod(i + vec2(0.0, 1.0), 64.0)), hashUnit(mod(i + vec2(1.0, 1.0), 64.0)), f.x), f.y);
}
#endif
