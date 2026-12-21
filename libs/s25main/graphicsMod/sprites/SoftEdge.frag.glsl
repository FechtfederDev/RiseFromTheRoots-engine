// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#version 120
uniform sampler2D uTex;
// Alpha test of the sprite: what lies at or below it is left out
uniform float uMinAlpha;
// The texture times the colour as with the fixed function; above the alpha test the alpha rises from 0, so a pixel the
// edge of a moving sprite crosses fades in instead of appearing with the alpha of the test
void main()
{
    vec4 color = texture2D(uTex, gl_TexCoord[0].st) * gl_Color;
    if(color.a <= uMinAlpha)
        discard;
    gl_FragColor = vec4(color.rgb, min((color.a - uMinAlpha) / (1.0 - uMinAlpha), 1.0));
}
