// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
// Look fade: the picture made small, each pixel the mean of the block of the full picture it covers (4 x 4 taps
// between texels, each the mean of 2 x 2 texels with linear filtering)
uniform sampler2D t0;
uniform vec2 invSize;    // 1 / size of the small picture
uniform vec2 invSrcSize; // 1 / size of the full picture

void main()
{
    vec2 center = gl_FragCoord.xy * invSize;
    vec2 block = invSize / invSrcSize; // texels of the full picture per pixel
    vec4 sum = vec4(0.0);
    for(int y = 0; y < 4; y++)
    {
        for(int x = 0; x < 4; x++)
        {
            vec2 offset = (vec2(float(x), float(y)) - 1.5) * 0.25 * block;
            sum += texture2D(t0, center + offset * invSrcSize);
        }
    }
    gl_FragColor = sum / 16.0;
}
