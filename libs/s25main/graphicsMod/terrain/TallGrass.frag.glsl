// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform sampler2D uAtlas;
uniform float uShadeScale;
uniform vec3 uDryTone;
// Color matrix: the ground against the original (tallGrass::draw)
uniform mat3 uTone;
varying vec4 vColor;
void main()
{
    vec4 t = texture2D(uAtlas, gl_TexCoord[0].xy);
    float a = t.a * vColor.g;
    if(a < 0.002)
        discard;
    vec3 c = t.rgb;
    float l = dot(c, vec3(0.299, 0.587, 0.114));
    c = uTone * (mix(c, l * uDryTone, vColor.b) * (vColor.a * vColor.r * uShadeScale));
    gl_FragColor = vec4(c * vColor.g, 1.0 - a);
}
