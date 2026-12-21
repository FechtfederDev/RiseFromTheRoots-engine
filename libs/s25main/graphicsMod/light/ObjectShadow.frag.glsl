// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform sampler2D gbuffer; // RG16: red = absolute height * 64 / 65535, green = object id / 65535 (0 none)
uniform sampler2D mask;    // RGBA8: red = layer, green = player
uniform vec2 gbufferInvSize;
uniform vec2 maskInvSize;
uniform float margin;
uniform vec2 ray;          // screen pixels (x right, y down) per world pixel of height towards the sun
uniform float strength;
const int STEPS = 12;
const float T_MAX = 72.0;
const float THICKNESS = 24.0;
const float SOFT = 2.0;
const float SOFT_T = 0.08;
const float HEIGHT = 65535.0 / 64.0;
float idOf(vec4 g)
{
    return floor(g.g * 65535.0 + 0.5);
}
void main()
{
    vec4 m = texture2D(mask, gl_FragCoord.xy * maskInvSize);
    float layer = floor(m.r * 255.0 + 0.5);
    // Receivers: buildings (5), trees (8), granite and other objects of nature (9), not their player colors
    if(!(layer == 5.0 || layer == 8.0 || layer == 9.0) || m.g > 0.0)
        discard;
    // The visible pixel in the G-buffer (margin left and above)
    vec2 base = floor(gl_FragCoord.xy) + vec2(margin, 0.0) + 0.5;
    vec4 g = texture2D(gbuffer, base * gbufferInvSize);
    float id = idOf(g);
    // Figures (ids above 32768, only with the water reflections) neither receive nor cast
    if(id == 0.0 || id > 32768.0)
        discard;
    float h = g.r * HEIGHT;
    float shadow = 0.0;
    for(int k = 1; k <= STEPS; k++)
    {
        float t = T_MAX * float(k) / float(STEPS);
        vec2 off = floor(ray * t + 0.5);
        vec4 c = texture2D(gbuffer, (base + vec2(off.x, -off.y)) * gbufferInvSize);
        float idc = idOf(c);
        // Only other objects cast (the own shading is in the sprite, the terrain has its own shadow)
        if(idc == 0.0 || idc == id || idc > 32768.0)
            continue;
        float hc = c.r * HEIGHT;
        float hr = h + t;
        float w = SOFT + SOFT_T * t;
        shadow = max(shadow, clamp((hc - hr) / w + 0.5, 0.0, 1.0) * clamp((hr - hc + THICKNESS) / w + 0.5, 0.0, 1.0));
    }
    if(shadow <= 0.0)
        discard;
    gl_FragColor = vec4(vec3(pow(1.0 - strength * shadow, 1.0 / 2.2)), 1.0);
}
