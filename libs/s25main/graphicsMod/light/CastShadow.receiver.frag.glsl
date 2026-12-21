// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform sampler2D uTex;
uniform sampler2D uGround;
// Texture coordinate in the ground mask = that of the sprite * uGroundScale
uniform vec2 uGroundScale;
// Alpha test of the sprite as drawn into the frame (the fixed function on 8 bits)
uniform float uAlphaMin;
// Texels of the ground mask from this value on are ground (hdAssets GBUFFER_GROUND_MIN)
const float GROUND_MIN = 128.0 / 255.0;
void main()
{
    vec4 c = texture2D(uTex, gl_TexCoord[0].st) * gl_Color;
    if(floor(c.a * 255.0 + 0.5) <= floor(uAlphaMin * 255.0 + 0.5)
       || texture2D(uGround, gl_TexCoord[0].st * uGroundScale).r < GROUND_MIN)
        discard;
    gl_FragColor = c;
}
