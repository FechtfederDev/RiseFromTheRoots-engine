// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
// Look fade: one direction of a Gaussian blur of the small picture (13 taps as 7 with linear filtering)
uniform sampler2D t0;
uniform vec2 invSize;   // 1 / size of the small picture
uniform vec2 direction; // one pixel along the direction (in texture coordinates)

void main()
{
    vec2 uv = gl_FragCoord.xy * invSize;
    // Offsets and weights of pairs of taps of the binomial kernel of 13 taps
    const vec3 OFFSETS = vec3(1.3846154, 3.2307692, 5.0769231);
    const vec3 WEIGHTS = vec3(0.3142090, 0.0698242, 0.0031738);
    vec4 sum = texture2D(t0, uv) * 0.2255859;
    for(int i = 0; i < 3; i++)
    {
        sum += texture2D(t0, uv + direction * OFFSETS[i]) * WEIGHTS[i];
        sum += texture2D(t0, uv - direction * OFFSETS[i]) * WEIGHTS[i];
    }
    gl_FragColor = sum;
}
