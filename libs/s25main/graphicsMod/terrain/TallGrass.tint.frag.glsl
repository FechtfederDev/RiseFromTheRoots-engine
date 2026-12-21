// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform float uShadeScale;
uniform vec3 uTintColor;
uniform float uShare;
varying vec4 vColor;
// Fade of the tint near the game as the clumps fade (tallGrass::FREE_LOW, FREE_HIGH)
const float FREE_LOW = 0.55;
const float FREE_HIGH = 0.95;
void main()
{
    float a = gl_TexCoord[0].x * uShare * smoothstep(FREE_LOW, FREE_HIGH, vColor.g);
    if(a < 0.002)
        discard;
    gl_FragColor = vec4(uTintColor * (vColor.r * uShadeScale * a), 1.0 - a);
}
